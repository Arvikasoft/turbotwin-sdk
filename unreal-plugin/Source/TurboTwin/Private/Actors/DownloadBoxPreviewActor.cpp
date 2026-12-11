// Copyright 2026 Arvikasoft.

#include "Actors/DownloadBoxPreviewActor.h"

#include "Components/DownloadBoundsBoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProjectSettings/TurboTwinSettings.h"
#include "UObject/ConstructorHelpers.h"

ADownloadBoxPreviewActor::ADownloadBoxPreviewActor()
{
	PrimaryActorTick.bCanEverTick = true;
#if WITH_EDITORONLY_DATA
	bIsEditorOnlyActor = true; // a test bench: never cooked into builds
#endif

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cube = CubeFinder.Succeeded() ? CubeFinder.Object : nullptr;

	for (int32 i = 0; i < NumBoxes; ++i)
	{
		UStaticMeshComponent* Box = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Box%d"), i));
		Box->SetupAttachment(Root);
		Box->SetStaticMesh(Cube);
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Box->SetCastShadow(false);
		Boxes.Add(Box);

		UStaticMeshComponent* Model = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Model%d"), i));
		Model->SetupAttachment(Root);
		Model->SetStaticMesh(Cube);
		Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Models.Add(Model);

		UTextRenderComponent* Label = CreateDefaultSubobject<UTextRenderComponent>(*FString::Printf(TEXT("Label%d"), i));
		Label->SetupAttachment(Root);
		Label->SetHorizontalAlignment(EHTA_Center);
		Label->SetVerticalAlignment(EVRTA_TextCenter);
		Label->SetWorldSize(120.f);
		Label->SetTextRenderColor(FColor::White);
		Labels.Add(Label);
	}

	// Example model colours: process area, haul trucks, loaders, drill rigs.
	Colors = {
		FLinearColor::FromSRGBColor(FColor(0x3D, 0xDC, 0x84)),
		FLinearColor::FromSRGBColor(FColor(0xFF, 0xE1, 0x4D)),
		FLinearColor::FromSRGBColor(FColor(0xFF, 0x5C, 0xE1)),
		FLinearColor::FromSRGBColor(FColor(0xFF, 0x9A, 0x3C)),
	};
}

void ADownloadBoxPreviewActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	EnsureMIDs();
	Layout();
	UpdateBoxes(); // show the state right away, even before the viewport ticks
}

void ADownloadBoxPreviewActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bAnimate)
	{
		Time += DeltaSeconds * Speed;
	}
	EnsureMIDs();
	UpdateBoxes();
}

void ADownloadBoxPreviewActor::EnsureMIDs()
{
	UMaterialInterface* Mat = Material;
	if (!Mat)
	{
		const UTurboTwinSettings* Settings = GetDefault<UTurboTwinSettings>();
		Mat = Settings ? Settings->DownloadBoundsMaterial.LoadSynchronous() : nullptr;
	}
	if (!Mat || (Mat == MIDParent && MIDs.Num() == NumBoxes))
	{
		return;
	}
	MIDs.Reset();
	for (int32 i = 0; i < NumBoxes; ++i)
	{
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Mat, this);
		if (Boxes.IsValidIndex(i) && Boxes[i])
		{
			Boxes[i]->SetMaterial(0, MID);
		}
		MIDs.Add(MID);
	}
	MIDParent = Mat;
}

void ADownloadBoxPreviewActor::Layout()
{
	if (Boxes.Num() != NumBoxes || Models.Num() != NumBoxes || Labels.Num() != NumBoxes)
	{
		return;
	}
	const FVector Half = BoxSize * 0.5;
	const double BoxHalfZ = bFootprintOnly ? UDownloadBoundsBoxComponent::FootprintHalfHeightCm : Half.Z;
	const int32 Count = Mode == EDownloadBoxPreviewMode::Lineup ? NumBoxes : 1;
	const double Step = BoxSize.X + Spacing;

	for (int32 i = 0; i < NumBoxes; ++i)
	{
		const bool bUsed = i < Count;
		const double X = (i - (Count - 1) * 0.5) * Step;
		// Engine cube is 100uu (±50 local): scale = half-extent / 50. Boxes sit on the pivot.
		Boxes[i]->SetRelativeLocation(FVector(X, 0.0, BoxHalfZ));
		Boxes[i]->SetRelativeScale3D(FVector(Half.X, Half.Y, BoxHalfZ) / 50.0);
		Boxes[i]->SetVisibility(bUsed);

		Models[i]->SetRelativeLocation(FVector(X, 0.0, BoxSize.Z * 0.3));
		Models[i]->SetRelativeScale3D(FVector(BoxSize.X * 0.8, BoxSize.Y * 0.8, BoxSize.Z * 0.6) / 100.0);
		Models[i]->SetVisibility(false);

		// On the ground in front of the box, readable from -Y.
		Labels[i]->SetRelativeLocation(FVector(X, -Half.Y - 150.0, 60.0));
		Labels[i]->SetRelativeRotation(FRotator(0.0, -90.0, 0.0));
		Labels[i]->SetVisibility(bUsed);
	}
}

