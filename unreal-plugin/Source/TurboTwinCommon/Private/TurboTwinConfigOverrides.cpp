// Copyright 2026 Arvikasoft.

#include "TurboTwinConfigOverrides.h"

#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "PlatformHttp.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	// Whether engine config weakens the websocket's TLS certificate check. Read the way UE 5.8
	// reads it (LwsWebSocketsManager.cpp, SslCertificateManager.cpp), build guards included:
	// no cert check, or an extra or replaced CA file.
	// The engine's knobs as of UE 5.8: an engine upgrade must re-check this list.
	bool TlsCheckWeakened()
	{
		bool bNoCertCheck = false;
		GConfig->GetBool(TEXT("LwsWebSocket"), TEXT("bDisableCertValidation"), bNoCertCheck, GEngineIni);
		FString CaFile;
		GConfig->GetString(TEXT("SSL"), TEXT("DebuggingCertificatePath"), CaFile, GEngineIni);
#if !UE_BUILD_SHIPPING
		FParse::Bool(FCommandLine::Get(), TEXT("lws-insecure="), bNoCertCheck);
		if (CaFile.IsEmpty())
		{
			GConfig->GetString(TEXT("SSL"), TEXT("OverrideCertificateBundlePath"), CaFile, GEngineIni);
		}
#endif
		return bNoCertCheck || !CaFile.IsEmpty();
	}

	static const TCHAR* SettingsSection = TEXT("/Script/TurboTwin.TurboTwinProjectSettings");

	// The host and port of a URL, lower case, without scheme or path: what two server URLs
	// must share to name the same server (https://x and wss://x are one server).
	FString UrlAuthority(const FString& Url)
	{
		FString Rest = Url.TrimStartAndEnd().ToLower();
		const int32 SchemeEnd = Rest.Find(TEXT("://"));
		if (SchemeEnd != INDEX_NONE)
		{
			Rest.RightChopInline(SchemeEnd + 3);
		}
		int32 Slash = INDEX_NONE;
		if (Rest.FindChar(TEXT('/'), Slash))
		{
			Rest.LeftInline(Slash);
		}
		return Rest;
	}

	FString Resolve(const TCHAR* CmdlineKey, const TCHAR* IniKey, const FString& Fallback)
	{
		FString Value;
		if (FParse::Value(FCommandLine::Get(), CmdlineKey, Value) && !Value.IsEmpty())
		{
			return Value;
		}
		if (GConfig)
		{
			GConfig->GetString(SettingsSection, IniKey, Value, GGameIni);
		}
		return Value.IsEmpty() ? Fallback : Value;
	}

	uint64 ResolveUint64(const TCHAR* CmdlineKey, const TCHAR* IniKey, uint64 Fallback)
	{
		FString Value;
		if (FParse::Value(FCommandLine::Get(), CmdlineKey, Value) && !Value.IsEmpty())
		{
			// FCString::Strtoui64 returns 0 on a non-numeric value, which we
			// treat the same as "absent" (no deep-link session).
			const uint64 Parsed = FCString::Strtoui64(*Value, nullptr, 10);
			return Parsed > 0 ? Parsed : Fallback;
		}
		if (GConfig)
		{
			// Ini stores the id as int64 (GetUInt64 does not exist); a positive
			// value round-trips cleanly into uint64.
			int64 IniValue = 0;
			if (GConfig->GetInt64(SettingsSection, IniKey, IniValue, GGameIni) && IniValue > 0)
			{
				return static_cast<uint64>(IniValue);
			}
		}
		return Fallback;
	}
}

namespace TurboTwinConfig
{
	FString GetOrganizationName()
	{
		return Resolve(TEXT("-TurboTwinOrg="), TEXT("DefaultOrganizationName"), FString());
	}

	FString GetMissingConnectionSettingsMessage()
	{
		TArray<FString> Missing;
		if (GetServerURL().IsEmpty())
		{
			Missing.Add(TEXT("the Server URL"));
		}
		if (GetOrganizationName().IsEmpty())
		{
			Missing.Add(TEXT("the Organization Name"));
		}
		// The sign-in client id comes from the instance unless a launch argument or the ini names it.
		if (GetWorkOSClientId().IsEmpty() && GetInstanceURL().IsEmpty())
		{
			Missing.Add(TEXT("the Instance URL (your instance URL: the address of your TurboTwin web console)"));
		}
		if (Missing.IsEmpty())
		{
			return FString();
		}
		return FString::Printf(TEXT("Cannot sign in: %s %s not set. ")
			TEXT("Download the connection profile in your TurboTwin web console (Project Config > Unreal Client), ")
			TEXT("put it in Config/TurboTwinProfiles and press Apply in the TurboTwin Editor tab, ")
			TEXT("or set the values in Project Settings > Plugins > TurboTwin Project."),
			*FString::Join(Missing, TEXT(", ")), Missing.Num() == 1 ? TEXT("is") : TEXT("are"));
	}

