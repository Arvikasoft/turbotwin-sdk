// Copyright 2026 Arvikasoft.

#include "WorkOSAuthTokenRefresh.h"
#include "WorkOSAuthJWTDecoder.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonWriter.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorkOSAuthTokenRefresh, Log, All);

UWorkOSAuthTokenRefresh* UWorkOSAuthTokenRefresh::RefreshAccessToken(
	const FWorkOSAuthConfig& Config,
	const FString& RefreshToken)
{
	UWorkOSAuthTokenRefresh* Action = NewObject<UWorkOSAuthTokenRefresh>();
	Action->Config = Config;
	Action->RefreshToken = RefreshToken;
	return Action;
}

void UWorkOSAuthTokenRefresh::Activate()
{
	UE_LOG(LogWorkOSAuthTokenRefresh, Log,
		TEXT("Starting token refresh (refresh_token length: %d)"),
		RefreshToken.Len()
	);

	if (RefreshToken.IsEmpty())
	{
		FWorkOSAuthTokenData EmptyData;
		OnFailure.Broadcast(false, EmptyData, TEXT("No refresh token available"));
		return;
	}

	// Create HTTP request
	TSharedRef<IHttpRequest> HttpRequest = FHttpModule::Get().CreateRequest();

	HttpRequest->SetURL(Config.TokenEndpoint);
	HttpRequest->SetVerb(TEXT("POST"));
	HttpRequest->SetHeader(TEXT("Content-Type"), TEXT("application/json"));

	// Build JSON request body
	FString RequestBody = BuildRefreshRequestBody();
	HttpRequest->SetContentAsString(RequestBody);

	// Set callback
	HttpRequest->OnProcessRequestComplete().BindUObject(this, &UWorkOSAuthTokenRefresh::OnHttpRequestComplete);

	// Send request
	if (!HttpRequest->ProcessRequest())
	{
		UE_LOG(LogWorkOSAuthTokenRefresh, Error, TEXT("Failed to process HTTP request"));

		FWorkOSAuthTokenData EmptyData;
		OnFailure.Broadcast(false, EmptyData, TEXT("Failed to send HTTP request"));
	}
}

void UWorkOSAuthTokenRefresh::OnHttpRequestComplete(
	FHttpRequestPtr HttpRequest,
	FHttpResponsePtr HttpResponse,
	bool bSucceeded)
{
	FWorkOSAuthTokenData TokenData;
	FString ErrorMessage;

	if (!bSucceeded || !HttpResponse.IsValid())
	{
		ErrorMessage = TEXT("HTTP request failed");
		UE_LOG(LogWorkOSAuthTokenRefresh, Error, TEXT("%s"), *ErrorMessage);
		OnFailure.Broadcast(false, TokenData, ErrorMessage);
		return;
	}

	int32 ResponseCode = HttpResponse->GetResponseCode();
	FString ResponseBody = HttpResponse->GetContentAsString();

	UE_LOG(LogWorkOSAuthTokenRefresh, Log,
		TEXT("Token refresh response: %d"), ResponseCode
	);

	if (ResponseCode != 200)
	{
		ErrorMessage = FString::Printf(
			TEXT("Token refresh failed with status %d: %s"),
			ResponseCode,
			*ResponseBody
		);
		UE_LOG(LogWorkOSAuthTokenRefresh, Error, TEXT("%s"), *ErrorMessage);
		OnFailure.Broadcast(false, TokenData, ErrorMessage);
		return;
	}

	// Parse JSON response
	TSharedPtr<FJsonObject> JsonObject;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(ResponseBody);

	if (!FJsonSerializer::Deserialize(Reader, JsonObject) || !JsonObject.IsValid())
	{
		ErrorMessage = TEXT("Failed to parse JSON response");
		UE_LOG(LogWorkOSAuthTokenRefresh, Error, TEXT("%s"), *ErrorMessage);
		OnFailure.Broadcast(false, TokenData, ErrorMessage);
		return;
	}

	// Extract new access_token
	FString AccessToken;
	if (!JsonObject->TryGetStringField(TEXT("access_token"), AccessToken))
	{
		ErrorMessage = TEXT("No access_token in refresh response");
		UE_LOG(LogWorkOSAuthTokenRefresh, Error, TEXT("%s"), *ErrorMessage);
		OnFailure.Broadcast(false, TokenData, ErrorMessage);
		return;
	}

	// Decode access token JWT for sub/exp/iat claims.
	// NOTE: ParseClaims calls TokenData.Reset() internally, so anything set on
	// TokenData before this call will be wiped. Extract the rotated refresh_token AFTER.
	if (!UWorkOSAuthJWTDecoder::DecodeIdToken(AccessToken, TokenData, ErrorMessage))
	{
		UE_LOG(LogWorkOSAuthTokenRefresh, Error,
			TEXT("Failed to decode refreshed access token: %s"),
			*ErrorMessage
		);
		OnFailure.Broadcast(false, TokenData, ErrorMessage);
		return;
	}

	// Extract new (rotated) refresh_token — must come after DecodeIdToken.
	// WorkOS rotates refresh tokens on each successful refresh; storing the new
	// one is essential or subsequent refreshes will fail.
	FString NewRefreshToken;
	if (JsonObject->TryGetStringField(TEXT("refresh_token"), NewRefreshToken))
	{
		TokenData.RefreshToken = NewRefreshToken;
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

	UE_LOG(LogWorkOSAuthTokenRefresh, Log,
		TEXT("Successfully refreshed token for user: %s (%s), expires in %d seconds"),
		*TokenData.UserId,
		*TokenData.Email,
		TokenData.GetSecondsUntilExpiration()
	);

	OnSuccess.Broadcast(true, TokenData, FString());
}

FString UWorkOSAuthTokenRefresh::BuildRefreshRequestBody()
{
	// Build JSON body for WorkOS refresh token exchange
	TSharedPtr<FJsonObject> JsonBody = MakeShared<FJsonObject>();
	JsonBody->SetStringField(TEXT("grant_type"), TEXT("refresh_token"));
	JsonBody->SetStringField(TEXT("refresh_token"), RefreshToken);
	JsonBody->SetStringField(TEXT("client_id"), Config.ClientId);
	// Without this WorkOS refreshes into the user's default org, and org-level
	// modules ({org}-mp) hard-reject the token on the org_id claim.
	if (!Config.OrganizationId.IsEmpty())
	{
		JsonBody->SetStringField(TEXT("organization_id"), Config.OrganizationId);
	}

	FString OutputString;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutputString);
	FJsonSerializer::Serialize(JsonBody.ToSharedRef(), Writer);

	return OutputString;
}
