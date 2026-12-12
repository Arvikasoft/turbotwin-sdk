# Custom branding

On a dedicated deployment, a platform administrator can change the name,
colors and logos in **Platform → Branding**. Preview the changes in your
browser, then publish them to everyone without redeploying the app.

The settings cover the web app and its sign-in screen. The
[hosted sign-in page](#the-sign-in-provider-page) has separate settings.

## What you can customize

| Setting | What it controls |
|---|---|
| **App name** | Browser window title and the text wordmark. Names ending in “Twin” use two colors, as in **Turbo**Twin. |
| **Primary color** | Buttons, links, focus rings, accents. Button text color is derived automatically for contrast. |
| **Secondary color** | Secondary buttons and accents. |
| **Background color** | Choose a dark base color. The app uses it for cards, hover states and borders. It ignores light values to keep text readable. |
| **Logo** | A wordmark in the top left that replaces the icon and name. |
| **Logo icon** | A square symbol for the collapsed sidebar and other small spaces. Leave out the text. |
| **Favicon** | The browser tab icon. Defaults to the logo icon. |

## Image guidelines

| Asset | Format | Size |
|---|---|---|
| Logo | SVG or transparent PNG/WebP | Horizontal wordmark, at least 64 px tall, up to 512 KB |
| Logo icon | SVG or transparent PNG/WebP | Square (1:1), at least 128×128 px, up to 512 KB |
| Favicon | SVG, PNG, or ICO | Square, at least 32×32 px |

Use SVG for sharp edges at any size.

## Preview and publish

1. Open **Platform → Branding** and change the name and colors.
2. For each image, choose **Upload** or paste a URL.
3. Check how the new colors and logos look across the app. Only you can see this preview.
4. Choose **Save for everyone**. Users see the new branding the next time they load the app.

**Reset to deployment default** discards your customizations and restores
the branding from onboarding.

!!! tip "Browser tab icon not updating?"
    Browsers cache tab icons aggressively. After changing the favicon, do a
    hard refresh (`Ctrl+Shift+R`) or reopen the tab.

## The sign-in provider page

During sign-in, users briefly visit a page hosted by your authentication
provider. To match it to the app, share the values in **sign-in page
(manual mirror)** with your TurboTwin contact. If you administer the
provider, copy them into its branding settings yourself.