void ADownloadBoxPreviewActor::UpdateBoxes()
{
	if (MIDs.Num() != NumBoxes || Boxes.Num() != NumBoxes)
	{
		return;
	}
	const double BoxHalfZ = bFootprintOnly ? UDownloadBoundsBoxComponent::FootprintHalfHeightCm : BoxSize.Z * 0.5;
	const float T = Time;

	auto Apply = [&](int32 i, float InStage, float InProgress, float InDissolve, float InHighlight,
		bool bBoxVisible, bool bModelVisible, const TCHAR* Text)
	{
		Boxes[i]->SetVisibility(bBoxVisible);
		Models[i]->SetVisibility(bModelVisible && bShowModel);
		Labels[i]->SetText(FText::FromString(Text));
		const FLinearColor Color = Colors.Num() > 0 ? Colors[i % Colors.Num()] : FLinearColor(0.2f, 0.8f, 1.0f, 1.0f);
		MIDs[i]->SetVectorParameterValue(TEXT("BoxColor"), Color);
		const float FloorZ = static_cast<float>(Boxes[i]->GetComponentLocation().Z - BoxHalfZ);
		UDownloadBoundsBoxComponent::ApplyMaterialParams(MIDs[i], InStage, InProgress, InDissolve, InHighlight,
			FloorZ, 2.f * static_cast<float>(BoxHalfZ));
	};

	if (Mode == EDownloadBoxPreviewMode::Lineup)
	{
		Apply(0, 0.f, 0.f, 0.f, 0.f, true, false, TEXT("Waiting"));
		Apply(1, 1.f, 0.12f + 0.83f * FMath::Frac(T / 6.f), 0.f, bHighlightDownloading ? 1.f : 0.f, true, false, TEXT("Downloading"));
		Apply(2, 3.f, 1.f, 0.f, 0.f, true, false, TEXT("Not loaded"));
		// Loaded loops: dissolve over the model, model alone, then back to a full download box.
		const float C = FMath::Fmod(T, 4.5f);
		if (C < 1.2f)
		{
			Apply(3, 4.f, 1.f, C / 1.2f, 0.f, true, true, TEXT("Loaded"));
		}
		else if (C < 3.8f)
		{
			Apply(3, 4.f, 1.f, 1.f, 0.f, false, true, TEXT("Loaded"));
		}
		else
		{
			Apply(3, 1.f, 1.f, 0.f, 0.f, true, false, TEXT("Loaded"));
		}
		return;
	}

	if (!bAnimate)
	{
		Apply(0, Stage, Progress, Dissolve, Highlight, true, Stage >= 3.5f, TEXT("Manual"));
		return;
	}

	// Lifecycle: waiting 2s, downloading 6s, dissolve 1.2s, model 3.3s, pause 1s.
	const float C = FMath::Fmod(T, 13.5f);
	if (C < 2.f)
	{
		Apply(0, 0.f, 0.f, 0.f, 0.f, true, false, TEXT("Waiting"));
	}
	else if (C < 8.f)
	{
		Apply(0, 1.f, (C - 2.f) / 6.f, 0.f, Highlight, true, false, TEXT("Downloading"));
	}
	else if (C < 9.2f)
	{
		Apply(0, 4.f, 1.f, (C - 8.f) / 1.2f, 0.f, true, true, TEXT("Loaded"));
	}
	else if (C < 12.5f)
	{
		Apply(0, 4.f, 1.f, 1.f, 0.f, false, true, TEXT("Loaded"));
	}
	else
	{
		Apply(0, 0.f, 0.f, 0.f, 0.f, false, false, TEXT(""));
	}
}
