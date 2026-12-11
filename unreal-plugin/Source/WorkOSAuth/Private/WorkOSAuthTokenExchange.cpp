// Copyright 2026 Arvikasoft.

#include "WorkOSAuthTokenExchange.h"
#include "WorkOSAuthJWTDecoder.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonWriter.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorkOSAuthTokenExchange, Log, All);

UWorkOSAuthTokenExchange* UWorkOSAuthTokenExchange::ExchangeAuthorizationCode(
	const FWorkOSAuthConfig& Config,
	const FString& AuthorizationCode,
	const FWorkOSAuthPKCEParams& PKCEParams)
{
	UWorkOSAuthTokenExchange* Action = NewObject<UWorkOSAuthTokenExchange>();
	Action->Config = Config;
	Action->AuthorizationCode = AuthorizationCode;
	Action->PKCEParams = PKCEParams;
	return Action;
}

void UWorkOSAuthTokenExchange::Activate()
{
	UE_LOG(LogWorkOSAuthTokenExchange, Log,
		TEXT("Starting token exchange for authorization code: %s..."),
		*AuthorizationCode.Left(20)
	);

	// Create HTTP request
	TSharedRef<IHttpRequest> HttpRequest = FHttpModule::Get().CreateRequest();

	HttpRequest->SetURL(Config.TokenEndpoint);
	HttpRequest->SetVerb(TEXT("POST"));
	HttpRequest->SetHeader(TEXT("Content-Type"), TEXT("application/json"));

	// Build JSON request body (WorkOS AuthKit PKCE flow)
	FString RequestBody = BuildTokenRequestBody();
	HttpRequest->SetContentAsString(RequestBody);

	// Set callback
	HttpRequest->OnProcessRequestComplete().BindUObject(this, &UWorkOSAuthTokenExchange::OnHttpRequestComplete);

	// Send request
	if (!HttpRequest->ProcessRequest())
	{
		UE_LOG(LogWorkOSAuthTokenExchange, Error, TEXT("Failed to process HTTP request"));

		FWorkOSAuthTokenData EmptyData;
		OnFailure.Broadcast(false, EmptyData, TEXT("Failed to send HTTP request"));
	}
}