	FString GetProjectName()
	{
#if WITH_EDITOR
		return Resolve(TEXT("-TurboTwinProject="), TEXT("DefaultProjectName"), FString());
#else
		// The DefaultProjectName ini is an editor convenience (build profiles bake it so
		// PIE connects without args). A packaged build takes its project from the
		// launcher's -TurboTwinProject= arg only; empty routes the login UI to the
		// project selector instead of silently auto-connecting to the baked project.
		FString Value;
		FParse::Value(FCommandLine::Get(), TEXT("-TurboTwinProject="), Value);
		return Value;
#endif
	}

	FString GetWorkOSOrganizationId()
	{
		return Resolve(TEXT("-TurboTwinWorkOSOrgId="), TEXT("WorkOSOrganizationId"), FString());
	}

	FString GetWorkOSClientId()
	{
		return Resolve(TEXT("-TurboTwinWorkOSClientId="), TEXT("WorkOSClientId"), FString());
	}

	FString GetInstanceURL()
	{
		return Resolve(TEXT("-TurboTwinInstanceURL="), TEXT("InstanceURL"), FString());
	}

	bool GetInstanceConfigUrl(const FString& InstanceUrl, FString& OutConfigUrl, FString& OutError)
	{
		static const TCHAR* Rule = TEXT("it must be an https address under turbotwin.cloud, the address of your TurboTwin web console");
		FString Rest = InstanceUrl.TrimStartAndEnd();
		if (Rest.IsEmpty())
		{
			OutError = TEXT("The Instance URL is not set. Set it to your instance URL: the address of your TurboTwin web console.");
			return false;
		}

		// What a user pastes: with or without https://, with a trailing slash or a page path.
		const int32 SchemeEnd = Rest.Find(TEXT("://"));
		if (SchemeEnd != INDEX_NONE)
		{
			if (!Rest.Left(SchemeEnd).Equals(TEXT("https"), ESearchCase::IgnoreCase))
			{
				OutError = FString::Printf(TEXT("The Instance URL '%s' is refused: %s."), *InstanceUrl, Rule);
				return false;
			}
			Rest.RightChopInline(SchemeEnd + 3);
		}
		int32 Slash = INDEX_NONE;
		if (Rest.FindChar(TEXT('/'), Slash))
		{
			Rest.LeftInline(Slash);
		}

		// The one host rule the plugin applies before it sends a token.
		const FString Origin = TEXT("https://") + Rest.ToLower();
		if (!IsTrustedServerUrl(Origin))
		{
			OutError = FString::Printf(TEXT("The Instance URL '%s' is refused: %s."), *InstanceUrl, Rule);
			return false;
		}
		OutConfigUrl = Origin + TEXT("/config.json");
		return true;
	}

	bool ParseInstanceConfig(const FString& Body, const FString& ConfiguredServerUrl, FString& OutDesktopClientId, FString& OutError)
	{
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			OutError = TEXT("its config.json is not valid JSON. Check that the Instance URL is the address of your TurboTwin web console.");
			return false;
		}

		FString ServerUrl;
		if (!Root->TryGetStringField(TEXT("serverUrl"), ServerUrl) || ServerUrl.IsEmpty())
		{
			OutError = TEXT("its config.json names no serverUrl.");
			return false;
		}
		FString ClientId;
		const TSharedPtr<FJsonObject>* WorkOS = nullptr;
		if (!Root->TryGetObjectField(TEXT("workos"), WorkOS) || !WorkOS || !(*WorkOS).IsValid()
			|| !(*WorkOS)->TryGetStringField(TEXT("desktopClientId"), ClientId) || ClientId.IsEmpty())
		{
			OutError = TEXT("its config.json names no desktop sign-in client (workos.desktopClientId). Ask the instance's admin to configure one.");
			return false;
		}

		// The instance vouches for its server: that server must pass the token host rule, and it
		// must be the server this app connects to, or the sign-in would be for another instance.
		if (!IsTrustedServerUrl(ServerUrl))
		{
			OutError = FString::Printf(TEXT("its config.json names the server '%s', which is not an https address under turbotwin.cloud. The sign-in is refused."), *ServerUrl);
			return false;
		}
		if (ConfiguredServerUrl.TrimStartAndEnd().IsEmpty())
		{
			OutError = FString::Printf(TEXT("the Server URL setting is empty. This instance's server is '%s': set the Server URL to it, or apply the connection profile from your web console."), *ServerUrl);
			return false;
		}
		if (UrlAuthority(ServerUrl) != UrlAuthority(ConfiguredServerUrl))
		{
			OutError = FString::Printf(TEXT("this instance's server is '%s', but the Server URL setting is '%s'. Correct the Server URL, or set the Instance URL to the web console of '%s'."),
				*ServerUrl, *ConfiguredServerUrl, *ConfiguredServerUrl);
			return false;
		}

