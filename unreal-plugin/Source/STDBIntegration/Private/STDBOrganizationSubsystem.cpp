// Copyright 2026 Arvikasoft.

#include "STDBOrganizationSubsystem.h"
#include "OrganizationConnectionCreator.h"
#include "TurboTwinConfigOverrides.h"
#include "WorkOSAuthSubsystem.h"
#include "WorkOSAuthToken.h"

// Include table headers to access Iter() and type definitions
#include "ModuleBindings/Tables/TToAdminUserTable.g.h"
#include "ModuleBindings/Tables/TToMyProjectsTable.g.h"
#include "ModuleBindings/Tables/TToMyProjectUsersTable.g.h"
#include "ModuleBindings/Tables/TToModuleDeploymentTable.g.h"
#include "ModuleBindings/Types/TToAdminUserType.g.h"
#include "ModuleBindings/Types/TToProjectType.g.h"
#include "ModuleBindings/Types/TToProjectUserType.g.h"
#include "ModuleBindings/Types/TToAdminRoleType.g.h"
#include "ModuleBindings/Types/TToProjectStatusType.g.h"
#include "ModuleBindings/Types/TToProjectUserRoleType.g.h"
#include "ModuleBindings/Types/TToModuleTypeType.g.h"
#include "ModuleBindings/Types/TToDeploymentStatusType.g.h"

#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY(LogSTDBOrganization);

void USTDBOrganizationSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	UE_LOG(LogSTDBOrganization, Log, TEXT("STDBOrganizationSubsystem initialized"));
}

void USTDBOrganizationSubsystem::Deinitialize()
{
	DisconnectFromOrgDB();

	Super::Deinitialize();

	UE_LOG(LogSTDBOrganization, Log, TEXT("STDBOrganizationSubsystem deinitialized"));
}

void USTDBOrganizationSubsystem::ConnectToOrgDB(const FString& InServerUri, const FString& Token)
{
	// The connection outlives a world, and an editor profile Apply can change the org under
	// it. Keeping it would list the old org's projects in the selector: drop it instead.
	const FString OrgDbName = GetOrgDatabaseName();
	if ((OrgConnection || PendingOrgConnection) && ConnectedOrgDbName != OrgDbName)
	{
		UE_LOG(LogSTDBOrganization, Log, TEXT("Org changed from '%s' to '%s'; dropping the old org connection"), *ConnectedOrgDbName, *OrgDbName);
		DisconnectFromOrgDB();
	}

	if (IsConnectedToOrgDB())
	{
		UE_LOG(LogSTDBOrganization, Warning, TEXT("Already connected to organization database"));
		return;
	}

	if (PendingOrgConnection != nullptr)
	{
		UE_LOG(LogSTDBOrganization, Warning, TEXT("Organization connection already in progress"));
		return;
	}

	ServerUri = InServerUri;
	SetUserState(EOrgUserState::Connecting);

	UE_LOG(LogSTDBOrganization, Log, TEXT("Connecting to organization database at %s..."), *ServerUri);

	// Create organization connection using the OrganizationConnectionCreator to avoid delegate conflicts
	UE_LOG(LogSTDBOrganization, Log, TEXT("Using org database: %s"), *OrgDbName);

	ConnectedOrgDbName = OrgDbName;
	PendingOrgConnection = CreateOrganizationConnection(
		ServerUri,
		OrgDbName,
		Token,
		this,
		GET_FUNCTION_NAME_CHECKED(USTDBOrganizationSubsystem, OnOrgModuleConnect),
		GET_FUNCTION_NAME_CHECKED(USTDBOrganizationSubsystem, OnOrgModuleDisconnect)
	);
	if (!PendingOrgConnection)
	{
		// Refused (untrusted server URL): show an error, not "Connecting" forever.
		SetUserState(EOrgUserState::Error);
	}
}

