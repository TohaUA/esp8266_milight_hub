# Web UI

This contains the web UI for espMH. The UI is written with the following stack:

* Typescript
* React
* Tailwind
* Shadcn/ui
* esbuild

It compiles everything into C++ header files which are copied to `dist` and included as a part of the platformio build process.

## Development

It _should_ be enough to install node v20+ and run:

```bash
npm run watch
```

This will continuously run the build as files change. When I develop, I typically also use the nodejs server:

```bash
cross-env PROXY_URL=http://hostname-of-your-hub node server.js
```

This does two things:

1. It proxies API requests to an actual ESP8266 running on your local network.
2. It serves the compiled files from `dist/compiled` so you don't have to recompile when you make changes.

### API Client

The API client in `web/api` is generated from the openapi spec using `openapi-zod-client`. Run it with this command:

```bash
openapi-zod-client ../docs/openapi.yaml -o ./api/api-zod.ts --with-description --export-schemas
```

## Bundle loading

The compiled javascript bundle is large (~200 KB) and the ESP8266 is slow at serving it (5-10s), with occasional failures.

1. A small script embedded in `index.html` (`src/pageload.js`) loads the stylesheet and the bundle from the hub itself, retrying a failed request up to 5 times.
2. These files are cached indefinitely using a `Cache-Control: max-age=31536000` header.
3. Filenames contain a content hash so new versions will automatically cache-bust.

The UI used to try a jsdelivr mirror of `dist/versions/<version>/` first. That was removed: the mirrored ref did not exist, and a CDN copy can drift from the firmware it is served for. `dist/versions/` is no longer written by the build.

## Releasing

The web UI ships inside the firmware:

1. Run `npm run build` (or `pio run`, which does it for you).
2. Check in the regenerated `dist/*.gz.h` headers at the repository root.