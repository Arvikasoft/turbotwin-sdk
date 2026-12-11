// Copyright 2026 Arvikasoft.

#include "WorkOSAuthToken.h"

UWorkOSAuthToken* UWorkOSAuthToken::CreateFromTokenData(
	UObject* WorldContextObject,
	const FWorkOSAuthTokenData& TokenData)
{
	UWorkOSAuthToken* Token = NewObject<UWorkOSAuthToken>(WorldContextObject);
	Token->SetTokenData(TokenData);
	return Token;
}