void USTDBOrganizationSubsystem::ConnectToOrgDBWithAuth(const FString& InServerUri)
{
	UWorkOSAuthSubsystem* AuthSubsystem = GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>();
	if (!AuthSubsystem)
	{
		UE_LOG(LogSTDBOrganization, Error, TEXT("WorkOS Auth subsystem not available"));
		SetUserState(EOrgUserState::Error);
		return;
	}

	if (!AuthSubsystem->HasValidToken())
	{
		UE_LOG(LogSTDBOrganization, Error, TEXT("No valid auth token available. Please login first."));
		SetUserState(EOrgUserState::Error);
		return;
	}

	FString Token = AuthSubsystem->GetIdToken();
	ConnectToOrgDB(InServerUri, Token);
}

void USTDBOrganizationSubsystem::DisconnectFromOrgDB()
{
	if (OrgConnection)
	{
		UE_LOG(LogSTDBOrganization, Log, TEXT("Disconnecting from organization database..."));
		DisconnectOrganizationConnection(OrgConnection);
		OrgConnection = nullptr;
	}

	if (PendingOrgConnection)
	{
		DisconnectOrganizationConnection(PendingOrgConnection);
		PendingOrgConnection = nullptr;
	}

	// Clear state
	CurrentUserInfo = FOrgUserInfo();
	AccessibleProjects.Empty();
	ResetProjectLocations();
	bOrgSubscriptionApplied = false;
	bAdminProjectListAnswered = false;
	SetUserState(EOrgUserState::NotConnected);
}

bool USTDBOrganizationSubsystem::IsConnectedToOrgDB() const
{
	return IsOrganizationConnectionActive(OrgConnection);
}

UTToDbConnection* USTDBOrganizationSubsystem::GetOrgConnection() const
{
	return OrgConnection;
}

bool USTDBOrganizationSubsystem::GetProjectById(int32 ProjectId, FOrgProject& OutProject) const
{
	for (const FProjectAccess& Access : AccessibleProjects)
	{
		if (Access.Project.Id == ProjectId)
		{
			OutProject = Access.Project;
			return true;
		}
	}
	return false;
}

bool USTDBOrganizationSubsystem::GetProjectByName(const FString& ProjectName, FOrgProject& OutProject) const
{
	for (const FProjectAccess& Access : AccessibleProjects)
	{
		if (Access.Project.ProjectName.Equals(ProjectName, ESearchCase::IgnoreCase))
		{
			OutProject = Access.Project;
			return true;
		}
	}
	return false;
}

bool USTDBOrganizationSubsystem::HasProjectAccess(int32 ProjectId) const
{
	for (const FProjectAccess& Access : AccessibleProjects)
	{
		if (Access.Project.Id == ProjectId)
		{
			return true;
		}
	}
	return false;
}

EProjectUserRole USTDBOrganizationSubsystem::GetProjectRole(int32 ProjectId) const
{
	for (const FProjectAccess& Access : AccessibleProjects)
	{
		if (Access.Project.Id == ProjectId)
		{
			return Access.Role;
		}
	}
	return EProjectUserRole::Unknown;
}

FString USTDBOrganizationSubsystem::GetOrgDatabaseName()
{
	// Format: {org}-org (e.g., "ttdev-org"). Org name resolution lives in TurboTwinConfig
	// so cmdline overrides (-TurboTwinOrg=) work consistently across modules.
	return FString::Printf(TEXT("%s-org"), *TurboTwinConfig::GetOrganizationName().ToLower());
}

FString USTDBOrganizationSubsystem::GetModuleDatabaseName(const FString& ProjectName, const FString& ModuleType)
{
	// Format: {org}-{projectName}-{moduleType}
	// Example: ttdev-snowdontowers-core
	return FString::Printf(TEXT("%s-%s-%s"), *TurboTwinConfig::GetOrganizationName().ToLower(), *ProjectName.ToLower(), *ModuleType.ToLower());
}

FString USTDBOrganizationSubsystem::GetProjectBasePrefix(const FString& ProjectName)
{
	// Format: {org}-{projectName}
	// Example: ttdev-snowdontowers
	return FString::Printf(TEXT("%s-%s"), *TurboTwinConfig::GetOrganizationName().ToLower(), *ProjectName.ToLower());
}

