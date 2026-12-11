// Copyright 2026 Arvikasoft.

#include "UI/Camera/CameraSettingsSaveGame.h"

void UCameraSettingsSaveGame::CopyTunables(UObject& Dst, const UObject& Src)
{
	// The UPROPERTYs declared on this class define the tunable set; each is matched
	// by name on both endpoints so the same walk serves save (settings -> savegame)
	// and apply (savegame -> settings).
	for (TFieldIterator<FProperty> It(StaticClass(), EFieldIteratorFlags::ExcludeSuper); It; ++It)
	{
		const FProperty* Template = *It;
		const FProperty* DstProp = Dst.GetClass()->FindPropertyByName(Template->GetFName());
		const FProperty* SrcProp = Src.GetClass()->FindPropertyByName(Template->GetFName());
		if (!DstProp || !SrcProp || !DstProp->SameType(SrcProp))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("CameraSettingsSaveGame: tunable '%s' has no matching property on %s / %s - skipped"),
				*Template->GetName(), *Dst.GetClass()->GetName(), *Src.GetClass()->GetName());
			continue;
		}

		DstProp->CopyCompleteValue(
			DstProp->ContainerPtrToValuePtr<void>(&Dst),
			SrcProp->ContainerPtrToValuePtr<const void>(&Src));
	}
}
