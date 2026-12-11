# Custom Branding

Platform accounts with a dedicated TurboTwin deployment can re-brand the web
application — product name, colors, logos, and browser icon — so it presents as
your own product. Branding applies everywhere, including the sign-in page, and
changes take effect for every user without a redeploy.

!!! info "Availability"
    Branding is available to **platform administrators** on dedicated
    deployments (your own domain such as `yourcompany.turbotwin.cloud`). It is
    managed on the **Platform → Branding** page.

## What you can customize

| Setting | What it controls |
|---|---|
| **App name** | Browser window title and the text wordmark. A name ending in "Twin" keeps the two-tone wordmark treatment (e.g. **Turbo**Twin). |
| **Primary color** | Buttons, links, focus rings, accents. Button text color is derived automatically for contrast. |
| **Secondary color** | Secondary buttons and accents. |
| **Background color** | The base surface color. All card, hover, and border shades are derived from this one value, so a single pick re-tones the whole app (e.g. a deep blue instead of charcoal). Must be a dark color — light values are ignored to keep text readable. |
| **Logo** | Your full brand wordmark image, shown at the top left. When set, it replaces the icon + name text entirely. |
| **Logo icon** | A square 1:1 logomark (no text) used in tight spaces such as the collapsed sidebar, and as the browser-tab icon when no favicon is set. |
| **Favicon** | The browser-tab icon. Optional — defaults to the logo icon. |

## Image guidelines

| Asset | Format | Size |
|---|---|---|
| Logo | SVG preferred; PNG/WebP with transparent background | Horizontal wordmark, at least 64 px tall, up to 512 KB |
| Logo icon | SVG preferred; PNG/WebP with transparent background | Square (1:1), at least 128×128 px, up to 512 KB |
| Favicon | SVG, PNG, or ICO | Square, at least 32×32 px |

SVG scales crisply at every size and is the best choice for all three.

## How editing works

1. Open **Platform → Branding** (platform administrators only).
2. Adjust colors, name, and logos. **Changes preview live in your browser
   only** — the entire app re-skins as you edit, so what you see is exactly
   what ships. Nobody else sees your draft.
3. Upload image files with the per-slot **Upload** buttons, or paste a URL.
4. Click **Save for everyone**. The new branding applies to all users —
   including the sign-in page — the next time they load the app.
5. **Reset to deployment default** returns to the branding configured for your
   deployment at onboarding, discarding saved customizations.

!!! tip "Browser tab icon not updating?"
    Browsers cache tab icons aggressively. After changing the favicon, do a
    hard refresh (`Ctrl+Shift+R`) or reopen the tab.

## The sign-in provider page

Signing in briefly passes through the hosted authentication page, which is
styled separately by your TurboTwin operator. The Branding page includes a
**"sign-in page (manual mirror)"** panel that lists the exact values matching
your current branding — share them with your TurboTwin contact (or paste them
into the authentication provider's branding settings if you administer it) so
the sign-in step matches the app.