void USTDBOrganizationSubsystem::SetUserState(EOrgUserState NewState)
{
	if (UserState != NewState)
	{
		UE_LOG(LogSTDBOrganization, Log, TEXT("Organization user state changed: %d -> %d"), (int32)UserState, (int32)NewState);
		UserState = NewState;
		OnUserStateChanged.Broadcast(NewState);
	}
}

void USTDBOrganizationSubsystem::OnOrgModuleConnect(UTToDbConnection* Connection, FSpacetimeDBIdentity Identity, const FString& Token)
{
	// A connection DisconnectFromOrgDB dropped mid-handshake can still report its connect.
	if (Connection != PendingOrgConnection && Connection != OrgConnection)
	{
		return;
	}

	UE_LOG(LogSTDBOrganization, Log, TEXT("Connected to organization database. Identity: %s"), *Identity.ToHex());

	OrgConnection = Connection;
	PendingOrgConnection = nullptr;
	CurrentIdentity = Identity;
	CurrentUserInfo.IdentityHex = Identity.ToHex();

	// Set up table subscriptions
	SetupTableSubscriptions();

	// Broadcast connection event
	OnOrgConnected.Broadcast(Connection, Identity);

	// The connection triggers client_connected which auto-registers the user
	// We need to call updateUsername to set the email from WorkOS auth
	CallUpdateUsername();
}

void USTDBOrganizationSubsystem::OnOrgModuleDisconnect(UTToDbConnection* Connection, const FString& Error)
{
	// DisconnectFromOrgDB forgets a connection at once and its close arrives frames later,
	// when the next connection may be pending already: that late close must not tear it down.
	if (Connection != OrgConnection && Connection != PendingOrgConnection)
	{
		return;
	}

	UE_LOG(LogSTDBOrganization, Warning, TEXT("Disconnected from organization database. Error: %s"), *Error);

	OrgConnection = nullptr;
	PendingOrgConnection = nullptr;
	CurrentUserInfo = FOrgUserInfo();
	AccessibleProjects.Empty();
	ResetProjectLocations();
	bOrgSubscriptionApplied = false;
	bAdminProjectListAnswered = false;
	SetUserState(EOrgUserState::NotConnected);

	OnOrgDisconnected.Broadcast(Error);
}

void USTDBOrganizationSubsystem::SetupTableSubscriptions()
{
	if (!OrgConnection || !OrgConnection->Db)
	{
		return;
	}

	UE_LOG(LogSTDBOrganization, Log, TEXT("Setting up organization table subscriptions..."));

	// Bind to admin_user table events
	OrgConnection->Db->AdminUser->OnInsert.AddDynamic(this, &USTDBOrganizationSubsystem::HandleAdminUserInsert);
	OrgConnection->Db->AdminUser->OnUpdate.AddDynamic(this, &USTDBOrganizationSubsystem::HandleAdminUserUpdate);

	// Bind to my_projects / my_project_users view events. C++ view bindings
	// deliver row changes as delete+insert: OnUpdate never fires,
	// so only Insert/Delete are bound.
	OrgConnection->Db->MyProjects->OnInsert.AddDynamic(this, &USTDBOrganizationSubsystem::HandleProjectInsert);
	OrgConnection->Db->MyProjects->OnDelete.AddDynamic(this, &USTDBOrganizationSubsystem::HandleProjectDelete);

	OrgConnection->Db->MyProjectUsers->OnInsert.AddDynamic(this, &USTDBOrganizationSubsystem::HandleProjectUserInsert);
	OrgConnection->Db->MyProjectUsers->OnDelete.AddDynamic(this, &USTDBOrganizationSubsystem::HandleProjectUserDelete);

	// Subscribe to all tables to receive initial data. project/project_user
	// went PRIVATE (UC1 Phase A) — clients must read the caller-scoped my_*
	// views; subscribing to the raw tables fails the whole subscription set.
	TArray<FString> Queries;
	Queries.Add(TEXT("SELECT * FROM admin_user"));
	Queries.Add(TEXT("SELECT * FROM my_projects"));
	Queries.Add(TEXT("SELECT * FROM my_project_users"));
	Queries.Add(TEXT("SELECT * FROM module_deployment"));

	FTToOnSubscriptionError ErrorDelegate;
	ErrorDelegate.BindDynamic(this, &USTDBOrganizationSubsystem::HandleSubscriptionError);
	FTToOnSubscriptionApplied AppliedDelegate;
	AppliedDelegate.BindDynamic(this, &USTDBOrganizationSubsystem::HandleSubscriptionApplied);

	OrgConnection->SubscriptionBuilder()
		->OnApplied(AppliedDelegate)
		->OnError(ErrorDelegate)
		->Subscribe(Queries);
}

