// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "RemotePlayerInterface.generated.h"

// This class does not need to be modified.
UINTERFACE(MinimalAPI)
class URemotePlayerTarget : public UInterface
{
	GENERATED_BODY()
};

/**
 * Interface for pawns spawned by the SDK to represent remote players.
 * Implement on your pawn class to receive initialization, transform updates, and info changes.
 */
class TURBOTWINCOMMON_API IRemotePlayerTarget
{
	GENERATED_BODY()

public:

	/** Called once after spawn to initialize display name, color, and twin association. */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "TurboTwin|Multiplayer")
	void InitializeRemotePlayer(const FString& DisplayName, const FString& AvatarColor, const FString& AssociatedTwinId);

	/** Called on each avatar position update from the network. */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "TurboTwin|Multiplayer")
	void UpdateRemoteTransform(const FVector& Position, const FRotator& Rotation, const FVector& Velocity);

	/** Called when presence info changes (name, color, etc.) while already spawned. */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "TurboTwin|Multiplayer")
	void OnRemotePlayerInfoChanged(const FString& DisplayName, const FString& AvatarColor, const FString& AssociatedTwinId);
};
