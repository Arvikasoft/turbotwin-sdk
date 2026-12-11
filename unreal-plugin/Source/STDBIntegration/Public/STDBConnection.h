// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Types/Builtins.h"
#include "STDBConnection.generated.h"

class UDbConnectionBase;
class UDbConnectionBuilderBase;

/** Delegate fired when connection succeeds */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnSpacetimeDBConnected, UDbConnectionBase*, Connection, FSpacetimeDBIdentity, Identity, FString, Token);

/** Delegate fired when connection fails */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSpacetimeDBConnectionError, FString, ErrorMessage);

// A UObject class to manage the SpacetimeDB connection.
// This could be your GameInstance, a custom Subsystem, or an Actor Component.
UCLASS()
class STDBINTEGRATION_API USTDBConnection : public UObject
{
	GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    void ConnectToSpacetimeDBLocal();

    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    void ConnectToSpacetimeDBServer();

    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    void ConnectToSpacetimeDB(FString Host, FString ModuleName, const FString Token = "");

    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    void DisconnectFromSpacetimeDB(UDbConnectionBase* Connection, UDbConnectionBuilderBase* BuilderBase);

    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    void ReconnectToSpacetimeDB(UDbConnectionBase* Connection, UDbConnectionBuilderBase* BuilderBase, bool bIsServer);

    /** Event: broadcast when connection succeeds */
    UPROPERTY(BlueprintAssignable, Category = "SpacetimeDB")
    FOnSpacetimeDBConnected OnConnected;

    /** Event: broadcast when connection fails */
    UPROPERTY(BlueprintAssignable, Category = "SpacetimeDB")
    FOnSpacetimeDBConnectionError OnConnectionError;

    UFUNCTION(BlueprintCallable, Category = "SpacetimeDB")
    void SetAuthToken(FString Token);

protected:
    UFUNCTION()
    void HandleOnConnect(UDbConnectionBase* Connection, const FSpacetimeDBIdentity& Identity, const FString& Token);

    UFUNCTION()
    void HandleOnConnectError(const FString& ErrorMessage);

private:
    UPROPERTY()
    UDbConnectionBase* STDBConnection;

    UPROPERTY()
    UDbConnectionBuilderBase* STDBConBuilder;

    UPROPERTY()
    FString AuthToken;
};