void USTDBOrganizationSubsystem::HandleSubscriptionApplied(FTToSubscriptionEventContext Context)
{
	UE_LOG(LogSTDBOrganization, Log, TEXT("Org subscription applied"));
	bOrgSubscriptionApplied = true;
	// Re-announce the (possibly empty) list: listeners waiting on "more may sync" can decide now.
	UpdateAccessibleProjects();
}

void USTDBOrganizationSubsystem::HandleSubscriptionError(FTToErrorContext Context)
{
	UE_LOG(LogSTDBOrganization, Error, TEXT("Org subscription failed: %s"), *Context.Error);
}

// ========== Table Event Handlers ==========

void USTDBOrganizationSubsystem::HandleAdminUserInsert(const FTToEventContext& Context, const FTToAdminUserType& NewRow)
{
	if (NewRow.Identity == CurrentIdentity)
	{
		UE_LOG(LogSTDBOrganization, Log, TEXT("Organization user row inserted for current user"));
		UpdateUserInfoFromTable();
	}
}

void USTDBOrganizationSubsystem::HandleAdminUserUpdate(const FTToEventContext& Context, const FTToAdminUserType& OldRow, const FTToAdminUserType& NewRow)
{
	if (NewRow.Identity == CurrentIdentity)
	{
		UE_LOG(LogSTDBOrganization, Log, TEXT("Organization user row updated for current user"));
		UpdateUserInfoFromTable();
	}
}

void USTDBOrganizationSubsystem::HandleProjectInsert(const FTToEventContext& Context, const FTToProjectType& NewRow)
{
	UE_LOG(LogSTDBOrganization, Log, TEXT("Project inserted: %s"), *NewRow.ProjectName);
	UpdateAccessibleProjects();
}

void USTDBOrganizationSubsystem::HandleProjectDelete(const FTToEventContext& Context, const FTToProjectType& DeletedRow)
{
	UE_LOG(LogSTDBOrganization, Log, TEXT("Project deleted: %s"), *DeletedRow.ProjectName);
	UpdateAccessibleProjects();
}

void USTDBOrganizationSubsystem::HandleProjectUserInsert(const FTToEventContext& Context, const FTToProjectUserType& NewRow)
{
	if (NewRow.UserIdentity == CurrentIdentity)
	{
		UE_LOG(LogSTDBOrganization, Log, TEXT("Project user access added for current user"));
		UpdateAccessibleProjects();
	}
}

void USTDBOrganizationSubsystem::HandleProjectUserDelete(const FTToEventContext& Context, const FTToProjectUserType& DeletedRow)
{
	if (DeletedRow.UserIdentity == CurrentIdentity)
	{
		UE_LOG(LogSTDBOrganization, Log, TEXT("Project user access removed for current user"));
		UpdateAccessibleProjects();
	}
}

