// Copyright 2026 Arvikasoft.

#include "WorkOSAuthJWTDecoder.h"
#include "Misc/Base64.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorkOSAuthJWT, Log, All);

bool UWorkOSAuthJWTDecoder::DecodeIdToken(
	const FString& IdToken,
	FWorkOSAuthTokenData& OutTokenData,
	FString& OutErrorMessage)
{
	if (!ValidateJWTFormat(IdToken, OutErrorMessage))
	{
		return false;
	}

	TSharedPtr<FJsonObject> Claims;
	if (!ExtractClaims(IdToken, Claims, OutErrorMessage))
	{
		return false;
	}

	if (!ParseClaims(Claims, IdToken, OutTokenData))
	{
		OutErrorMessage = TEXT("Failed to parse JWT claims into token data structure");
		return false;
	}

	return true;
}

bool UWorkOSAuthJWTDecoder::ExtractClaims(
	const FString& IdToken,
	TSharedPtr<FJsonObject>& OutClaims,
	FString& OutErrorMessage)
{
	TArray<FString> Parts;
	IdToken.ParseIntoArray(Parts, TEXT("."), true);

	if (Parts.Num() != 3)
	{
		OutErrorMessage = FString::Printf(TEXT("Invalid JWT format: expected 3 parts, got %d"), Parts.Num());
		return false;
	}

	const FString& PayloadBase64Url = Parts[1];

	TArray<uint8> DecodedPayload;
	if (!Base64UrlDecode(PayloadBase64Url, DecodedPayload))
	{
		OutErrorMessage = TEXT("Failed to decode base64url payload");
		return false;
	}

	// Ensure null-termination for UTF8_TO_TCHAR conversion
	DecodedPayload.Add(0);
	FString PayloadJson = FString(UTF8_TO_TCHAR(DecodedPayload.GetData()));

	TSharedRef<TJsonReader<>> JsonReader = TJsonReaderFactory<>::Create(PayloadJson);
	if (!FJsonSerializer::Deserialize(JsonReader, OutClaims) || !OutClaims.IsValid())
	{
		OutErrorMessage = TEXT("Failed to parse JWT payload JSON");
		UE_LOG(LogWorkOSAuthJWT, Error, TEXT("Failed to parse JWT payload: %s"), *PayloadJson);
		return false;
	}

	return true;
}

bool UWorkOSAuthJWTDecoder::Base64UrlDecode(const FString& Base64UrlString, TArray<uint8>& OutDecoded)
{
	FString Base64String = Base64UrlToBase64(Base64UrlString);
	return FBase64::Decode(Base64String, OutDecoded);
}

bool UWorkOSAuthJWTDecoder::ValidateJWTFormat(const FString& JwtToken, FString& OutErrorMessage)
{
	if (JwtToken.IsEmpty())
	{
		OutErrorMessage = TEXT("JWT token is empty");
		return false;
	}

	TArray<FString> Parts;
	JwtToken.ParseIntoArray(Parts, TEXT("."), true);

	if (Parts.Num() != 3)
	{
		OutErrorMessage = FString::Printf(
			TEXT("Invalid JWT format: expected 3 parts (Header.Payload.Signature), got %d"),
			Parts.Num()
		);
		return false;
	}

	for (int32 i = 0; i < Parts.Num(); i++)
	{
		if (Parts[i].IsEmpty())
		{
			OutErrorMessage = FString::Printf(TEXT("JWT part %d is empty"), i);
			return false;
		}
	}

	return true;
}

bool UWorkOSAuthJWTDecoder::ParseClaims(
	const TSharedPtr<FJsonObject>& Claims,
	const FString& IdToken,
	FWorkOSAuthTokenData& OutTokenData)
{
	if (!Claims.IsValid())
	{
		UE_LOG(LogWorkOSAuthJWT, Error, TEXT("Claims object is null"));
		return false;
	}

	OutTokenData.Reset();
	OutTokenData.IdToken = IdToken;

	if (!Claims->TryGetStringField(TEXT("sub"), OutTokenData.UserId))
	{
		UE_LOG(LogWorkOSAuthJWT, Error, TEXT("Missing required 'sub' claim"));
		return false;
	}

	int64 IssuedAt = 0;
	if (!Claims->TryGetNumberField(TEXT("iat"), IssuedAt))
	{
		UE_LOG(LogWorkOSAuthJWT, Error, TEXT("Missing required 'iat' claim"));
		return false;
	}
	OutTokenData.IssuedAt = IssuedAt;

	int64 ExpiresAt = 0;
	if (!Claims->TryGetNumberField(TEXT("exp"), ExpiresAt))
	{
		UE_LOG(LogWorkOSAuthJWT, Error, TEXT("Missing required 'exp' claim"));
		return false;
	}
	OutTokenData.ExpiresAt = ExpiresAt;

	Claims->TryGetStringField(TEXT("email"), OutTokenData.Email);
	Claims->TryGetBoolField(TEXT("email_verified"), OutTokenData.bEmailVerified);
	Claims->TryGetStringField(TEXT("name"), OutTokenData.Name);
	Claims->TryGetStringField(TEXT("given_name"), OutTokenData.GivenName);
	Claims->TryGetStringField(TEXT("family_name"), OutTokenData.FamilyName);
	Claims->TryGetStringField(TEXT("login_method"), OutTokenData.LoginMethod);
	Claims->TryGetStringField(TEXT("project_id"), OutTokenData.ProjectId);
	Claims->TryGetStringField(TEXT("org_id"), OutTokenData.OrganizationId);
	Claims->TryGetStringField(TEXT("sid"), OutTokenData.SessionId);

	UE_LOG(LogWorkOSAuthJWT, Log,
		TEXT("Successfully parsed JWT claims: User=%s, Email=%s, OrgId=%s, Expires=%s"),
		*OutTokenData.UserId,
		*OutTokenData.Email,
		*OutTokenData.OrganizationId,
		*OutTokenData.GetExpirationDateTime().ToString()
	);

	return true;
}

FString UWorkOSAuthJWTDecoder::Base64UrlToBase64(const FString& Base64Url)
{
	FString Base64 = Base64Url;
	Base64.ReplaceInline(TEXT("-"), TEXT("+"));
	Base64.ReplaceInline(TEXT("_"), TEXT("/"));

	int32 PaddingNeeded = (4 - (Base64.Len() % 4)) % 4;
	for (int32 i = 0; i < PaddingNeeded; i++)
	{
		Base64.AppendChar(TEXT('='));
	}

	return Base64;
}
