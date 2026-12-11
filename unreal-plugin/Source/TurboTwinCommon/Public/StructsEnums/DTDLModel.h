// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "DTDLStructsEnums.h"
#include "DTDLModel.generated.h"

UENUM(BlueprintType)
enum class EModelType : uint8 
{
	None,
	Root,
	Branch,
	Leaf
};

USTRUCT(BlueprintType)
struct FDTDLModel
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Type;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<FString> Types;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Extends;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<FString> ExtendsList;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString RootDirectory;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FString ChildDirectory;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	EModelType ModelType = EModelType::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TArray<FString> ContextV3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	TMap<FString, FString> DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FDTDLContents Contents;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	FDTDLContents InheritedContents;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	bool bIsLocal = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	int32 Index = 0;

	void ResetModel()
	{
		Contents.Properties.Empty();
		Contents.Relationships.Empty();
		Contents.Components.Empty();
		Contents.Telemetries.Empty();

		InheritedContents.Properties.Empty();
		InheritedContents.Relationships.Empty();
		InheritedContents.Components.Empty();
		InheritedContents.Telemetries.Empty();
	}

	bool operator==(const FDTDLModel& Other) const
	{
		return Id == Other.Id;
	}

	// Assignment operator overload
	FDTDLModel& operator=(const FDTDLModel& Other)
	{
		if (this != &Other) // protect against invalid self-assignment
		{
			Id = Other.Id;
			Type = Other.Type;
			Types = Other.Types;
			Extends = Other.Extends;
			ExtendsList = Other.ExtendsList;
			Name = Other.Name;
			RootDirectory = Other.RootDirectory;
			ChildDirectory = Other.ChildDirectory;
			ModelType = Other.ModelType;
			ContextV3 = Other.ContextV3;
			DisplayName = Other.DisplayName;
			Contents = Other.Contents;
			InheritedContents = Other.InheritedContents;
			bIsLocal = Other.bIsLocal;
			Index = Other.Index;
		}
		return *this;
	}

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Default")
	bool bHasTurboTwinComponent = false;
};