void USTDBOrganizationSubsystem::UpdateUserInfoFromTable()
{
	if (!OrgConnection || !OrgConnection->Db || !OrgConnection->Db->AdminUser)
	{
		return;
	}

	// Find our user row in the admin_user table via unique Identity index
	const FTToAdminUserType User = OrgConnection->Db->AdminUser->Identity->Find(CurrentIdentity);
	if (User.Identity == CurrentIdentity)
	{
		CurrentUserInfo.IdentityHex = User.Identity.ToHex();
		CurrentUserInfo.Username = User.Username.IsSet() ? User.Username.Value : FString();
		CurrentUserInfo.bIsConnected = User.IsConnected;

		// Assign admin role directly from binding type
		CurrentUserInfo.Role = User.Role;

		UE_LOG(LogSTDBOrganization, Log, TEXT("User info updated - Username: %s, Role: %d"),
			*CurrentUserInfo.Username, (int32)CurrentUserInfo.Role);

		SetUserState(EOrgUserState::Connected_Registered);
		OnUserInfoUpdated.Broadcast(CurrentUserInfo);

		// Now that user is registered, update accessible projects
		UpdateAccessibleProjects();
		return;
	}

	// User not found in table yet - still needs registration
	SetUserState(EOrgUserState::Connected_NeedsRegistration);
}

void USTDBOrganizationSubsystem::UpdateAccessibleProjects()
{
	if (!OrgConnection || !OrgConnection->Db)
	{
		return;
	}

	AccessibleProjects.Empty();

	// OrgAdmins have access to all projects
	bool bIsSuperAdmin = (CurrentUserInfo.Role == ETToAdminRoleType::OrgAdmin);

	// Build map of projects the caller can see (member + public projects)
	TMap<uint32, FOrgProject> ProjectMap;
	for (const FTToProjectType& Project : OrgConnection->Db->MyProjects->Iter())
	{
		FOrgProject OrgProject;
		OrgProject.Id = static_cast<int32>(Project.Id);
		OrgProject.ProjectName = Project.ProjectName;
		OrgProject.DisplayName = Project.DisplayName;
		OrgProject.Description = Project.Description;

		// Map project status
		switch (Project.Status)
		{
		case ETToProjectStatusType::Active:
			OrgProject.Status = EProjectStatus::Active;
			break;
		case ETToProjectStatusType::Suspended:
			OrgProject.Status = EProjectStatus::Suspended;
			break;
		case ETToProjectStatusType::Archived:
			OrgProject.Status = EProjectStatus::Archived;
			break;
		default:
			OrgProject.Status = EProjectStatus::Unknown;
			break;
		}

		ProjectMap.Add(Project.Id, OrgProject);

		// SuperAdmins get access to all projects as ProjectAdmin
		if (bIsSuperAdmin)
		{
			FProjectAccess Access;
			Access.Project = OrgProject;
			Access.Role = EProjectUserRole::ProjectAdmin;
			AccessibleProjects.Add(Access);
		}
	}

	// For non-SuperAdmins, build access list from the my_project_users view
	if (!bIsSuperAdmin)
	{
		for (const FTToProjectUserType& ProjectUser : OrgConnection->Db->MyProjectUsers->Iter())
		{
			if (ProjectUser.UserIdentity == CurrentIdentity)
			{
				if (FOrgProject* Project = ProjectMap.Find(ProjectUser.ProjectId))
				{
					FProjectAccess Access;
					Access.Project = *Project;

					// Map project user role
					switch (ProjectUser.Role)
					{
					case ETToProjectUserRoleType::ProjectAdmin:
						Access.Role = EProjectUserRole::ProjectAdmin;
						break;
					case ETToProjectUserRoleType::ProjectWriter:
						Access.Role = EProjectUserRole::ProjectWriter;
						break;
					case ETToProjectUserRoleType::ProjectReader:
						Access.Role = EProjectUserRole::ProjectReader;
						break;
					default:
						Access.Role = EProjectUserRole::Unknown;
						break;
					}

					AccessibleProjects.Add(Access);
				}
			}
		}
	}

	// my_projects only carries member + public projects. Org admins are entitled
	// to every project (their access is claim-derived server-side, with no
	// ProjectUser rows post-B4), so fetch the full org list via the
	// admin_list_projects procedure and merge asynchronously.
	if (bIsSuperAdmin && OrgConnection->Procedures)
	{
		FTToOnAdminListProjectsComplete Callback;
		Callback.BindDynamic(this, &USTDBOrganizationSubsystem::HandleAdminListProjects);
		OrgConnection->Procedures->AdminListProjects(Callback);
	}

	UE_LOG(LogSTDBOrganization, Log, TEXT("Accessible projects updated. Count: %d"), AccessibleProjects.Num());
	OnProjectsUpdated.Broadcast();
}

