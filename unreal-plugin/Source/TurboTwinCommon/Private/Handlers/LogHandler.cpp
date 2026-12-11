// Copyright 2026 Arvikasoft.

#include "Handlers/LogHandler.h"
#include "Interfaces/LogInterface.h"

void Handlers::LogHandler::AddMessageToLog(const FString& MessageText, const TEnumAsByte<ELogMessageType>& MessageType)
{
	for (TObjectIterator<UObject> Object; Object; ++Object)
	{
		if (Object->Implements<ULogInterface>())
		{
			ILogInterface::Execute_LogMessage(*Object, MessageText, MessageType);
		}
	}

	switch (MessageType)
	{
	case Default:
		UE_LOG(LogTemp, Log, TEXT("User Log: %s"), *MessageText);
		break;

	case Success:
		UE_LOG(LogTemp, Log, TEXT("User Log: %s"), *MessageText);
		break;

	case Warning:
		UE_LOG(LogTemp, Warning, TEXT("User Log: %s"), *MessageText);
		break;

	case Error:
		UE_LOG(LogTemp, Warning, TEXT("User Log: %s"), *MessageText);
		break;
	}
}