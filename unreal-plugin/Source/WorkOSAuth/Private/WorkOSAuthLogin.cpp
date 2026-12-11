// Copyright 2026 Arvikasoft.

#include "WorkOSAuthLogin.h"
#include "WorkOSAuthConfig.h"
#include "WorkOSAuthTokenExchange.h"
#include "WorkOSAuthSubsystem.h"
#include "HAL/PlatformProcess.h"
#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsPlatformMisc.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogWorkOSAuthLogin, Log, All);

UWorkOSAuthLogin* UWorkOSAuthLogin::Login(
	const FWorkOSAuthConfig& Config,
	bool bAutoOpenBrowser,
	float TimeoutSeconds)
{
	UWorkOSAuthLogin* Action = NewObject<UWorkOSAuthLogin>();
	Action->Config = Config;
	Action->bAutoOpenBrowser = bAutoOpenBrowser;
	Action->TimeoutSeconds = TimeoutSeconds;
	return Action;
}

void UWorkOSAuthLogin::Activate()
{
	UE_LOG(LogWorkOSAuthLogin, Log, TEXT("Starting WorkOSAuth login flow"));

	UpdateProgress(EWorkOSAuthLoginProgress::GeneratingPKCE, TEXT("Generating PKCE parameters..."));

	StartLoginFlow();
}

void UWorkOSAuthLogin::StartLoginFlow()
{
	// Generate PKCE parameters
	PKCEParams = UWorkOSAuthPKCE::GeneratePKCEParams();

	FString ValidationError;
	if (!UWorkOSAuthPKCE::ValidatePKCEParams(PKCEParams, ValidationError))
	{
		FailLogin(FString::Printf(TEXT("PKCE validation failed: %s"), *ValidationError));
		return;
	}

	// Create redirect handler and start listening BEFORE building auth URL
	// so we can use the actual bound port in the redirect URI
	RedirectHandler = NewObject<UWorkOSAuthRedirectHandler>(this);

	int32 Port;
	FString Error;
	if (RedirectHandler->StartListening(Port, Error))
	{
		// Update redirect URI with the actual bound port. 127.0.0.1, not localhost:
		// WorkOS production accepts plain http only on 127.0.0.1, and the handler binds it.
		Config.RedirectUri = FString::Printf(TEXT("http://127.0.0.1:%d/auth/callback"), Port);
	}
	else
	{
		UE_LOG(LogWorkOSAuthLogin, Warning,
			TEXT("Failed to start redirect handler: %s. Manual callback required."),
			*Error
		);
	}

	// Build authorization URL (uses updated Config.RedirectUri)
	FString AuthURL = UWorkOSAuthURLBuilder::BuildAuthorizationURL(Config, PKCEParams);

	UE_LOG(LogWorkOSAuthLogin, Log,
		TEXT("Authorization URL: %s"),
		*AuthURL
	);

	// Set callback
	FOnOAuthCallbackReceived Callback;
	Callback.BindUObject(this, &UWorkOSAuthLogin::OnOAuthCallback);
	RedirectHandler->SetCallback(Callback);

	// Always log the auth URL so it can be copied if browser fails to open
	UE_LOG(LogWorkOSAuthLogin, Log, TEXT(""));
	UE_LOG(LogWorkOSAuthLogin, Log, TEXT("=== TurboTwin Authentication ==="));
	UE_LOG(LogWorkOSAuthLogin, Log, TEXT("If the browser doesn't open, copy this URL:"));
	UE_LOG(LogWorkOSAuthLogin, Log, TEXT("%s"), *AuthURL);
	UE_LOG(LogWorkOSAuthLogin, Log, TEXT("================================"));

	// Open browser
	if (bAutoOpenBrowser)
	{
		UpdateProgress(EWorkOSAuthLoginProgress::OpeningBrowser, TEXT("Opening browser..."));
		OpenBrowser(AuthURL);
	}
	else
	{
		UpdateProgress(EWorkOSAuthLoginProgress::WaitingForCallback,
			FString::Printf(TEXT("Please navigate to: %s"), *AuthURL)
		);
	}

	// Start waiting for callback
	bIsWaitingForCallback = true;
	TimeoutStartTime = FPlatformTime::Seconds();

	UpdateProgress(EWorkOSAuthLoginProgress::WaitingForCallback, TEXT("Waiting for authentication..."));

	// Set up polling ticker to tick the redirect handler (works in editor and runtime)
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UWorkOSAuthLogin::TickHandler), 0.1f);
}

