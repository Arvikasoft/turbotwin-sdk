# Hosted Web Apps

A **web app** is a static site that the platform hosts for your organization:
the built files of a TypeScript app on the SDK, a portal, a dashboard. The
platform creates the site and gives it an address. Your own CI builds the app
and uploads the files with a deploy token. We run no build for you and keep
no copy of your source.

Each web app gets its own address on `azurestaticapps.net`, so the browser
treats it as its own site, apart from your instance URL. You can add up to
two custom domains of your own.

| | |
|---|---|
| Who | An org admin creates, deploys and deletes. An org viewer sees the list. |
| Where | Org console, **Web Apps** in the sidebar |
| Limits | 3 web apps per organization, 2 custom domains per web app |
| Content | Public: anyone with the address can open it. Sign-in for your app is set up separately (see [Browser Client](../typescript/browser-client.md)). |

## Create a web app

1. In the org console, open **Web Apps** and press **Create web app**.
2. Give it a name: 2 to 24 lower-case letters, digits or inner hyphens, for
   example `portal`. You cannot rename a web app later.
3. Press **Create**. The platform creates the site, which takes up to a
   minute. The web app then shows its address, for example
   `https://red-sea-0a1b2c3d4.4.azurestaticapps.net`.

The address shows a placeholder page until your first deploy.

If the create fails and the web app is not in the list, press **Create**
again with the same name. That is safe: you get the same site back, never a
second one. A web app that shows **Creating** is still being made: wait a
minute. If it stays **Creating**, delete it and create it again with the
same name.

If the page says that web app hosting is not set up on this platform
account, the platform administrator has not turned the feature on. Ask them.

## Deploy from GitHub Actions

Your CI builds the app and uploads the build folder with the deploy token.

1. Open the web app and press **Show deploy token**. Copy the token.
2. In your GitHub repository, open **Settings → Secrets and variables →
   Actions** and add a repository secret named `WEB_APP_DEPLOY_TOKEN` with
   the token as its value.
3. Add this file to the `.github/workflows/` folder of your repository as
   `deploy-web-app.yml` (the console shows the same file, ready to copy). Set `app_location` to the folder that your
   build writes: `dist` for Vite, `build` for Create React App.

```yaml
name: Deploy web app

on:
  push:
    branches: [main]
  workflow_dispatch:

jobs:
  deploy:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4
      - uses: actions/setup-node@v4
        with:
          node-version: 22
      - run: npm ci
      - run: npm run build
      - uses: Azure/static-web-apps-deploy@v1
        with:
          azure_static_web_apps_api_token: ${{ secrets.WEB_APP_DEPLOY_TOKEN }}
          action: upload
          app_location: dist
          skip_app_build: true
          skip_api_build: true
```

`skip_app_build: true` uploads the folder as it is: your own build step runs
before it, with your Node version and your lock file. Each push to `main`
replaces the content of the site.

This upload step belongs to the hosting that a web app uses today. It can
change later. This guide then gives the new step before the old one stops.

Another CI system can deploy too. Today the token is an Azure Static Web Apps
deployment token, so the Static Web Apps command-line tool uploads with it:
`npx @azure/static-web-apps-cli deploy ./dist --deployment-token
"$WEB_APP_DEPLOY_TOKEN" --env production`. This command belongs to the
hosting of today as well.

## Single-page app fallback

An app with client-side routes (React Router, Vue Router) needs every
unknown path to serve `index.html`, or a reload on `/settings` answers 404.
Put this file in the build folder as `staticwebapp.config.json`. With Vite,
put it in `public/`, which Vite copies into `dist/`.

```json
{
  "navigationFallback": {
    "rewrite": "/index.html",
    "exclude": ["/assets/*", "*.{css,js,mjs,json,png,jpg,jpeg,gif,svg,ico,webp,woff,woff2,wasm,txt}"]
  }
}
```

The `exclude` list keeps a missing file a real 404, so a broken asset link
shows in the browser console instead of returning your page as a script.

Use only `navigationFallback` in this file. The file format has more keys
(routes, sign-in, headers), and we do not support them: they can stop
working when the hosting changes. Preview environments are not supported.

## Custom domain

A custom domain must be a subdomain, for example `app.example.com`. Most DNS
providers cannot put a CNAME record on a bare domain (`example.com`).

1. In the console, open the web app, enter the domain under **Custom
   domains** and press **Add**.
2. The console lists the DNS records that the domain needs. Create each one
   at your DNS provider, exactly as listed. Today they are a TXT record and a
   CNAME record, for example:

    | Type | Name | Value |
    |---|---|---|
    | TXT | `_dnsauth.app.example.com` | the token that the console shows |
    | CNAME | `app.example.com` | `red-sea-0a1b2c3d4.4.azurestaticapps.net` |

   This is an example, not a promise: the records can change with the
   hosting, so always create the ones that the console lists. The console
   gives each name in full. Some DNS providers want only the part before
   the zone, for example `_dnsauth.app` in the zone `example.com`.

   The TXT record can take a minute to appear in the list. If the list has
   only the CNAME record, press **Check**.
3. Press **Check** to read the domain's status. It goes from `Validating`
   to `Ready` once the records are visible and the certificate is issued.
   Once the records are visible, this usually takes less than half an hour.
   DNS changes can take longer to spread. Nothing checks on its own: press
   **Check** again until the domain is `Ready`.

A domain in `Failed` shows the reason. The usual causes are a missing or
mistyped record, or a domain that another site already uses. Fix the record
and press **Check**. If the domain stays `Failed`, remove it and add it
again.

**Remove** takes the domain off the web app. Delete its DNS records
afterwards.

## Reset a leaked token

The deploy token does not expire. Anyone who has it can publish to your web
app. If it leaks (a log, a screenshot, a former colleague's laptop):

1. Open the web app and press **Reset token**. The confirm says it: the old
   token stops working at once.
2. Save the new token in the `WEB_APP_DEPLOY_TOKEN` secret of every
   repository that deploys this web app.
3. Run the workflow again to deploy a known good build.

## Delete a web app

Open the web app and press **Delete web app**, then type its name to confirm.
This deletes the site, its content and its custom domains, and its deploy
token stops working. Delete the DNS records of its custom domains afterwards.

If the delete does not finish, the web app shows **Deleting**: press
**Delete again**. Deleting your organization deletes its web apps too.
