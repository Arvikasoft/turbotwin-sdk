---
description: Log in to TurboTwin or switch login profile (opens a browser only when a login has expired)
argument-hint: [profile] [--url <instance URL>] [--org <org_id>] [--no-activate] [--status]
allowed-tools: [Bash, mcp__turbotwin__switch_login_profile, mcp__plugin_turbotwin_turbotwin__switch_login_profile, mcp__turbotwin__get_connection_status, mcp__plugin_turbotwin_turbotwin__get_connection_status]
disable-model-invocation: true
---

# TurboTwin Login

A **login profile** is one saved TurboTwin login for one platform account (and
one org at a time). Each profile keeps its own refresh chain, so switching
between profiles needs no browser while their logins are alive.

## Steps

1. Run the login command with the Bash tool and **`run_in_background: true`**
   (the user cannot see Bash output, and a foreground login blocks until they
   confirm the code you have not shown them yet):

```bash
f="${CLAUDE_PLUGIN_ROOT}/server/login.js"; if [ -f "$f" ]; then node "$f" $ARGUMENTS; else cd "$(git rev-parse --show-toplevel)/mcp-server" && npx tsx src/login.ts $ARGUMENTS; fi
```

The plugin runs its bundled login; a TurboTwin source checkout runs the login
from source. Then wait (a foreground Bash `until` loop on the task's output
file, timeout 60000) for a line with `Code:`, `Login successful`, or an error.
On `Code:`, write the **Sign-in URL** and the **Code** in your reply to the
user now, then wait for the task to finish (it gives up after 5 minutes).

2. What the arguments mean:
   - no arguments: this session's profile (refreshes silently while its login lives)
   - `--url <instance URL>`: the first login, when no profile is saved yet
   - `<profile>`: switch to that saved profile (no browser while its login lives)
   - `<name> --url <instance URL>`: first login to another platform account. A
     name that is not saved yet needs `--url`; without it nothing is changed.
   - `--org <org_id>`: sign in to, or switch the profile to, that org
   - `--client-id <id>`: the WorkOS client for a new profile
   - `--browser`: use the browser callback instead of a device code
   - `--device`: a device code only; fail instead of falling back to the browser
     callback (a login Claude starts itself passes it)
   - `--no-activate`: log in to (or refresh) that profile, but keep the active
     profile as it is, for a login that a tool uses by name
   - `--status`: list profiles, their token lifetime and whether they can refresh

   A profile keeps its platform account and WorkOS client for good; the command
   refuses to re-point one (log out of it first, or pick another name).

   The login also becomes the **active** profile: the one new Claude sessions
   start on, and scripts outside Claude use. Sessions already running, and the
   scripts they run (`tt-token`), keep their own profile. To start a session on
   a chosen profile: `TT_PROFILE=<profile> claude`.

3. When a login is needed, a browser tab opens on a code-confirmation page
   ("Confirm this code is shown on your device"). The device is this chat: the
   user compares the page with the Code from your reply. If no tab opens, they
   open the Sign-in URL. Only one login runs at a time; a second `/tt-login`
   waits for it.

4. After "Login successful", call `switch_login_profile` with the printed
   `Profile:`, also when it is this session's profile already: that re-binds the
   session (and the scripts it runs) to the new login and org. (Another
   session's login never moves this one on its own.) Call it on **every**
   TurboTwin server this session has (`mcp__turbotwin__…` and
   `mcp__plugin_turbotwin_turbotwin__…`, whichever exist): servers on different
   profiles make `tt-token` refuse to pick one. Relay the tool's answer. With
   `--no-activate`, skip this step: the session stays on its profile.

5. Call `get_connection_status` and tell the user its `version`, then relay
   every line of its `actions` verbatim (for example auto-update off, or a
   newer release). Say nothing more about it when `actions` is empty.

6. Never `cat` or Read `~/.turbotwin/*.json`. Run this command only when the
   user asks for it, and never in a loop.