void USTDBOrganizationSubsystem::HandleAdminListProjects(const FTToProcedureEventContext& Context, const FString& Result, bool bSuccess)
{
	if (!OrgConnection)
	{
		return; // Stale reply after disconnect
	}

	// Any answer, even a failed or empty one, makes the list final (IsProjectListFinal):
	// the flow must not wait forever on an admin with no projects.
	bAdminProjectListAnswered = true;

	if (!bSuccess)
	{
		UE_LOG(LogSTDBOrganization, Warning, TEXT("admin_list_projects failed"));
		OnProjectsUpdated.Broadcast();
		return;
	}

	// Envelope: {"success":bool,"data":{"projects":[{id,project_name,display_name,description,status,...}]}}
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Result);
	const TSharedPtr<FJsonObject>* Data = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Projects = nullptr;
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()
		|| !Root->GetBoolField(TEXT("success"))
		|| !Root->TryGetObjectField(TEXT("data"), Data) || !Data
		|| !(*Data)->TryGetArrayField(TEXT("projects"), Projects) || !Projects)
	{
		UE_LOG(LogSTDBOrganization, Warning, TEXT("Bad admin_list_projects envelope: %s"), *Result);
		OnProjectsUpdated.Broadcast();
		return;
	}

	bool bAdded = false;
	for (const TSharedPtr<FJsonValue>& Value : *Projects)
	{
		const TSharedPtr<FJsonObject>* Obj = nullptr;
		if (!Value->TryGetObject(Obj) || !Obj)
		{
			continue;
		}

		const int32 ProjectId = static_cast<int32>((*Obj)->GetNumberField(TEXT("id")));
		if (HasProjectAccess(ProjectId))
		{
			continue; // Already present via my_projects
		}

		FProjectAccess Access;
		Access.Project.Id = ProjectId;
		Access.Project.ProjectName = (*Obj)->GetStringField(TEXT("project_name"));
		Access.Project.DisplayName = (*Obj)->GetStringField(TEXT("display_name"));
		Access.Project.Description = (*Obj)->GetStringField(TEXT("description"));

		const FString Status = (*Obj)->GetStringField(TEXT("status"));
		if (Status == TEXT("Active"))
		{
			Access.Project.Status = EProjectStatus::Active;
		}
		else if (Status == TEXT("Suspended"))
		{
			Access.Project.Status = EProjectStatus::Suspended;
		}
		else if (Status == TEXT("Archived"))
		{
			Access.Project.Status = EProjectStatus::Archived;
		}
		else
		{
			Access.Project.Status = EProjectStatus::Unknown;
		}

		Access.Role = EProjectUserRole::ProjectAdmin;
		AccessibleProjects.Add(Access);
		bAdded = true;
	}

	UE_LOG(LogSTDBOrganization, Log, TEXT("Admin project list merged. Count: %d (added: %d)"), AccessibleProjects.Num(), bAdded ? 1 : 0);
	OnProjectsUpdated.Broadcast(); // also when nothing was added: the list is final now
}

void USTDBOrganizationSubsystem::CallUpdateUsername()
{
	if (!OrgConnection)
	{
		return;
	}

	// Get email from WorkOS auth
	UWorkOSAuthSubsystem* AuthSubsystem = GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>();
	if (!AuthSubsystem || !AuthSubsystem->HasValidToken())
	{
		UE_LOG(LogSTDBOrganization, Warning, TEXT("No valid auth token - cannot update username"));
		return;
	}

	UWorkOSAuthToken* Token = AuthSubsystem->GetToken();
	if (!Token)
	{
		return;
	}

	FString Email = Token->GetEmail();
	if (Email.IsEmpty())
	{
		UE_LOG(LogSTDBOrganization, Warning, TEXT("No email in auth token"));
		return;
	}

	UE_LOG(LogSTDBOrganization, Log, TEXT("Calling updateUsername with email: %s"), *Email);

	// Call the updateUsername reducer
	OrgConnection->Reducers->UpdateUsername(Email);
}

