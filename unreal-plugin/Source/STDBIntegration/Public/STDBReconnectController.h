// Copyright 2026 Arvikasoft.

// Generic, binding-agnostic reconnect scheduler for SpacetimeDB module connections.
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Logging/LogMacros.h"
#include "STDBReconnectController.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogSTDBReconnect, Log, All);

/**
 * Owns the generic half of auto-reconnect: per-key retry counting, exponential backoff,
 * one-shot ticker scheduling, and cancellation. It knows nothing about any specific
 * SpacetimeDB module binding (Core, Telemetry, a customer module, ...). Callers supply the one
 * type-specific step (rebuilding their typed connection) as a TFunction.
 *
 * Intended to be shared by every connection owner so the backoff/ticker/state-machine
 * logic lives in exactly one place. The platform manager (USTDBConnectionManager) and any
 * customer-side connection subsystem both drive it the same way:
 *
 *   Controller->ScheduleReconnect(Key, [this]{ // rebuild typed connection + fresh token });
 *   ...on successful (re)connect:  Controller->NotifyConnected(Key);
 *   ...on intentional teardown:    Controller->SetSuspended(true); Controller->CancelAll();
 *
 * The caller is responsible for building a stable Key per logical connection (e.g. a
 * connection id combined with a module identifier).
 */
UCLASS()
class STDBINTEGRATION_API USTDBReconnectController : public UObject
{
    GENERATED_BODY()

public:
    /**
     * Schedule (or re-schedule) a reconnect attempt for Key with exponential backoff.
     * No-op when suspended or when Key has exhausted its retry budget.
     *
     * When the timer fires, AttemptFn is invoked. Its return value controls backoff:
     *  - return true  when a real connection attempt was issued -> the retry count is
     *    incremented, so the next schedule waits longer and the budget eventually runs out.
     *  - return false when the attempt was deferred (e.g. no auth token yet) -> the retry
     *    count is left unchanged. A deferring AttemptFn is responsible for calling
     *    ScheduleReconnect again itself, which then re-arms at the same delay (matching the
     *    "keep trying at the current cadence until a token arrives" behavior). Deferrals
     *    have their own budget (MaxDeferrals): once exhausted, scheduling stops until the
     *    key's state is cleared (NotifyConnected / Cancel / CancelAll), so a token that
     *    never arrives cannot spin the scheduler forever.
     *
     * After a real attempt a handshake watchdog is armed for HandshakeTimeoutSeconds. The
     * SDK websocket has no connect timeout, so a handshake on a dead network can hang
     * without ever calling back. If neither NotifyConnected nor a new ScheduleReconnect /
     * Cancel happened for Key by the deadline, AbandonFn (optional) tears the stale attempt
     * down and the next attempt is scheduled on the normal backoff. MaxRetries still bounds
     * the total.
     *
     * @param AbandonFn Called when the watchdog gives up on an attempt, before the next one
     *                  is scheduled. Must end the stale connection so a late success from it
     *                  cannot create a duplicate.
     */
    void ScheduleReconnect(FName Key, TFunction<bool()> AttemptFn, TFunction<void()> AbandonFn = nullptr);

    /**
     * Reset Key's retry state (including a given-up budget) and attempt on the next tick.
     * Same AttemptFn / AbandonFn contract and watchdog as ScheduleReconnect. No-op when
     * suspended. Used for a user-forced "reconnect now".
     */
    void RetryNow(FName Key, TFunction<bool()> AttemptFn, TFunction<void()> AbandonFn = nullptr);

    /**
     * True when Key ran out of its retry (or deferral) budget and no further attempt will be
     * scheduled until RetryNow, NotifyConnected or Cancel clears its state.
     */
    bool HasGivenUp(FName Key) const;

    /**
     * Clear the retry state and timer for Key after a successful connect.
     * @return true if Key had active reconnect state (i.e. this was a genuine reconnect,
     *         not a first-time connect) - useful for deciding whether to fire a
     *         "reconnected" event.
     */
    bool NotifyConnected(FName Key);

    /** Cancel the pending timer and clear state for a single Key. No-op if not tracked. */
    void Cancel(FName Key);

    /** Cancel every pending timer and clear all state. */
    void CancelAll();

    /** While suspended, ScheduleReconnect is ignored (used during intentional teardown). */
    void SetSuspended(bool bInSuspended) { bSuspended = bInSuspended; }

    /** Whether reconnect scheduling is currently suspended. */
    bool IsSuspended() const { return bSuspended; }

    /** Current retry count for Key (0 if not tracked). */
    int32 GetRetryCount(FName Key) const;

protected:
    virtual void BeginDestroy() override;

private:
    struct FReconnectState
    {
        int32 RetryCount = 0;
        int32 DeferralCount = 0;
        bool bGaveUp = false;
        /** Identifies the current schedule; a watchdog from an older one is a no-op. */
        uint32 Generation = 0;
        FTSTicker::FDelegateHandle TickerHandle;
        FTSTicker::FDelegateHandle WatchdogHandle;
    };

    float GetDelay(int32 RetryCount) const;

    /** Arm the attempt timer for Key after Delay seconds (shared by ScheduleReconnect and RetryNow). */
    void ArmAttempt(FName Key, float Delay, TFunction<bool()> AttemptFn, TFunction<void()> AbandonFn);

    /** Remove both tickers of a state. */
    static void RemoveTickers(FReconnectState& State);

    /** Remove the pending timer and state for Key. Returns true if state existed. */
    bool ClearState(FName Key);

    TMap<FName, FReconnectState> States;

    int32 MaxRetries = 10;

    /** Budget for deferred attempts (AttemptFn returned false, e.g. waiting on an auth
     * token). 30 deferrals at the 2s base cadence gives a token refresh ~1 minute to land
     * before the scheduler gives up for this key. */
    int32 MaxDeferrals = 30;

    float BaseSeconds = 2.0f;
    float MaxDelaySeconds = 30.0f;

    /** How long a real attempt may stay unanswered before the watchdog abandons it. */
    float HandshakeTimeoutSeconds = 15.0f;

    /** Source of FReconnectState::Generation, global so a recreated key never reuses one. */
    uint32 NextGeneration = 0;
    bool bSuspended = false;
};