void UWorkOSAuthTokenExchange::OnHttpRequestComplete(
	FHttpRequestPtr HttpRequest,
	FHttpResponsePtr HttpResponse,
	bool bSucceeded)
{
	FWorkOSAuthTokenData TokenData;
	FString ErrorMessage;

	if (!bSucceeded || !HttpResponse.IsValid())
	{
		ErrorMessage = TEXT("HTTP request failed");
		UE_LOG(LogWorkOSAuthTokenExchange, Error, TEXT("%s"), *ErrorMessage);
		OnFailure.Broadcast(false, TokenData, ErrorMessage);
		return;
	}

	int32 ResponseCode = HttpResponse->GetResponseCode();
	FString ResponseBody = HttpResponse->GetContentAsString();

	UE_LOG(LogWorkOSAuthTokenExchange, Log,
		TEXT("Token exchange response: %d"), ResponseCode
	);

	if (ResponseCode != 200)
	{
		ErrorMessage = FString::Printf(
			TEXT("Token exchange failed with status %d: %s"),
			ResponseCode,
			*ResponseBody
		);
		UE_LOG(LogWorkOSAuthTokenExchange, Error, TEXT("%s"), *ErrorMessage);
		OnFailure.Broadcast(false, TokenData, ErrorMessage);
		return;
	}

	// Parse JSON response
	TSharedPtr<FJsonObject> JsonObject;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(ResponseBody);

	if (!FJsonSerializer::Deserialize(Reader, JsonObject) || !JsonObject.IsValid())
	{
		ErrorMessage = TEXT("Failed to parse JSON response");
		UE_LOG(LogWorkOSAuthTokenExchange, Error, TEXT("%s"), *ErrorMessage);
		OnFailure.Broadcast(false, TokenData, ErrorMessage);
		return;
	}

	// WorkOS returns access_token (JWT) + user object
	FString AccessToken;
	if (!JsonObject->TryGetStringField(TEXT("access_token"), AccessToken))
	{
		ErrorMessage = TEXT("No access_token in response");
		UE_LOG(LogWorkOSAuthTokenExchange, Error, TEXT("%s"), *ErrorMessage);
		OnFailure.Broadcast(false, TokenData, ErrorMessage);
		return;
	}

	// Decode access token JWT for sub/exp/iat claims.
	// NOTE: ParseClaims calls TokenData.Reset() internally, so anything set on
	// TokenData before this call will be wiped. Extract refresh_token AFTER.
	if (!UWorkOSAuthJWTDecoder::DecodeIdToken(AccessToken, TokenData, ErrorMessage))
	{
		UE_LOG(LogWorkOSAuthTokenExchange, Error,
			TEXT("Failed to decode access token: %s"),
			*ErrorMessage
		);
		OnFailure.Broadcast(false, TokenData, ErrorMessage);
		return;
	}

	// Extract refresh_token if present (requires offline_access scope in authorization request).
	// Must come after DecodeIdToken — see note above.
	FString RefreshToken;
	if (JsonObject->TryGetStringField(TEXT("refresh_token"), RefreshToken))
	{
		TokenData.RefreshToken = RefreshToken;
		UE_LOG(LogWorkOSAuthTokenExchange, Log, TEXT("Refresh token received (length: %d)"), RefreshToken.Len());
	}
	else
	{
		UE_LOG(LogWorkOSAuthTokenExchange, Warning, TEXT("No refresh_token in response — token auto-refresh will not be available. Ensure offline_access scope is requested."));
	}

	// Enrich with user info from response body (WorkOS includes user object)
	const TSharedPtr<FJsonObject>* UserObject;
	if (JsonObject->TryGetObjectField(TEXT("user"), UserObject) && UserObject->IsValid())
	{
		FString UserEmail;
		if ((*UserObject)->TryGetStringField(TEXT("email"), UserEmail))
		{
			TokenData.Email = UserEmail;
		}

		FString FirstName;
		if ((*UserObject)->TryGetStringField(TEXT("first_name"), FirstName))
		{
			TokenData.GivenName = FirstName;
		}

		FString LastName;
		if ((*UserObject)->TryGetStringField(TEXT("last_name"), LastName))
		{
			TokenData.FamilyName = LastName;
		}

		// Build full name from first + last
		if (!TokenData.GivenName.IsEmpty() || !TokenData.FamilyName.IsEmpty())
		{
			TokenData.Name = FString::Printf(TEXT("%s %s"),
				*TokenData.GivenName, *TokenData.FamilyName).TrimStartAndEnd();
		}

		FString UserId;
		if ((*UserObject)->TryGetStringField(TEXT("id"), UserId))
		{
			TokenData.UserId = UserId;
		}

		bool bEmailVerified = false;
		if ((*UserObject)->TryGetBoolField(TEXT("email_verified"), bEmailVerified))
		{
			TokenData.bEmailVerified = bEmailVerified;
		}
	}

	UE_LOG(LogWorkOSAuthTokenExchange, Log,
		TEXT("Successfully exchanged token for user: %s (%s)"),
		*TokenData.UserId,
		*TokenData.Email
	);

	OnSuccess.Broadcast(true, TokenData, FString());
}

FString UWorkOSAuthTokenExchange::BuildTokenRequestBody()
{
	// Build JSON body for WorkOS AuthKit PKCE token exchange
	TSharedPtr<FJsonObject> JsonBody = MakeShared<FJsonObject>();
	JsonBody->SetStringField(TEXT("grant_type"), TEXT("authorization_code"));
	JsonBody->SetStringField(TEXT("code"), AuthorizationCode);
	JsonBody->SetStringField(TEXT("client_id"), Config.ClientId);
	JsonBody->SetStringField(TEXT("code_verifier"), PKCEParams.CodeVerifier);

	FString OutputString;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutputString);
	FJsonSerializer::Serialize(JsonBody.ToSharedRef(), Writer);

	return OutputString;
}