bool UWorkOSAuthLogin::TickHandler(float DeltaTime)
{
	if (!bIsWaitingForCallback)
	{
		// Stop ticking if we're not waiting anymore
		return false;
	}

	// Check for timeout
	double ElapsedTime = FPlatformTime::Seconds() - TimeoutStartTime;
	if (ElapsedTime >= TimeoutSeconds)
	{
		OnTimeout();
		return false; // Stop ticking
	}

	// Tick the redirect handler to check for incoming connections
	if (RedirectHandler)
	{
		RedirectHandler->Tick(DeltaTime);
	}

	return true; // Continue ticking
}

void UWorkOSAuthLogin::OpenBrowser(const FString& AuthURL)
{
	// ShellExecute blocks for about half a second, so launch on a dedicated thread.
	// The result is unused: the login proceeds by polling the redirect socket.
	Async(EAsyncExecution::Thread, [URL = AuthURL]()
	{
#if PLATFORM_WINDOWS
		// TODO: Revisit when we beyond UE 5.6
		// LaunchURL resolves the browser itself from the legacy UserChoice registry key,
		// which Windows 11 24H2+ freezes (UCPD driver): the live default lives in
		// UserChoiceLatest, so LaunchURL opens the user's PREVIOUS default browser.
		// ShellExecute (via LaunchFileInDefaultExternalApplication) honors the live key.
		// Shell extensions behind ShellExecute may need COM on the calling thread.
		const bool bCOMInitialized = FWindowsPlatformMisc::CoInitialize(ECOMModel::Singlethreaded);
		FPlatformProcess::LaunchFileInDefaultExternalApplication(*URL);
		if (bCOMInitialized)
		{
			FWindowsPlatformMisc::CoUninitialize();
		}
#else
		FPlatformProcess::LaunchURL(*URL, nullptr, nullptr);
#endif
	});

	UE_LOG(LogWorkOSAuthLogin, Log, TEXT("Launching browser for authentication"));
}

void UWorkOSAuthLogin::OnOAuthCallback(
	bool bSuccess,
	const FString& AuthCode,
	const FString& State,
	const FString& Error,
	const FString& ErrorDesc)
{
	if (!bIsWaitingForCallback)
	{
		UE_LOG(LogWorkOSAuthLogin, Warning, TEXT("Received callback but not waiting"));
		return;
	}

	bCallbackReceived = true;
	bIsWaitingForCallback = false;

	// Remove ticker (will stop on next tick due to bIsWaitingForCallback = false)
	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}

	if (!bSuccess)
	{
		FailLogin(FString::Printf(TEXT("OAuth error: %s - %s"), *Error, *ErrorDesc));
		return;
	}

	// Validate state (CSRF protection)
	if (State != PKCEParams.State)
	{
		FailLogin(FString::Printf(
			TEXT("State mismatch! Expected: %s, Got: %s. Possible CSRF attack."),
			*PKCEParams.State,
			*State
		));
		return;
	}

	UE_LOG(LogWorkOSAuthLogin, Log, TEXT("State validated successfully"));

	ReceivedAuthCode = AuthCode;
	ReceivedState = State;

	// Exchange token
	ExchangeToken();
}

void UWorkOSAuthLogin::ExchangeToken()
{
	UpdateProgress(EWorkOSAuthLoginProgress::ExchangingToken, TEXT("Exchanging authorization code..."));

	UWorkOSAuthTokenExchange* Exchange = UWorkOSAuthTokenExchange::ExchangeAuthorizationCode(
		Config,
		ReceivedAuthCode,
		PKCEParams
	);

	Exchange->OnSuccess.AddDynamic(this, &UWorkOSAuthLogin::OnTokenExchangeComplete);
	Exchange->OnFailure.AddDynamic(this, &UWorkOSAuthLogin::OnTokenExchangeComplete);
	Exchange->Activate();
}