FString USTDBOrganizationSubsystem::GetConnectionPrefixForProject(int32 ProjectId, const FString& ProjectName) const
{
	// Look up the Core deployment's database_name from the module_deployment table
	if (OrgConnection && OrgConnection->Db && OrgConnection->Db->ModuleDeployment)
	{
		// Use ProjectId BTree index instead of iterating all deployments
		TArray<FTToModuleDeploymentType> Deployments = OrgConnection->Db->ModuleDeployment->ProjectId->Filter(static_cast<uint32>(ProjectId));
		for (const FTToModuleDeploymentType& Deployment : Deployments)
		{
			if (Deployment.ModuleType == ETToModuleTypeType::Core)
			{
				// Strip the "-core" suffix to get the connection prefix
				FString Prefix = Deployment.DatabaseName;
				if (Prefix.RemoveFromEnd(TEXT("-core")))
				{
					UE_LOG(LogSTDBOrganization, Log,
						TEXT("Resolved connection prefix for project '%s' (ID %d) from deployment: '%s'"),
						*ProjectName, ProjectId, *Prefix);
					return Prefix;
				}
			}
		}
	}

	// Fallback to constructed prefix if no deployment data available
	FString Fallback = GetProjectBasePrefix(ProjectName);
	UE_LOG(LogSTDBOrganization, Warning,
		TEXT("No Core deployment found for project '%s' (ID %d), falling back to constructed prefix: '%s'"),
		*ProjectName, ProjectId, *Fallback);
	return Fallback;
}

bool USTDBOrganizationSubsystem::HasTelemetryDeployment(const FString& ConnectionPrefix) const
{
	if (!OrgConnection || !OrgConnection->Db || !OrgConnection->Db->ModuleDeployment)
	{
		return true; // no deployment data: assume the standard project modules
	}

	// The prefix comes from the Core row's database_name (GetConnectionPrefixForProject), so
	// find that row to learn the project, then look at the project's other deployments.
	const FString CoreDatabaseName = ConnectionPrefix + TEXT("-core");
	for (const FTToModuleDeploymentType& Core : OrgConnection->Db->ModuleDeployment->Iter())
	{
		if (Core.ModuleType != ETToModuleTypeType::Core || !Core.DatabaseName.Equals(CoreDatabaseName, ESearchCase::IgnoreCase))
		{
			continue;
		}
		for (const FTToModuleDeploymentType& Deployment : OrgConnection->Db->ModuleDeployment->ProjectId->Filter(Core.ProjectId))
		{
			if (Deployment.ModuleType == ETToModuleTypeType::Telemetry && Deployment.Status == ETToDeploymentStatusType::Active)
			{
				return true;
			}
		}
		return false;
	}

	return true; // project not listed: assume the standard project modules
}

void USTDBOrganizationSubsystem::RequestProjectLocations()
{
	if (bProjectLocationsRequested || !OrgConnection || !OrgConnection->Procedures)
	{
		return;
	}
	bProjectLocationsRequested = true;

	FTToOnGetProjectLocationsComplete Callback;
	Callback.BindDynamic(this, &USTDBOrganizationSubsystem::HandleGetProjectLocations);
	bAwaitingProjectLocations = true;
	OrgConnection->Procedures->GetProjectLocations(Callback);
}

void USTDBOrganizationSubsystem::RefreshProjectLocations()
{
	ResetProjectLocations();
	RequestProjectLocations(); // no-op until connected; the project list asks then
}

void USTDBOrganizationSubsystem::ResetProjectLocations()
{
	ProjectLocations.Empty();
	bProjectLocationsRequested = false;
	ProjectLocationRetries = 0;
	bAwaitingProjectLocations = false;
	if (ProjectLocationRetryHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ProjectLocationRetryHandle);
		ProjectLocationRetryHandle.Reset();
	}
}

