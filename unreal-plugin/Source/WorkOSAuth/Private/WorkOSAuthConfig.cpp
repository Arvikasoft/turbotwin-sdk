// Copyright 2026 Arvikasoft.

#include "WorkOSAuthConfig.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorkOSAuthURL, Log, All);

FString UWorkOSAuthURLBuilder::BuildAuthorizationURL(
	const FWorkOSAuthConfig& Config,
	const FWorkOSAuthPKCEParams& PKCEParams)
{
	// Build query parameters (WorkOS AuthKit PKCE flow)
	TArray<FString> Params;

	Params.Add(FString::Printf(TEXT("client_id=%s"), *URLEncode(Config.ClientId)));
	Params.Add(FString::Printf(TEXT("redirect_uri=%s"), *URLEncode(Config.RedirectUri)));
	Params.Add(TEXT("response_type=code"));
	Params.Add(TEXT("provider=authkit"));
	Params.Add(FString::Printf(TEXT("scope=%s"), *URLEncode(Config.Scopes)));
	Params.Add(FString::Printf(TEXT("code_challenge=%s"), *URLEncode(PKCEParams.CodeChallenge)));
	Params.Add(FString::Printf(TEXT("code_challenge_method=%s"), *URLEncode(PKCEParams.CodeChallengeMethod)));
	Params.Add(FString::Printf(TEXT("state=%s"), *URLEncode(PKCEParams.State)));

	// No organization_id here: on the authorize URL it forces that org's SSO connection,
	// which only admits the IdP's own accounts (an invited member signing in another way,
	// e.g. a guest from another Microsoft tenant, is refused at the IdP and never comes
	// back). AuthKit's hosted page picks the method by email instead, and the subsystem
	// moves the new token into Config.OrganizationId with a refresh right after the login,
	// as the webclient's switchToOrganization does.

	// Join parameters with &
	FString QueryString = FString::Join(Params, TEXT("&"));

	// Build full URL
	FString AuthURL = FString::Printf(TEXT("%s?%s"), *Config.AuthorizationEndpoint, *QueryString);

	UE_LOG(LogWorkOSAuthURL, Log,
		TEXT("Built authorization URL: %s"),
		*AuthURL
	);

	return AuthURL;
}

bool UWorkOSAuthURLBuilder::ParseCallbackURL(
	const FString& CallbackURL,
	FString& OutAuthorizationCode,
	FString& OutState,
	FString& OutError,
	FString& OutErrorDescription)
{
	// Extract query string from URL
	int32 QueryStartIndex;
	if (!CallbackURL.FindChar(TEXT('?'), QueryStartIndex))
	{
		UE_LOG(LogWorkOSAuthURL, Error, TEXT("No query string in callback URL: %s"), *CallbackURL);
		return false;
	}

	FString QueryString = CallbackURL.Mid(QueryStartIndex + 1);

	// Parse query parameters
	TMap<FString, FString> Params = ParseQueryString(QueryString);

	// Check for error response
	if (Params.Contains(TEXT("error")))
	{
		OutError = Params[TEXT("error")];
		OutErrorDescription = Params.FindRef(TEXT("error_description"));

		UE_LOG(LogWorkOSAuthURL, Error,
			TEXT("OAuth error in callback: %s - %s"),
			*OutError,
			*OutErrorDescription
		);

		return false;
	}

	// Extract authorization code
	if (!Params.Contains(TEXT("code")))
	{
		UE_LOG(LogWorkOSAuthURL, Error, TEXT("No authorization code in callback URL"));
		return false;
	}

	OutAuthorizationCode = Params[TEXT("code")];

	// Extract state
	OutState = Params.FindRef(TEXT("state"));

	UE_LOG(LogWorkOSAuthURL, Log,
		TEXT("Parsed callback: code=%s..., state=%s..."),
		*OutAuthorizationCode.Left(20),
		*OutState.Left(20)
	);

	return true;
}

FString UWorkOSAuthURLBuilder::URLEncode(const FString& Value)
{
	FString EncodedValue;

	for (const TCHAR& Char : Value)
	{
		// Unreserved characters (RFC 3986)
		if ((Char >= TEXT('A') && Char <= TEXT('Z')) ||
			(Char >= TEXT('a') && Char <= TEXT('z')) ||
			(Char >= TEXT('0') && Char <= TEXT('9')) ||
			Char == TEXT('-') || Char == TEXT('_') ||
			Char == TEXT('.') || Char == TEXT('~'))
		{
			EncodedValue.AppendChar(Char);
		}
		else if (Char == TEXT(' '))
		{
			// Space encodes as +
			EncodedValue.AppendChar(TEXT('+'));
		}
		else
		{
			// Percent-encode other characters
			EncodedValue.Append(FString::Printf(TEXT("%%%02X"), static_cast<uint8>(Char)));
		}
	}

	return EncodedValue;
}

FString UWorkOSAuthURLBuilder::URLDecode(const FString& Value)
{
	FString DecodedValue;

	for (int32 i = 0; i < Value.Len(); i++)
	{
		TCHAR Char = Value[i];

		if (Char == TEXT('+'))
		{
			// + decodes to space
			DecodedValue.AppendChar(TEXT(' '));
		}
		else if (Char == TEXT('%') && i + 2 < Value.Len())
		{
			// Percent-encoded character
			FString HexString = Value.Mid(i + 1, 2);
			int32 HexValue = FCString::Strtoi(*HexString, nullptr, 16);
			DecodedValue.AppendChar(static_cast<TCHAR>(HexValue));
			i += 2; // Skip the hex digits
		}
		else
		{
			DecodedValue.AppendChar(Char);
		}
	}

	return DecodedValue;
}

TMap<FString, FString> UWorkOSAuthURLBuilder::ParseQueryString(const FString& QueryString)
{
	TMap<FString, FString> Params;

	// Split by &
	TArray<FString> Pairs;
	QueryString.ParseIntoArray(Pairs, TEXT("&"), true);

	for (const FString& Pair : Pairs)
	{
		// Split by =
		int32 EqualsIndex;
		if (Pair.FindChar(TEXT('='), EqualsIndex))
		{
			FString Key = URLDecode(Pair.Left(EqualsIndex));
			FString Value = URLDecode(Pair.Mid(EqualsIndex + 1));
			Params.Add(Key, Value);
		}
		else
		{
			// Parameter with no value
			Params.Add(URLDecode(Pair), TEXT(""));
		}
	}

	return Params;
}