void UWorkOSAuthLogin::OnTokenExchangeComplete(
	bool bSuccess,
	const FWorkOSAuthTokenData& TokenData,
	const FString& ErrorMessage)
{
	if (!bSuccess)
	{
		FailLogin(FString::Printf(TEXT("Token exchange failed: %s"), *ErrorMessage));
		return;
	}

	UpdateProgress(EWorkOSAuthLoginProgress::DecodingToken, TEXT("Token received and decoded"));

	// Store token in subsystem
	if (GEngine)
	{
		UWorkOSAuthSubsystem* AuthSubsystem = GEngine->GetEngineSubsystem<UWorkOSAuthSubsystem>();
		if (AuthSubsystem)
		{
			AuthSubsystem->SetToken(TokenData);
		}
	}

	UpdateProgress(EWorkOSAuthLoginProgress::Complete, TEXT("Login successful!"));

	UE_LOG(LogWorkOSAuthLogin, Log,
		TEXT("Login complete for user: %s (%s)"),
		*TokenData.Name,
		*TokenData.Email
	);

	Cleanup();

	// Prevent garbage collection until after broadcast completes
	AddToRoot();

	// Broadcast on game thread to ensure dynamic delegates work correctly
	// Must use FFunctionGraphTask instead of AsyncTask to work reliably from background threads
	FFunctionGraphTask::CreateAndDispatchWhenReady([this, TokenData]()
	{
		if (IsValidLowLevel())
		{
			OnSuccess.Broadcast(true, TokenData, FString());
		}
		else
		{
			UE_LOG(LogWorkOSAuthLogin, Error, TEXT("Object no longer valid, cannot broadcast!"));
		}

		// Allow garbage collection now that broadcast is complete
		RemoveFromRoot();
	}, TStatId(), nullptr, ENamedThreads::GameThread);
}

void UWorkOSAuthLogin::ProvideCallbackURL(const FString& CallbackURL)
{
	UE_LOG(LogWorkOSAuthLogin, Log,
		TEXT("Callback URL provided manually: %s"),
		*CallbackURL
	);

	if (RedirectHandler)
	{
		RedirectHandler->SimulateCallback(CallbackURL);
	}
}

void UWorkOSAuthLogin::CancelLogin()
{
	UE_LOG(LogWorkOSAuthLogin, Log, TEXT("Login cancelled by user"));

	FailLogin(TEXT("Login cancelled by user"));
}

void UWorkOSAuthLogin::OnTimeout()
{
	UE_LOG(LogWorkOSAuthLogin, Error, TEXT("Login timeout"));

	FailLogin(FString::Printf(
		TEXT("Login timeout after %.0f seconds. Please try again."),
		TimeoutSeconds
	));
}

void UWorkOSAuthLogin::UpdateProgress(EWorkOSAuthLoginProgress Progress, const FString& Message)
{
	UE_LOG(LogWorkOSAuthLogin, Log, TEXT("Progress: %s"), *Message);

	// Broadcast on game thread to ensure dynamic delegates work correctly
	// Must use FFunctionGraphTask instead of AsyncTask to work reliably from background threads
	FFunctionGraphTask::CreateAndDispatchWhenReady([this, Progress, Message]()
	{
		OnProgress.Broadcast(Progress, Message);
	}, TStatId(), nullptr, ENamedThreads::GameThread);
}

void UWorkOSAuthLogin::Cleanup()
{
	if (RedirectHandler)
	{
		RedirectHandler->StopListening();
		RedirectHandler = nullptr;
	}

	// Remove ticker
	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}

	bIsWaitingForCallback = false;
	bCallbackReceived = false;
}

void UWorkOSAuthLogin::FailLogin(const FString& ErrorMessage)
{
	UE_LOG(LogWorkOSAuthLogin, Error, TEXT("Login failed: %s"), *ErrorMessage);

	UpdateProgress(EWorkOSAuthLoginProgress::Failed, ErrorMessage);

	Cleanup();

	// Prevent garbage collection until after broadcast completes
	AddToRoot();

	// Broadcast on game thread to ensure dynamic delegates work correctly
	// Must use FFunctionGraphTask instead of AsyncTask to work reliably from background threads
	FFunctionGraphTask::CreateAndDispatchWhenReady([this, ErrorMessage]()
	{
		FWorkOSAuthTokenData EmptyData;
		OnFailure.Broadcast(false, EmptyData, ErrorMessage);
		// Allow garbage collection now that broadcast is complete
		RemoveFromRoot();
	}, TStatId(), nullptr, ENamedThreads::GameThread);
}
