# Host a web app

Publish a static site, portal or SDK dashboard for your organization.
TurboTwin provides the address and hosting. Your CI builds the app and
uploads the finished files. Your source stays in your repository.

!!! warning "Anyone with the URL can open the site"
    Set up [sign-in](../typescript/browser-client.md) separately for your
    app. Keep tokens out of files you publish.

| Setting | Details |
|---|---|
| Access | Organization administrators create, deploy and delete apps. Organization viewers can see the list. |
| Location | **Web Apps** in the organization console |
| Limits | Three apps per organization, two custom domains per app |
| Address | Each app has its own `azurestaticapps.net` site, separate from your instance URL. |

## Create a web app

1. In the organization console, choose **Web Apps → Create web app**.
2. Enter a permanent name of 2 to 24 lowercase letters, digits or internal hyphens, such as `portal`.
3. Choose **Create**. Within about a minute, open the assigned address, such as `https://red-sea-0a1b2c3d4.4.azurestaticapps.net`. You'll see a placeholder until your first deployment.

If hosting is unavailable for your platform account, ask a platform
administrator to enable it. If creation fails and the app is missing
from the list, retry with the same name to recover the same site.
If **Creating** persists beyond a minute, delete the unfinished app
and create it again with the same name.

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

With `skip_app_build: true`, each push to `main` replaces the site with
the output of your own build step, using your Node version and lockfile.

### Other CI systems

The current host accepts an Azure Static Web Apps deployment token.
After building, run this upload step with the token in your CI environment.

```sh
npx @azure/static-web-apps-cli deploy ./dist --deployment-token "$WEB_APP_DEPLOY_TOKEN" --env production
```

If the hosting provider changes, check this guide for the new upload step.

## Single-page app fallback

If a reload on `/settings` returns 404, configure the site to serve
`index.html` for client-side routes. Save the following file as
`staticwebapp.config.json` in your build output. In Vite, place it in
`public/` so the build copies it into `dist/`.

```json
{
  "navigationFallback": {
    "rewrite": "/index.html",
    "exclude": ["/assets/*", "*.{css,js,mjs,json,png,jpg,jpeg,gif,svg,ico,webp,woff,woff2,wasm,txt}"]
  }
}
```

The `exclude` list keeps missing assets visible as 404 errors. TurboTwin
supports only `navigationFallback` in this file. Custom routes, sign-in
settings, headers and preview environments are unsupported.

## Custom domain

Use a subdomain such as `app.example.com`. The bare domain `example.com`
is unsupported.

1. In the console, open the web app, enter the domain under **Custom
   domains** and press **Add**.
2. The console lists the DNS records that the domain needs. Create each one
   at your DNS provider, exactly as listed. Today they are a TXT record and a
   CNAME record, for example:

    | Type | Name | Value |
    |---|---|---|
    | TXT | `_dnsauth.app.example.com` | the token that the console shows |
    | CNAME | `app.example.com` | `red-sea-0a1b2c3d4.4.azurestaticapps.net` |

    Use the values from the console for your own app. If your DNS provider
    adds the zone name, enter just `_dnsauth.app` for the TXT record in the
    `example.com` zone.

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

Deploy tokens never expire. Anyone with a copy can publish to the site.
If a token leaks, replace it immediately.

1. Open the web app and press **Reset token**. Confirm to invalidate
   the old token immediately.
2. Save the new token in the `WEB_APP_DEPLOY_TOKEN` secret of every
   repository that deploys this web app.
3. Run the workflow again to deploy a known good build.

## Delete a web app

Open the web app and press **Delete web app**, then type its name to confirm.
This deletes the site, its content and its custom domains, and its deploy
token stops working. Delete the DNS records of its custom domains afterwards.

If the delete does not finish, the web app shows **Deleting**: press
**Delete again**. Deleting your organization deletes its web apps too.
