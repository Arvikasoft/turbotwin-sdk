// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"
#include "UtilStructsEnums.h"

/**
 * 
 */

namespace Handlers {
	namespace LogHandler {
		void TURBOTWINCOMMON_API AddMessageToLog(const FString& MessageText, const TEnumAsByte<ELogMessageType>& MessageType);
	}
}