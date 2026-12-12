// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "Containers/Ticker.h"
#include "StructsEnum/OrganizationStructs.h"
#include "Types/Builtins.h"
// Include generated admin types for UFUNCTION parameters
#include "ModuleBindings/TToSpacetimeDBClient.g.h"
#include "STDBOrganizationSubsystem.generated.h"

/** Log category for Organization subsystem */
DECLARE_LOG_CATEGORY_EXTERN(LogSTDBOrganization, Log, All);

// Forward declarations
class UWorkOSAuthSubsystem;

/**
 * Delegate fired when the organization user state changes.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnOrgUserStateChanged, EOrgUserState, NewState);

/**
 * Delegate fired when the list of accessible projects is updated.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnOrgProjectsUpdated);

/**
 * Delegate fired when the organization user info is updated.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnOrgUserInfoUpdated, const FOrgUserInfo&, UserInfo);

/**
 * Delegate fired when connection to organization DB is established.
 * @param Connection The organization database connection
 * @param Identity The Spacetime identity
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnOrgConnected, UTToDbConnection*, Connection, FSpacetimeDBIdentity, Identity);

/**
 * Delegate fired when organization connection is disconnected.
 * @param Error The disconnect error message
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnOrgDisconnected, const FString&, Error);

/**
 * Engine Subsystem for managing organization database connections and access to the projects of each organization.
 *
 * This subsystem handles:
 * - Connecting to the centralized organization database
 * - User authentication and registration
 * - Loading accessible projects based on user roles
 * - Providing project connection information for Core/Telemetry modules
 *
 * Usage Flow:
 * 1. Call ConnectToOrgDB() with server URI and auth token
 * 2. On connection, subsystem automatically updates username from WorkOS auth
 * 3. Subscribe to OnProjectsUpdated to receive accessible projects
 * 4. Use GetAccessibleProjects() to get list of projects user can access
 * 5. Use GetModuleDatabaseName() to construct module database names
 */