		OutDesktopClientId = ClientId;
		return true;
	}

	FString GetServerURL()
	{
		return Resolve(TEXT("-TurboTwinServerURL="), TEXT("DefaultServerURL"), FString());
	}

	// The same rule as the TurboTwin launcher's server URL check. The host may
	// hold only [a-z0-9.-] and the port only digits, so userinfo ('@'), backslashes and
	// %-encoding cannot make this check read a different host than the socket connects to.
	// Servers outside turbotwin.cloud (vanity domains) are refused on purpose: such a server
	// URL would first need to be vouched for by the instance domain's config.json.
	bool IsTrustedServerUrl(const FString& Url)
	{
		FString Rest = Url.TrimStartAndEnd().ToLower();

		// No scheme counts as cleartext: the SDK prepends ws:// to such a URL.
		FString Scheme = TEXT("ws");
		const int32 SchemeEnd = Rest.Find(TEXT("://"));
		if (SchemeEnd != INDEX_NONE)
		{
			Scheme = Rest.Left(SchemeEnd);
			Rest.RightChopInline(SchemeEnd + 3);
		}

		// The authority ends at '/' only, as in libwebsockets' lws_parse_uri: a '?' or '#'
		// stays in the host or port and fails the character checks below.
		int32 AuthorityEnd = Rest.Find(TEXT("/"));
		if (AuthorityEnd == INDEX_NONE)
		{
			AuthorityEnd = Rest.Len();
		}
		const FString Authority = Rest.Left(AuthorityEnd);

		// Host, then nothing or ":<digits>".
		int32 HostEnd = Authority.StartsWith(TEXT("[::1]")) ? 5 : Authority.Find(TEXT(":"));
		if (HostEnd == INDEX_NONE)
		{
			HostEnd = Authority.Len();
		}
		const FString Host = Authority.Left(HostEnd);
		const FString Port = Authority.Mid(HostEnd);
		if (Host.IsEmpty() || (!Port.IsEmpty() && (Port.Len() < 2 || Port[0] != TEXT(':'))))
		{
			return false;
		}
		for (int32 i = 1; i < Port.Len(); ++i)
		{
			if (Port[i] < TEXT('0') || Port[i] > TEXT('9'))
			{
				return false;
			}
		}

		const bool bLoopback = Host == TEXT("localhost") || Host == TEXT("127.0.0.1") || Host == TEXT("[::1]");
		if (!bLoopback)
		{
			for (int32 i = 0; i < Host.Len(); ++i)
			{
				const TCHAR C = Host[i];
				if (!((C >= TEXT('a') && C <= TEXT('z')) || (C >= TEXT('0') && C <= TEXT('9')) || C == TEXT('.') || C == TEXT('-')))
				{
					return false;
				}
			}
		}
		const bool bTurboTwin = Host == TEXT("turbotwin.cloud") || Host.EndsWith(TEXT(".turbotwin.cloud"));

		if (Scheme == TEXT("wss") || Scheme == TEXT("https"))
		{
			return bTurboTwin || bLoopback;
		}
		if (Scheme == TEXT("ws") || Scheme == TEXT("http"))
		{
			return bLoopback; // no cleartext token to a remote host
		}
		return false;
	}

	bool AllowTokenConnection(const FString& Url)
	{
		const FString Trimmed = Url.TrimStartAndEnd();
		const bool bTls = Trimmed.StartsWith(TEXT("https://")) || Trimmed.StartsWith(TEXT("wss://"));
		const TCHAR* Refusal = nullptr;
		if (!IsTrustedServerUrl(Url))
		{
			Refusal = TEXT("allowed: https/wss under turbotwin.cloud, or localhost");
		}
		// The websocket opens every connection through the proxy the HTTP module resolves
		// (-httpproxy=, [HTTP] HttpProxyAddress, then the system proxy), so on a cleartext URL
		// the proxy reads the upgrade request and the token in it. Through TLS it reads nothing.
		else if (!bTls && !FPlatformHttp::GetConfiguredProxyAddress().IsEmpty())
		{
			Refusal = TEXT("an HTTP proxy is set, and it would read the cleartext token");
		}
		else if (TlsCheckWeakened())
		{
			Refusal = TEXT("engine config weakens the websocket TLS certificate check");
		}
		if (Refusal)
		{
			UE_LOG(LogTemp, Error, TEXT("[TurboTwin] Refusing to connect to untrusted server '%s' (%s)"), *Url, Refusal);
			return false;
		}
		return true;
	}

	uint64 GetMpSessionId()
	{
		return ResolveUint64(TEXT("-MpSessionId="), TEXT("MpSessionId"), 0);
	}
}
