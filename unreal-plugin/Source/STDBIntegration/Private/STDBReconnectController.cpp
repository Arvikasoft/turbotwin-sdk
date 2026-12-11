// Copyright 2026 Arvikasoft.

#include "STDBReconnectController.h"

DEFINE_LOG_CATEGORY(LogSTDBReconnect);

float USTDBReconnectController::GetDelay(int32 RetryCount) const
{
    return FMath::Min(BaseSeconds * FMath::Pow(2.0f, static_cast<float>(RetryCount)), MaxDelaySeconds);
}

void USTDBReconnectController::ScheduleReconnect(FName Key, TFunction<bool()> AttemptFn, TFunction<void()> AbandonFn)
{
    if (bSuspended)
    {
        UE_LOG(LogSTDBReconnect, Log, TEXT("Suspended, skipping reconnect schedule for '%s'"), *Key.ToString());
        return;
    }

    FReconnectState& State = States.FindOrAdd(Key);

    if (State.RetryCount >= MaxRetries)
    {
        UE_LOG(LogSTDBReconnect, Warning, TEXT("Max reconnect retries (%d) reached for '%s'. Giving up."),
            MaxRetries, *Key.ToString());
        RemoveTickers(State);
        State.bGaveUp = true;
        return;
    }

    if (State.DeferralCount >= MaxDeferrals)
    {
        UE_LOG(LogSTDBReconnect, Warning,
            TEXT("Reconnect for '%s' deferred %d times (no usable auth token). Giving up until a new token triggers a fresh connect."),
            *Key.ToString(), State.DeferralCount);
        RemoveTickers(State);
        State.bGaveUp = true;
        return;
    }

    const float Delay = GetDelay(State.RetryCount);
    UE_LOG(LogSTDBReconnect, Log, TEXT("Scheduling reconnect for '%s' - attempt %d, delay %.1fs"),
        *Key.ToString(), State.RetryCount + 1, Delay);

    ArmAttempt(Key, Delay, MoveTemp(AttemptFn), MoveTemp(AbandonFn));
}

void USTDBReconnectController::RetryNow(FName Key, TFunction<bool()> AttemptFn, TFunction<void()> AbandonFn)
{
    if (bSuspended)
    {
        UE_LOG(LogSTDBReconnect, Log, TEXT("Suspended, skipping immediate reconnect for '%s'"), *Key.ToString());
        return;
    }

    ClearState(Key);
    UE_LOG(LogSTDBReconnect, Log, TEXT("Reconnecting '%s' now (retry state reset)"), *Key.ToString());
    ArmAttempt(Key, 0.0f, MoveTemp(AttemptFn), MoveTemp(AbandonFn));
}

void USTDBReconnectController::ArmAttempt(FName Key, float Delay, TFunction<bool()> AttemptFn, TFunction<void()> AbandonFn)
{
    FReconnectState& State = States.FindOrAdd(Key);

    // Cancel any existing timer and watchdog for this key before arming a new one. The new
    // generation turns any watchdog that still fires for the previous attempt into a no-op.
    RemoveTickers(State);
    State.bGaveUp = false;
    State.Generation = ++NextGeneration;
    const uint32 Generation = State.Generation;

    State.TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateLambda([this, Key, Generation, AttemptFn = MoveTemp(AttemptFn), AbandonFn = MoveTemp(AbandonFn)](float) -> bool
        {
            // Only a real connection attempt advances the backoff; a deferred attempt
            // (returns false) leaves the retry count so it keeps retrying at the same
            // cadence, but burns the deferral budget so it cannot spin forever.
            const bool bAttempted = AttemptFn ? AttemptFn() : false;
            FReconnectState* Current = States.Find(Key);
            if (!Current)
            {
                return false;
            }
            if (!bAttempted)
            {
                Current->DeferralCount++;
                return false;
            }

            Current->RetryCount++;
            Current->DeferralCount = 0;

            // AttemptFn may already have rescheduled (or the attempt resolved synchronously);
            // only the schedule that issued this attempt owns its watchdog.
            if (Current->Generation != Generation)
            {
                return false;
            }

            Current->WatchdogHandle = FTSTicker::GetCoreTicker().AddTicker(
                FTickerDelegate::CreateLambda([this, Key, Generation, AttemptFn, AbandonFn](float) -> bool
                {
                    FReconnectState* Stale = States.Find(Key);
                    if (!Stale || Stale->Generation != Generation)
                    {
                        return false; // Connected, cancelled or rescheduled meanwhile.
                    }
                    Stale->WatchdogHandle.Reset();

                    UE_LOG(LogSTDBReconnect, Warning,
                        TEXT("Reconnect attempt %d for '%s' got no answer within %.0fs. Abandoning it and retrying."),
                        Stale->RetryCount, *Key.ToString(), HandshakeTimeoutSeconds);

                    if (AbandonFn)
                    {
                        AbandonFn();
                    }
                    ScheduleReconnect(Key, AttemptFn, AbandonFn);
                    return false; // One-shot
                }),
                HandshakeTimeoutSeconds
            );
            return false; // One-shot
        }),
        Delay
    );
}

void USTDBReconnectController::RemoveTickers(FReconnectState& State)
{
    if (State.TickerHandle.IsValid())
    {
        FTSTicker::GetCoreTicker().RemoveTicker(State.TickerHandle);
        State.TickerHandle.Reset();
    }
    if (State.WatchdogHandle.IsValid())
    {
        FTSTicker::GetCoreTicker().RemoveTicker(State.WatchdogHandle);
        State.WatchdogHandle.Reset();
    }
}

bool USTDBReconnectController::ClearState(FName Key)
{
    if (FReconnectState* State = States.Find(Key))
    {
        RemoveTickers(*State);
        States.Remove(Key);
        return true;
    }
    return false;
}

bool USTDBReconnectController::NotifyConnected(FName Key)
{
    return ClearState(Key);
}

void USTDBReconnectController::Cancel(FName Key)
{
    ClearState(Key);
}

void USTDBReconnectController::CancelAll()
{
    for (TPair<FName, FReconnectState>& Pair : States)
    {
        RemoveTickers(Pair.Value);
    }
    States.Empty();
}

int32 USTDBReconnectController::GetRetryCount(FName Key) const
{
    if (const FReconnectState* State = States.Find(Key))
    {
        return State->RetryCount;
    }
    return 0;
}

bool USTDBReconnectController::HasGivenUp(FName Key) const
{
    const FReconnectState* State = States.Find(Key);
    return State && State->bGaveUp;
}

void USTDBReconnectController::BeginDestroy()
{
    CancelAll();
    Super::BeginDestroy();
}