UCLASS()
class STDBINTEGRATION_API USTDBOrganizationSubsystem : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * Initialize the subsystem.
	 */
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/**
	 * Clean up the subsystem.
	 */
	virtual void Deinitialize() override;

	// ========== Connection Management ==========

	/**
	 * Connect to the organization database.
	 *
	 * @param ServerUri The Spacetime server URI (e.g., "wss://<your instance>")
	 * @param Token The OIDC authentication token
	 */
	UFUNCTION(BlueprintCallable, Category = "Organization|Connection")
	void ConnectToOrgDB(const FString& ServerUri, const FString& Token);

	/**
	 * Connect to the organization database using WorkOS auth token automatically.
	 * Uses the token from UWorkOSAuthSubsystem if available.
	 *
	 * @param ServerUri The Spacetime server URI
	 */
	UFUNCTION(BlueprintCallable, Category = "Organization|Connection")
	void ConnectToOrgDBWithAuth(const FString& ServerUri);

	/**
	 * Disconnect from the organization database.
	 */
	UFUNCTION(BlueprintCallable, Category = "Organization|Connection")
	void DisconnectFromOrgDB();

	/**
	 * Check if connected to the organization database.
	 * @return True if connected
	 */
	UFUNCTION(BlueprintPure, Category = "Organization|Connection")
	bool IsConnectedToOrgDB() const;

	/**
	 * Check if connected to the org the settings name now. The connection outlives a world,
	 * and an editor profile Apply can change DefaultOrganizationName under it.
	 * @return True if connected to GetOrgDatabaseName()
	 */
	bool IsConnectedToCurrentOrg() const { return IsConnectedToOrgDB() && ConnectedOrgDbName == GetOrgDatabaseName(); }

	/**
	 * Get the organization database connection.
	 * @return The organization connection, or nullptr if not connected
	 */
	UFUNCTION(BlueprintPure, Category = "Organization|Connection")
	UTToDbConnection* GetOrgConnection() const;

	// ========== User State ==========

	/**
	 * Get the current user state.
	 * @return Current organization user state
	 */
	UFUNCTION(BlueprintPure, Category = "Organization|User")
	EOrgUserState GetUserState() const { return UserState; }

	/**
	 * Get the current user's organization role.
	 * @return Organization role from ETToAdminRoleType (OrgAdmin, OrgViewer, Member)
	 */
	UFUNCTION(BlueprintPure, Category = "Organization|User")
	ETToAdminRoleType GetUserRole() const { return CurrentUserInfo.Role; }

	/**
	 * Get the current user's username/email.
	 * @return Username or empty string if not set
	 */
	UFUNCTION(BlueprintPure, Category = "Organization|User")
	FString GetUsername() const { return CurrentUserInfo.Username; }

	/**
	 * Get the current user's full info.
	 * @return Organization user info struct
	 */
	UFUNCTION(BlueprintPure, Category = "Organization|User")
	FOrgUserInfo GetUserInfo() const { return CurrentUserInfo; }

	/**
	 * Get the current user's identity hex string.
	 * @return Spacetime identity as hex string
	 */
	UFUNCTION(BlueprintPure, Category = "Organization|User")
	FString GetIdentityHex() const { return CurrentIdentity.ToHex(); }

	// ========== Project Access ==========

	/**
	 * Get the list of projects the current user can access.
	 * @return Array of project access info (project + role)
	 */
	UFUNCTION(BlueprintPure, Category = "Organization|Projects")
	TArray<FProjectAccess> GetAccessibleProjects() const { return AccessibleProjects; }

	/**
	 * True once the project list is the server's full answer: the org subscription's first
	 * sync landed, and for an org admin admin_list_projects answered too. An empty list is
	 * then final ("nothing shared with you"), not "still syncing".
	 */
	bool IsProjectListFinal() const
	{
		return bOrgSubscriptionApplied && (CurrentUserInfo.Role != ETToAdminRoleType::OrgAdmin || bAdminProjectListAnswered);
	}

	/**
	 * Get a specific project by ID.
	 * @param ProjectId The project ID
	 * @param OutProject The project info if found
	 * @return True if project was found
	 */
	UFUNCTION(BlueprintCallable, Category = "Organization|Projects")
	bool GetProjectById(int32 ProjectId, FOrgProject& OutProject) const;

	/**
	 * Get a specific project by name.
	 * @param ProjectName The project name (e.g., "snowdondemo")
	 * @param OutProject The project info if found
	 * @return True if project was found
	 */
	UFUNCTION(BlueprintCallable, Category = "Organization|Projects")
	bool GetProjectByName(const FString& ProjectName, FOrgProject& OutProject) const;

	/**
	 * Check if the user has access to a specific project.
	 * @param ProjectId The project ID
	 * @return True if user has access
	 */
	UFUNCTION(BlueprintPure, Category = "Organization|Projects")
	bool HasProjectAccess(int32 ProjectId) const;

	/**
	 * Get the user's role for a specific project.
	 * @param ProjectId The project ID
	 * @return The user's role in the project, or Unknown if no access
	 */
	UFUNCTION(BlueprintPure, Category = "Organization|Projects")
	EProjectUserRole GetProjectRole(int32 ProjectId) const;

	// ========== Module Database Names ==========

	/**
	 * Get the organization database name from settings.
	 * Reads DefaultOrganizationName from TurboTwinSettings.
	 * Format: {org}-org
	 *
	 * @return Org database name (e.g., "ttdev-org")
	 */
	UFUNCTION(BlueprintPure, Category = "Organization|Connection")
	static FString GetOrgDatabaseName();

	/**
	 * Get the database name for a module type within a project.
	 * Format: {org}-{projectName}-{moduleType}
	 *
	 * @param ProjectName The project name (e.g., "snowdontowers")
	 * @param ModuleType The module type ("core", "telemetry", "simulator", "connector")
	 * @return Database name (e.g., "ttdev-snowdontowers-core")
	 */
	UFUNCTION(BlueprintPure, Category = "Organization|Projects")
	static FString GetModuleDatabaseName(const FString& ProjectName, const FString& ModuleType);

	/**
	 * Get the base prefix for a project (org name + project name, no module type suffix).
	 * This is the value stored as FTurboTwinProjectInfo::ModuleName and passed as
	 * FSpacetimeConnectionParams::ConnectionName, so that GetCoreModuleName()/
	 * GetTelemetryModuleName() append the correct suffix.
	 *
	 * Format: {org}-{projectName}
	 *
	 * @param ProjectName The project name (e.g., "snowdontowers")
	 * @return Base prefix (e.g., "ttdev-snowdontowers")
	 */
	UFUNCTION(BlueprintPure, Category = "Organization|Projects")
	static FString GetProjectBasePrefix(const FString& ProjectName);

	/**
	 * Get the connection prefix for a project from module_deployment table data.
	 * Looks up the Core deployment's database_name and strips the "-core" suffix.
	 * Falls back to GetProjectBasePrefix if no deployment data is available.
	 *
	 * @param ProjectId The project's database ID
	 * @param ProjectName The project name (fallback for GetProjectBasePrefix)
	 * @return Connection prefix (e.g., "devmodule1" from database_name "devmodule1-core")
	 */
	FString GetConnectionPrefixForProject(int32 ProjectId, const FString& ProjectName) const;

	/**
	 * @brief Whether the project behind a connection prefix has a Telemetry database to connect to.
	 *
	 * A new project deploys Core only; Telemetry is deployed later, if at all. Same rule as the
	 * webclient (projectConfigAdapter.ts): when module_deployment lists the project, only an
	 * Active Telemetry row counts; when it does not list it (org not connected, subscription not
	 * applied yet, a hand-built connection id), the standard modules are assumed.
	 *
	 * @param ConnectionPrefix The connection id the project session uses (GetConnectionPrefixForProject).
	 * @return False only when the project's Core deployment is listed and no Active Telemetry one is.
	 */
	bool HasTelemetryDeployment(const FString& ConnectionPrefix) const;

	/**
	 * @brief Ask the org where every visible project is (the get_project_locations procedure).
	 *
	 * Asynchronous and sent once per org connection; later calls do nothing until the
	 * connection is replaced or RefreshProjectLocations runs. The org reads every project
	 * core in turn, so the answer can take seconds. When it lands, FindProjectLocation
	 * answers and OnProjectsUpdated fires. A failed answer is retried a few times; an
	 * empty answer while the user has projects is retried once (the org skips a core that
	 * does not answer, so an empty list can be a transient failure, but an org with no
	 * locations set answers empty every time).
	 */
	void RequestProjectLocations();

	/** @brief Forget the cached locations and ask again (now if connected, else on the next RequestProjectLocations). Called when a selector session starts. */
	void RefreshProjectLocations();

	/** @brief True while get_project_locations has no final answer yet: a reply is outstanding or a retry is scheduled. */
	bool IsProjectLocationsPending() const { return bAwaitingProjectLocations || ProjectLocationRetryHandle.IsValid(); }

	/**
	 * @brief The globe location get_project_locations reported for a project.
	 * @param ProjectId   Org project id (FOrgProject::Id).
	 * @param OutLocation Latitude (X) and longitude (Y) in degrees, altitude (Z) in meters.
	 * @return False when the project has no location or the answer has not arrived yet.
	 */
	bool FindProjectLocation(int32 ProjectId, FVector& OutLocation) const;

	// ========== Events ==========

	/** Fired when the organization user state changes */
	UPROPERTY(BlueprintAssignable, Category = "Organization|Events")
	FOnOrgUserStateChanged OnUserStateChanged;

	/** Fired when the accessible projects list is updated */
	UPROPERTY(BlueprintAssignable, Category = "Organization|Events")
	FOnOrgProjectsUpdated OnProjectsUpdated;

	/** Fired when the organization user info is updated */
	UPROPERTY(BlueprintAssignable, Category = "Organization|Events")
	FOnOrgUserInfoUpdated OnUserInfoUpdated;

	/** Fired when organization connection is established */
	UPROPERTY(BlueprintAssignable, Category = "Organization|Events")
	FOnOrgConnected OnOrgConnected;

	/** Fired when organization connection is disconnected */
	UPROPERTY(BlueprintAssignable, Category = "Organization|Events")
	FOnOrgDisconnected OnOrgDisconnected;

