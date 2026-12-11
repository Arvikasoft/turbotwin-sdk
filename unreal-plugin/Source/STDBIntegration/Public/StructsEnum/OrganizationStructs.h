// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "ModuleBindings/Types/TToAdminRoleType.g.h"
#include "OrganizationStructs.generated.h"

/**
 * User's registration and connection state with the organization module.
 */
UENUM(BlueprintType)
enum class EOrgUserState : uint8
{
	/** Not connected to the organization database */
	NotConnected UMETA(DisplayName = "Not Connected"),
	/** Currently connecting to the organization database */
	Connecting UMETA(DisplayName = "Connecting"),
	/** Connected but not yet registered (needs to call updateUsername) */
	Connected_NeedsRegistration UMETA(DisplayName = "Connected - Needs Registration"),
	/** Connected but registration is pending approval */
	Connected_Pending UMETA(DisplayName = "Connected - Pending Approval"),
	/** Connected and fully registered */
	Connected_Registered UMETA(DisplayName = "Connected - Registered"),
	/** Connection error occurred */
	Error UMETA(DisplayName = "Error")
};

/**
 * Project status values.
 * Maps to ProjectStatus enum from rust-admin-module.
 */
UENUM(BlueprintType)
enum class EProjectStatus : uint8
{
	/** Project is active and operational */
	Active UMETA(DisplayName = "Active"),
	/** Project is temporarily suspended */
	Suspended UMETA(DisplayName = "Suspended"),
	/** Project is archived and inactive */
	Archived UMETA(DisplayName = "Archived"),
	/** Unknown status */
	Unknown UMETA(DisplayName = "Unknown")
};

/**
 * User roles within a specific project.
 * Maps to ProjectUserRole enum from rust-admin-module.
 */
UENUM(BlueprintType)
enum class EProjectUserRole : uint8
{
	/** Can manage project settings and assign users */
	ProjectAdmin UMETA(DisplayName = "Project Admin"),
	/** Can create and modify project content */
	ProjectWriter UMETA(DisplayName = "Project Writer"),
	/** Read-only access to project content */
	ProjectReader UMETA(DisplayName = "Project Reader"),
	/** Unknown role */
	Unknown UMETA(DisplayName = "Unknown")
};

/**
 * Structure representing a project in the organization database.
 */
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FOrgProject
{
	GENERATED_BODY()

public:
	/** Auto-increment primary key */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Organization")
	int32 Id = 0;

	/** Unique project identifier (e.g., "snowdondemo") */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Organization")
	FString ProjectName;

	/** Human-readable display name (e.g., "Snowdon Demo") */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Organization")
	FString DisplayName;

	/** Project description */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Organization")
	FString Description;

	/** Project status (Active, Suspended, Archived) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Organization")
	EProjectStatus Status = EProjectStatus::Unknown;
};

/**
 * Structure representing a user's access to a project with their role.
 */
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FProjectAccess
{
	GENERATED_BODY()

public:
	/** The project information */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Organization")
	FOrgProject Project;

	/** User's role within this project */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Organization")
	EProjectUserRole Role = EProjectUserRole::Unknown;
};

/**
 * Structure representing the current organization user's information.
 */
USTRUCT(BlueprintType)
struct STDBINTEGRATION_API FOrgUserInfo
{
	GENERATED_BODY()

public:
	/** SpacetimeDB identity hex string */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Organization")
	FString IdentityHex;

	/** Display name / email for the user */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Organization")
	FString Username;

	/** Organization role (OrgAdmin, OrgViewer, or Member) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Organization")
	ETToAdminRoleType Role = ETToAdminRoleType::Member;

	/** Whether the user is currently connected */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Organization")
	bool bIsConnected = false;
};
