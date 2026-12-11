// Copyright 2026 Arvikasoft.

#pragma once

#include "CoreMinimal.h"

/**
 * Resolves TurboTwin connection settings with precedence: command-line > DefaultGame.ini > default.
 *
 * Lives in TurboTwinCommon so that any module (TurboTwin, STDBIntegration, WorkOSAuth, ...) can
 * read the same effective values without depending on UTurboTwinSettings or duplicating GConfig
 * lookups.
 *
 * Command-line overrides let the launcher spawn the same packaged binary against different orgs
 * or projects via per-channel launch_args (see AppChannelConfig.launch_args in the launcher
 * module). Example:
 *
 *     MyGame.exe -TurboTwinOrg=acme -TurboTwinProject=acme-demo \
 *                  -TurboTwinWorkOSOrgId=org_XXXXX
 */
namespace TurboTwinConfig
{
	/** -TurboTwinOrg=<name> > DefaultOrganizationName ini > "". */
	FString TURBOTWINCOMMON_API GetOrganizationName();

	/**
	 * Empty when a server URL and an organization are set, and the sign-in client id can be
	 * found (GetWorkOSClientId() or GetInstanceURL() is set). Otherwise the text to show the
	 * user: what is not set, and that a connection profile sets it. Call it before a sign-in
	 * or a connection starts, so the user gets this text and not a refused server, a
	 * database that does not exist or a sign-in that cannot start.
	 */
	FString TURBOTWINCOMMON_API GetMissingConnectionSettingsMessage();

	/**
	 * Editor: -TurboTwinProject=<name> > DefaultProjectName ini > "".
	 * Packaged: -TurboTwinProject=<name> > "" (the baked ini default is an editor
	 * convenience; without the arg the login UI shows the project selector).
	 */
	FString TURBOTWINCOMMON_API GetProjectName();

	/** -TurboTwinWorkOSOrgId=<id> > WorkOSOrganizationId ini > "". */
	FString TURBOTWINCOMMON_API GetWorkOSOrganizationId();

	/**
	 * -TurboTwinWorkOSClientId=<id> > WorkOSClientId ini > "".
	 *
	 * Empty means: ask the instance. Each TurboTwin instance is its own sign-in project, so no
	 * id is built in: UWorkOSAuthSubsystem reads workos.desktopClientId from the config.json
	 * of GetInstanceURL() and keeps it for the session. A value here wins and needs no network.
	 */
	FString TURBOTWINCOMMON_API GetWorkOSClientId();

	/**
	 * -TurboTwinInstanceURL=<url> > InstanceURL ini > "". The address of the TurboTwin web
	 * console the user signs in to. It is not the server URL: one server can host several
	 * instances, each with its own sign-in client.
	 */
	FString TURBOTWINCOMMON_API GetInstanceURL();

	/**
	 * The config.json address of an instance URL as a user pastes it: with or without
	 * https://, with a trailing slash or a page path (only the host and port are kept).
	 * Refuses http:// and any host that fails IsTrustedServerUrl(), with OutError naming the
	 * rule. Pure: it does not log or fetch.
	 */
	bool TURBOTWINCOMMON_API GetInstanceConfigUrl(const FString& InstanceUrl, FString& OutConfigUrl, FString& OutError);

	/**
	 * Reads workos.desktopClientId from a config.json body. Refused when the body is not JSON,
	 * a field is missing, its serverUrl fails IsTrustedServerUrl(), ConfiguredServerUrl is
	 * empty, or ConfiguredServerUrl names another server (scheme and path aside). OutError
	 * completes the sentence "Could not get the sign-in settings of your instance: ...".
	 * Pure: it does not log or fetch.
	 */
	bool TURBOTWINCOMMON_API ParseInstanceConfig(const FString& Body, const FString& ConfiguredServerUrl,
		FString& OutDesktopClientId, FString& OutError);

	/**
	 * -TurboTwinServerURL=<url> > DefaultServerURL ini > "". Any source can set this value
	 * (the command line, the ini, or a -ini: override), so it is not trusted here: every
	 * connection that carries the user's token checks it with AllowTokenConnection().
	 */
	FString TURBOTWINCOMMON_API GetServerURL();

	/**
	 * Whether a server URL may receive the signed-in user's token: https/wss on turbotwin.cloud
	 * or a subdomain of it, or localhost / 127.0.0.1 / [::1] with any scheme. A URL without a
	 * scheme counts as cleartext (the SpacetimeDB SDK prepends ws://), so it passes only for
	 * localhost. Pure: it does not log.
	 */
	bool TURBOTWINCOMMON_API IsTrustedServerUrl(const FString& Url);

	/**
	 * The check every connection that carries the user's token calls before it attaches the
	 * token: IsTrustedServerUrl(), no HTTP proxy on a cleartext URL, and no engine config that
	 * weakens the websocket's TLS certificate check. Logs the refusal once.
	 */
	bool TURBOTWINCOMMON_API AllowTokenConnection(const FString& Url);

	/**
	 * -MpSessionId=<u64> > MpSessionId ini > 0. The multiplayer session id the
	 * client should join on startup (the portal's "Launch" button forwards the
	 * trainee's onboarding session id here). 0 / unparseable means "no deep-link
	 * session" — the client keeps the server-assigned default session.
	 */
	uint64 TURBOTWINCOMMON_API GetMpSessionId();
}