protected:
	// ========== Connection Callbacks ==========

	UFUNCTION()
	void OnOrgModuleConnect(UTToDbConnection* Connection, FSpacetimeDBIdentity Identity, const FString& Token);

	UFUNCTION()
	void OnOrgModuleDisconnect(UTToDbConnection* Connection, const FString& Error);

	// ========== Table Event Handlers ==========
	// Forward declarations for generated types are in the .cpp file

	UFUNCTION()
	void HandleAdminUserInsert(const FTToEventContext& Context, const FTToAdminUserType& NewRow);

	UFUNCTION()
	void HandleAdminUserUpdate(const FTToEventContext& Context, const FTToAdminUserType& OldRow, const FTToAdminUserType& NewRow);

	// my_projects / my_project_users view handlers. C++ view bindings deliver
	// row changes as delete+insert (no OnUpdate).

	UFUNCTION()
	void HandleProjectInsert(const FTToEventContext& Context, const FTToProjectType& NewRow);

	UFUNCTION()
	void HandleProjectDelete(const FTToEventContext& Context, const FTToProjectType& DeletedRow);

	UFUNCTION()
	void HandleProjectUserInsert(const FTToEventContext& Context, const FTToProjectUserType& NewRow);

	UFUNCTION()
	void HandleProjectUserDelete(const FTToEventContext& Context, const FTToProjectUserType& DeletedRow);

	UFUNCTION()
	void HandleSubscriptionError(FTToErrorContext Context);

	/** The org subscription's first sync landed: from here an empty my_projects means "none shared". */
	UFUNCTION()
	void HandleSubscriptionApplied(FTToSubscriptionEventContext Context);

	/** Set by HandleSubscriptionApplied; cleared on disconnect. */
	bool bOrgSubscriptionApplied = false;

	/** Set when admin_list_projects answered (success or not); cleared on disconnect. */
	bool bAdminProjectListAnswered = false;

	/** Merge the full org project list (admin_list_projects procedure) for org admins */
	UFUNCTION()
	void HandleAdminListProjects(const FTToProcedureEventContext& Context, const FString& Result, bool bSuccess);

	/** Store the project locations (get_project_locations procedure) */
	UFUNCTION()
	void HandleGetProjectLocations(const FTToProcedureEventContext& Context, const FString& Result, bool bSuccess);

	// ========== Internal State ==========

	/** Set the user state and broadcast change event */
	void SetUserState(EOrgUserState NewState);

	/** Setup table subscriptions after connection */
	void SetupTableSubscriptions();

	/** Update user info from admin_user table row */
	void UpdateUserInfoFromTable();

	/** Update accessible projects from the my_projects / my_project_users views */
	void UpdateAccessibleProjects();

	/** Call updateUsername reducer with email from WorkOS auth */
	void CallUpdateUsername();