void USTDBOrganizationSubsystem::ScheduleProjectLocationRetry(const TCHAR* Reason)
{
	constexpr int32 MaxRetries = 3;
	if (ProjectLocationRetryHandle.IsValid())
	{
		return; // one already pending
	}
	if (ProjectLocationRetries >= MaxRetries)
	{
		UE_LOG(LogSTDBOrganization, Warning, TEXT("get_project_locations: %s; giving up after %d retries, projects show no location"), Reason, ProjectLocationRetries);
		return;
	}
	++ProjectLocationRetries;
	const float DelaySeconds = 2.f * ProjectLocationRetries; // 2 s, 4 s, 6 s
	UE_LOG(LogSTDBOrganization, Warning, TEXT("get_project_locations: %s; retry %d/%d in %.0f s"), Reason, ProjectLocationRetries, MaxRetries, DelaySeconds);

	ProjectLocationRetryHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
	{
		ProjectLocationRetryHandle.Reset();
		bProjectLocationsRequested = false;
		RequestProjectLocations();
		return false; // one shot
	}), DelaySeconds);
}

bool USTDBOrganizationSubsystem::FindProjectLocation(int32 ProjectId, FVector& OutLocation) const
{
	if (const FVector* Found = ProjectLocations.Find(ProjectId))
	{
		OutLocation = *Found;
		return true;
	}
	return false;
}

void USTDBOrganizationSubsystem::HandleGetProjectLocations(const FTToProcedureEventContext& Context, const FString& Result, bool bSuccess)
{
	if (!OrgConnection || !bProjectLocationsRequested)
	{
		return; // Stale reply after disconnect
	}
	bAwaitingProjectLocations = false;

	if (!bSuccess)
	{
		ScheduleProjectLocationRetry(TEXT("call failed"));
		return;
	}

	// Envelope: {"success":bool,"data":{"locations":[{project_id,lat,lon,alt}]}}
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Result);
	const TSharedPtr<FJsonObject>* Data = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Locations = nullptr;
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()
		|| !Root->GetBoolField(TEXT("success"))
		|| !Root->TryGetObjectField(TEXT("data"), Data) || !Data
		|| !(*Data)->TryGetArrayField(TEXT("locations"), Locations) || !Locations)
	{
		UE_LOG(LogSTDBOrganization, Warning, TEXT("Bad get_project_locations envelope: %s"), *Result);
		ScheduleProjectLocationRetry(TEXT("bad envelope"));
		return;
	}

	ProjectLocations.Empty();
	for (const TSharedPtr<FJsonValue>& Value : *Locations)
	{
		const TSharedPtr<FJsonObject>* Obj = nullptr;
		double ProjectId = 0.0, Lat = 0.0, Lon = 0.0, Alt = 0.0;
		if (Value.IsValid() && Value->TryGetObject(Obj) && Obj
			&& (*Obj)->TryGetNumberField(TEXT("project_id"), ProjectId)
			&& (*Obj)->TryGetNumberField(TEXT("lat"), Lat)
			&& (*Obj)->TryGetNumberField(TEXT("lon"), Lon))
		{
			(*Obj)->TryGetNumberField(TEXT("alt"), Alt);
			ProjectLocations.Add(static_cast<int32>(ProjectId), FVector(Lat, Lon, Alt));
		}
	}

	UE_LOG(LogSTDBOrganization, Log, TEXT("Project locations received: %d"), ProjectLocations.Num());
	if (ProjectLocations.Num() == 0 && AccessibleProjects.Num() > 0 && ProjectLocationRetries == 0)
	{
		// The org skips a core that does not answer, so an empty list can be a transient
		// failure of every read (seen once in a fresh session's first call). Retry it once
		// only: an org whose projects have no location set answers empty every time.
		ScheduleProjectLocationRetry(TEXT("empty answer"));
	}
	OnProjectsUpdated.Broadcast();
}
