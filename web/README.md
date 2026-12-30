# Web UI

This contains the web UI for espMH. The UI is written with the following stack:

* Typescript
* React
* Tailwind
* Shadcn/ui
* esbuild

It compiles everything into C++ header files which are copied to `dist` and included as a part of the platformio build process.

## Development

Install node v20+ and run, in `web/`:

```bash
npm install
npm run watch
```

This will continuously run the build as files change. When I develop, I typically also use the nodejs server:

```bash
npx cross-env PROXY_URL=http://hostname-of-your-hub node server.js
```

This does two things:

1. It proxies API requests to an actual hub on your local network.
2. It serves the files that `npm run watch` builds. Open `http://localhost:3000/index.html`: `/` is proxied and shows the UI from the hub's firmware.

Live updates and the sniffer do not work this way, because the UI opens its WebSocket on port 81 of `localhost`.

esbuild does not check types, so run `npm run typecheck` before committing.

### API Client

`web/api/api-zod.ts` was generated from the OpenAPI spec with `openapi-zod-client`, then edited by hand. Do not overwrite it: the generated version differs, for example in response types and limits. After changing the spec, generate a copy, compare, and carry over what you need:

```bash
npx openapi-zod-client ../docs/openapi.yaml -o /tmp/api-zod.ts --with-description --export-schemas
```

## Bundle loading

The compiled javascript bundle is large (~200 KB) and the ESP8266 is slow at serving it (5-10s), with occasional failures.

1. A small script embedded in `index.html` (`src/pageload.js`) loads the stylesheet and the bundle from the hub itself, retrying a failed request up to 5 times.
2. The stylesheet and the bundle are cached indefinitely using a `Cache-Control: max-age=31536000` header.
3. Filenames contain a content hash, so a new `index.html` loads new bundles. `index.html` itself is sent with `Cache-Control: no-cache`, so the browser asks for it on every visit. A browser that cached the page from firmware older than this change may show the old UI until you reload the page once.

The UI used to try a jsdelivr mirror of `dist/versions/<version>/` first. That was removed: the mirrored ref did not exist, and a CDN copy can drift from the firmware it is served for. `dist/versions/` is no longer written by the build.

## Releasing

The web UI ships inside the firmware:

1. Run `npm run build` (or `pio run`, which does it for you).
2. Check in the regenerated `dist/*.gz.h` headers at the repository root.