private:
	/** Current organization database connection */
	UPROPERTY()
	UTToDbConnection* OrgConnection = nullptr;

	/** Pending organization connection (during connection establishment) */
	UPROPERTY()
	UTToDbConnection* PendingOrgConnection = nullptr;

	/** The org database OrgConnection / PendingOrgConnection was opened to. */
	FString ConnectedOrgDbName;

	/** Current connection state */
	EOrgUserState UserState = EOrgUserState::NotConnected;

	/** Current user's Spacetime identity */
	FSpacetimeDBIdentity CurrentIdentity;

	/** Current user's organization info */
	FOrgUserInfo CurrentUserInfo;

	/** Projects the current user has access to */
	TArray<FProjectAccess> AccessibleProjects;

	/** get_project_locations answer: project id to (latitude, longitude, altitude m). */
	TMap<int32, FVector> ProjectLocations;

	/** True once RequestProjectLocations sent the procedure on the current connection. */
	bool bProjectLocationsRequested = false;

	/** True from sending get_project_locations until its reply arrives. */
	bool bAwaitingProjectLocations = false;

	/** Retries spent on the current location request (failed or empty answers). */
	int32 ProjectLocationRetries = 0;

	/** Pending one-shot retry of get_project_locations. */
	FTSTicker::FDelegateHandle ProjectLocationRetryHandle;

	/** Clear the cached locations, the request flag and any pending retry. */
	void ResetProjectLocations();

	/** Ask again after a short delay, unless the retries are used up. */
	void ScheduleProjectLocationRetry(const TCHAR* Reason);

	/** Server URI (stored for reconnection) */
	FString ServerUri;

};
