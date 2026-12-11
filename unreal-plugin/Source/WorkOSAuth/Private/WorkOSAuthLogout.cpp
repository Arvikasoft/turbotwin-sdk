// Copyright 2026 Arvikasoft.

#include "WorkOSAuthLogout.h"
#include "WorkOSAuthSubsystem.h"
#include "WorkOSAuthToken.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HAL/PlatformProcess.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorkOSAuthLogout, Log, All);

UWorkOSAuthLogout* UWorkOSAuthLogout::Logout()
{
	return NewObject<UWorkOSAuthLogout>();
}

void UWorkOSAuthLogout::Activate()
{
	UE_LOG(LogWorkOSAuthLogout, Log, TEXT("Logging out"));

	if (GEngine)
	{
		UWorkOSAuthSubsystem* AuthSubsystem = GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>();
		if (AuthSubsystem)
		{
			// Clearing the local token alone leaves the AuthKit browser session signed in,
			// so the next sign-in comes straight back as the same account. End that session
			// too (the browser shows WorkOS's signed-out page), so another account can sign in.
			const UWorkOSAuthToken* Token = AuthSubsystem->GetToken();
			const FString SessionId = Token ? Token->GetTokenData().SessionId : FString();
			if (!SessionId.IsEmpty())
			{
				const FString LogoutUrl = FString::Printf(TEXT("https://api.workos.com/user_management/sessions/logout?session_id=%s"),
					*FGenericPlatformHttp::UrlEncode(SessionId));
				FPlatformProcess::LaunchURL(*LogoutUrl, nullptr, nullptr);
				UE_LOG(LogWorkOSAuthLogout, Log, TEXT("Ending the AuthKit browser session"));
			}

			AuthSubsystem->ClearToken();
			UE_LOG(LogWorkOSAuthLogout, Log, TEXT("Token cleared"));
			OnComplete.Broadcast(true);
			return;
		}
	}

	UE_LOG(LogWorkOSAuthLogout, Warning, TEXT("Auth subsystem not found"));
	OnComplete.Broadcast(false);
}
