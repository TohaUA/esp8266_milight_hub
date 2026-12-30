# CLAUDE.md

## Project Overview

ESP8266 MiLight Hub — firmware for ESP8266/ESP32 that replaces Milight/LimitlessLED WiFi gateways. Controls Milight bulbs via 2.4 GHz radio (NRF24L01+ or LT8900) with web UI, MQTT, REST API, and UDP gateway emulation. Fork maintained at `TohaUA/esp8266_milight_hub`.

One-way radio protocol: hub sends commands to bulbs, no acknowledgment. Hub maintains authoritative state.

## Build Commands

```bash
# Firmware (PlatformIO) — most common targets
pio run -e d1_mini                # Build D1 Mini
pio run -e esp32                  # Build ESP32
pio run                           # Build all (nodemcuv2, d1_mini, esp12, esp07, huzzah, d1_mini_pro, esp32)
pio run -e nodemcuv2 --target upload --upload-port /dev/cu.usbserial-1120

# Tests (native, no hardware)
pio test -e native                          # all native suites
pio test -e native -f test_native_settings  # one suite
# Suites: test/test_native_*/ ; shims, fault injection and limits: test/native_shims/README.md

# Tests (on-device, requires hardware)
pio test -e nodemcuv2 --upload-port /dev/cu.usbserial-1120 --test-port /dev/cu.usbserial-1120
pio test -e esp32 --upload-port /dev/cu.SLAB_USBtoUART --test-port /dev/cu.SLAB_USBtoUART
# Tests: test/test_embedded/test_embedded.cpp — 22 tests, shared across all envs

# Web UI
cd web && npm install && npm run build    # Production (gzips into C++ headers)
npm run build-dev                          # Dev build (still minified, no source maps; does NOT update dist/*.gz.h)
npm run watch                              # Watch mode
npm run typecheck                          # tsc --noEmit (esbuild does not check types)
```

```bash
# API spec against the code: routes, settings keys, /about fields (needs PyYAML; runs in CI)
python3 .check_api_spec.py
```

Debug flags (uncomment in `platformio.ini` `[base]`): `-D DEBUG_PRINTF`, `-D MQTT_DEBUG`, `-D MILIGHT_UDP_DEBUG`, `-D STATE_DEBUG`

## REST API

All endpoints served by `MiLightHttpServer` on port 80. WebSocket on port 81 (state broadcasts). Auth via HTTP Basic when `admin_username` + `admin_password` are set.

| Method | Path | Description |
|--------|------|-------------|
| GET | `/` | Serve web UI (gzipped from PROGMEM) |
| GET | `/settings` | Get settings (passwords redacted to `"***"`) |
| PUT | `/settings` | Patch settings (JSON merge-patch). `"***"` values are ignored, not saved |
| POST | `/settings` | Upload a `config.json` file. It is validated before anything is replaced; any error returns 400 and changes nothing. Passwords given as `"***"` (or omitted) keep their current values, and aliases are kept. A file without `admin_username` turns the login off |
| GET | `/about` | System info: firmware, version, variant, IP and WiFi details, reset reason, free heap/stack, filesystem usage (the `flash_*` fields are LittleFS, not program flash), MQTT status, queue stats |
| POST | `/system` | System commands: `{"command":"restart"}` or `{"command":"clear_wifi_config"}` (erases WiFi credentials from the SDK store and, in settings, both SSID/password pairs plus static IP and DNS, then restarts into the portal) |
| GET | `/remote_configs` | List the names of the available remote types (JSON array of strings) |
| GET | `/gateways` | List the groups that have an alias, with their state (chunked transfer). Groups without an alias are not included |
| PUT | `/gateways` | Batch update multiple groups. 400 and nothing sent if any `device_type` is missing or unknown |
| GET/PUT/POST/DELETE | `/gateways/:device_id/:type/:group_id` | CRUD + control a specific bulb group |
| GET/PUT/POST/DELETE | `/gateways/:device_alias` | Same, using alias name instead of raw IDs |
| GET/POST | `/transitions` | List / create transitions |
| GET/DELETE | `/transitions/:id` | Get / delete a transition |
| ANY | `/raw_commands/:type` | Send raw radio packets |
| GET | `/gateway_traffic` | Listen for radio packets (long-poll) |
| GET | `/gateway_traffic/:type` | Listen filtered by remote type |
| GET/POST | `/aliases` | List / create aliases. Names are 1-32 bytes and unique; an unknown `device_type` is rejected |
| PUT/DELETE | `/aliases/:id` | Update / delete alias by numeric ID. Same checks as create |
| GET/DELETE/POST | `/aliases.bin` | Download / delete / upload binary aliases file. GET is 404 when the file does not exist. A damaged or incomplete upload returns 400 and changes nothing |
| GET | `/backup` | Download full backup (settings + aliases as JSON), including all passwords in plaintext |
| POST | `/backup` | Restore from backup file, then apply the settings. `"***"` passwords keep their current values |
| POST | `/mqtt/sync` | Publish the MQTT state of every group currently in the in-memory cache (not groups that are only saved on the filesystem). 503 if MQTT is not configured; if it is configured but disconnected, nothing is published although the response is still a success |
| POST | `/firmware` | OTA firmware upload. Unsaved bulb state is written before the upload starts |

**Bulb command JSON** (PUT/POST to gateways): `{"status":"on","level":50,"color":"120,100,100","color_temp":200,"mode":4,"command":"night_mode","transition":2.5}`. Here `transition` is a duration in seconds (a number); any other type is ignored with a log warning. `mode`, `effect`, `command` and `commands` cannot be transitioned and are applied directly; `temperature` transitions as `kelvin` (`MiLightClient::getTransitionField()`). A request that selects `night_mode` ignores `transition`. Field-level transitions with explicit start and end values are created through `POST /transitions`.

## MQTT

### Topic Patterns

Configurable via settings. Default patterns with variable placeholders:

| Setting | Default | Purpose |
|---------|---------|---------|
| `mqtt_topic_pattern` | `milight/commands/:device_id/:device_type/:group_id` | Subscribe for commands |
| `mqtt_update_topic_pattern` | (empty) | Publish command deltas |
| `mqtt_state_topic_pattern` | `milight/state/:device_id/:device_type/:group_id` | Publish full state (retained) |
| `mqtt_client_status_topic` | `milight/client_status` | Birth/LWT messages |

**Variables**: `:device_id` (hex, e.g. `0x1234`), `:hex_device_id`, `:dec_device_id`, `:device_type` (e.g. `rgb_cct`), `:group_id` (0-8), `:device_alias` (alias name). Longer tokens replaced first to avoid substring matches.

### Message Flow

- **Inbound**: MQTT message on `mqtt_topic_pattern` → `publishCallback()` → `MiLightClient::update()` → radio TX
- **Outbound delta**: after any command → publish to `mqtt_update_topic_pattern` (not retained)
- **Outbound state**: full group state → publish to `mqtt_state_topic_pattern` (retained). Rate-limited by `mqtt_state_rate_limit` (default 500ms) and debounced by `mqtt_debounce_delay` (default 500ms)
- **Client status**: with `simple_mqtt_client_status` (default true) the payload is the bare string `connected` on connect and `disconnected` for both the LWT and a clean disconnect. With it false, the payload is a JSON object whose `status` field is `connected`, `disconnected_unclean` (LWT) or `disconnected_clean`, plus abbreviated `/about` info
- **HA Discovery**: publishes to `<home_assistant_discovery_prefix>/light/milight_hub_<ESP_ID>/<device_type>_<hex_device_id>_<group_id>/config` (the alias is deliberately not part of the topic). Paced: 1 message per `loop()` iteration via `DiscoveryPacer`. Triggered on MQTT connect and settings save. Nothing is sent while MQTT is disconnected. Removals of deleted aliases stay in `deletedGroupIdAliases` (memory only) until they are published, and are skipped if the bulb has an alias again. `Settings::load()` keeps them, and a restore from `POST /backup` adds the aliases it replaces.
- **Reconnect sync**: on MQTT reconnect, `bulbStateUpdater->syncAll()` republishes all cached states

### BulbStateUpdater

Queues dirty bulb IDs in a `CircularBuffer<BulbId, 50>`. An update to group 0 also queues groups 1-N whose state changed. Bulbs already queued are not added twice. If the queue is full, the remaining groups are picked up from the store by their `mqttDirty` flag once the queue has drained. Flushes one per `loop()` call when `mqtt_state_rate_limit` has elapsed. Disabled during command processing (`onUpdateBegin`/`onUpdateEnd`) to batch state changes. `syncAll()` does not use the queue: it publishes every cached group immediately in one call, bypassing the rate limit and debounce, and sets no dirty flag (a publish that fails there is not retried).

## Web UI

**Stack**: React 18 + TypeScript + Tailwind CSS 3 + Radix UI primitives + esbuild

**Routing**: Hash-based (`/#/dashboard`, `/#/settings`, `/#/sniffer`). No router library — `window.location.hash` + `useState`.

**Pages**: `dashboard` (light control cards), `settings` (tabbed: Hardware, Radio, MQTT, Network, State, UDP, System), `sniffer` (live packet viewer via WebSocket)

**API client**: Zodios with Zod schemas (`web/api/api-zod.ts`, generated from OpenAPI and then edited by hand: do not overwrite it, see `web/README.md`). Axios for HTTP.

**WebSocket**: port 81, JSON messages. State updates broadcast as `{"s":{...state...}}` with normalized fields (STATE, COLOR_MODE, LEVEL, COLOR, KELVIN). Reconnects every 3s. Max 500 messages buffered client-side.

**State management**: React Context providers — `LightProvider` (bulb states), `SettingsProvider` (device settings), `WebSocketProvider` (WS connection). No Redux/Zustand.

**Settings page**: nothing is sent until the user presses Save. `settings-index.tsx` sends only the changed fields through `updateSettings()` in `SettingsProvider`, which also stores the saved values in the context. A refusal shows the hub's `error` text on the field named by its `<key>:` prefix, or in the save bar; if the user has left the page or undone the edits by then, it is shown as a toast. The pure logic is in `web/lib/settings-form.ts`. In the form a stored password is `null` (shown empty, placeholder "unchanged"), and `""` means no password; `null` is never sent for a password.

**Path aliases**: `@/` maps to project root web dirs — `@/components/` → `web/components/`, `@/lib/` → `web/lib/`, `@/api/` → `web/api/`, `@/hooks/` → `web/hooks/` (configured only in `web/tsconfig.json` as `@/*` → `./*`; esbuild picks it up from there, `build.mjs` has no alias setting).

**Build output**: `web/dist/build/bundle.{js,css}` → `web/inline.js` gzip-compresses → `web/dist/compiled/*.gz.h`, which production builds (`npm run build`) copy to the repo-root `dist/*.gz.h`. The firmware includes the repo-root copies (`-I dist`). `npm run build-dev` skips the copy, so it never changes what the firmware ships. The page loader (`web/src/pageload.js`, inlined into `index.html`) fetches both bundles from the hub itself, with retries; there is no CDN. `/` is served with `Cache-Control: no-cache`; the bundles, whose URLs contain a content hash, are cached for a year. The `.build_web.py` pre-build script runs `npm install && npm run build` automatically.

**Key directories**:
```
web/
  api/          — Zodios API client + Zod schemas (generated, then hand-edited)
  components/   — UI components (ui/ for primitives, light/ for domain)
  hooks/        — Custom hooks (debounce, rate-limit, toast)
  lib/          — Context providers (light-state, settings, websocket), utils
  src/pages/    — Page components
  dist/         — Build output (build/, compiled/*.gz.h); versions/ holds old CDN copies that nothing loads or regenerates
```

## Architecture

### Build Pipeline

1. `.build_web.py` (pre-build script) — runs `npm install && npm run build` in `web/`, which runs:
   - `web/build.mjs` — esbuild bundles React/TS → `web/dist/build/bundle.{js,css}`
   - `web/inline.js` — gzip-compresses → `web/dist/compiled/*.gz.h`, copied to repo-root `dist/*.gz.h` in production builds
2. `.patch_rf24.py` (pre-build script) — patches RF24 1.5.0 `printf_P` macro conflict
3. `.get_version.py` (invoked from `build_flags`) — derives version from `git describe --always`, passes as `-DMILIGHT_HUB_VERSION`

### platformio.ini Structure

`[base]` has common flags and libs. `[esp8266]` extends base with ESP8266-only flags (`board_f_cpu=160MHz`, `PIO_FRAMEWORK_ARDUINO_MMU_CACHE16_IRAM48`, `HTTP_UPLOAD_BUFLEN=128`). `[esp32]` extends base with its own flags (`HTTP_UPLOAD_BUFLEN=1024`, `-Wno-deprecated-declarations`). All board `[env:*]` sections reference `${esp8266.build_flags}` or `${esp32.build_flags}`, never `${base.build_flags}` directly. `[env:native]` runs host unit tests and is not in `default_envs`. It does not extend `[base]`, so it skips the web build, and it repeats the versions of ArduinoJson, CircularBuffer, PathVariableHandlers and StreamUtils: change them in both places.

### Core Module Dependency Graph

```
main.cpp
  +-- WebServer/ --> MiLight/, MQTT/, MiLightState/, Settings/, Transitions/
  +-- MQTT/ --> MiLight/, MiLightState/, Settings/
  +-- MiLight/ --> Radio/, MiLightState/, Settings/, Transitions/, Types/
  +-- Radio/ --> Settings/, Types/
  +-- MiLightState/ --> MiLight/ (remote configs; circular), Radio/, Types/, DataStructures/, Environment/, Helpers/
  +-- Transitions/ --> DataStructures/, Types/
  +-- Types/, Helpers/, LEDStatus/, SSDP/  (leaf modules)
```

### Key Data Flows

**Command (HTTP/MQTT) → Radio TX:**
`MiLightHttpServer` or `MqttClient` → `MiLightClient::update()` → `PacketFormatter` (polymorphic) → `PacketSender::enqueue()` → `PacketQueue` (CircularBuffer) → `RadioSwitchboard::write()` → NRF24/LT8900 SPI

`MiLightClient::prepare()` selects the target bulb first. It returns false for an unknown remote type; no bulb is then selected and later commands are ignored.

**Radio RX → State Update → MQTT + WebSocket:**
`handleListen()` → `PacketFormatter::parsePacket()` → `GroupStateStore::patch()` → `MqttClient::sendUpdate()` + `BulbStateUpdater::enqueueUpdate()` + `WebSocketsServer::broadcastTXT()`

## Settings System

### Storage

- **On disk**: `/config.json` (LittleFS) — plaintext, including passwords
- **In memory**: `Settings` singleton (global in `main.cpp`)
- **Aliases**: `/aliases.bin` (separate binary file, loaded via `Settings::loadAliases()`)
- **Backup**: `/backup.json` (temporary, during backup download and restore)

### Flow

`Settings::load()` → reads and parses `/config.json` → `resetPreservingPasswords()` (every field back to its default except the four passwords and the pending HA removals) → `patchValidFields()`, which skips each invalid field with a log line and applies the rest; a login that is too long is kept, so that auth stays on. If the file is not a JSON object, the in-memory settings are left alone and `load()` returns false. `/aliases.bin` is loaded in every case. `load()` does not rewrite the file after an error. Legacy aliases found in `/config.json` are ported to `/aliases.bin` if that file does not exist and every field was valid. After boot, only DELETE and POST `/aliases.bin` call `load()`.

`Settings::save()` writes `/config.json.tmp` and `/aliases.bin.tmp`, checks their stored size, then renames both over the real files. If any step fails it removes the temp files and returns false. Each file is then either the old or the new one, never a partial one. `PUT /settings` and the alias endpoints then answer 500, although the change is active until the next restart; `clear_wifi_config` answers 500 and does not restart. The portal only logs it.

After each successful save `/config.json` is also copied to `/config.json.bak`. `Settings::loadAtBoot()`, used only by `setup()`, restores that copy when `/config.json` is missing or cannot be parsed; otherwise the hub would run on defaults, with no login. If the copy is unusable too, the hub does start on defaults and leaves the damaged file in place until something saves settings.

`GET /settings` → reads `/config.json` from disk → redacts password fields to `"***"` → serves JSON.

`PUT /settings` → `Settings::patch(jsonBody)` → validates → applies. `"***"` values are skipped (not saved) to prevent redaction sentinel from overwriting real passwords. This applies to: `admin_password`, `mqtt_password`, `wifi_password`, `wifi_password_secondary`.

`POST /settings` → the upload is written to `/config.json.upload` → `Settings::replaceFrom()` parses, validates and saves a new `Settings`, and replaces the live one only if the save succeeded. A password that is `"***"` or omitted keeps its current value. Other omitted fields return to defaults, so a file without `admin_username` turns auth off. `/aliases.bin` is not touched unless the file contains `group_id_aliases`.

### Validation (in `Settings::validate()`)

Called by `patch()`. Returns the first error as a string, or empty on success. The per-field checks are in `validateFields()`, which `POST /settings` and restore (`validateReplacement()`) and `load()` (`patchValidFields()`) also use. Every error from it must start with `<key>:`, because `patchValidFields()` and the web UI rely on that.

- **String lengths**: admin_username≤32, admin_password≤64, mqtt_server≤128, mqtt_username≤64, mqtt_password≤128, hostname 1-63, wifi_ssid≤32, wifi_password≤64 (a raw 64-hex-digit PSK is valid and is what `WiFi.psk()` can return), IP fields≤15
- **Enums**: radio_interface_type (nRF24, LT8900), wifi_mode (b, g, n), rf24_power_level (MIN, LOW, HIGH, MAX), rf24_listen_channel (LOW, MID, HIGH), led_mode_* (Off, Slow toggle, Fast toggle, Slow blip, Fast blip, Flicker, On)
- **Ranges**: ce_pin/csn_pin/reset_pin 0-39, led_pin -39 to 39, packet_repeats 1-1000, listen_repeats 0-255, auto_restart_period 0-71582 (minutes), state_flush_interval 0 or 100-3600000 (ms), default_transition_period 100-65535
- **Cross-field**: wifi_ssid_secondary requires wifi_ssid to be set. Checked for PUT, POST and restore (the last two need both in the file), but not when loading `/config.json`
- **Arrays**: rf24_channels 1-3 elements from (LOW, MID, HIGH), device_ids max 256, gateway_configs max 64 with [device_id, port(1-65535), protocol(5|6)], group_state_fields max 16 valid field names, group_id_aliases values are [device_type, device_id, group_id(0-8)]

### Backup/Restore

`GET /backup` → `BackupManager::createBackup()` → serializes `{"settings":{...},"aliases":{...}}` from live memory, with every password in plaintext so that a restore is complete. The `"***"` redaction in `GET /settings` is display hygiene, not access control: with admin auth disabled, anyone on the network can read the backup (and could also redirect MQTT or upload firmware). Set admin credentials to protect it.

`POST /backup` → `BackupManager::restoreBackup()` → merges aliases into the settings JSON → `validateReplacement()` → `replaceAndSave()` → the settings-saved handler runs (`applySettings()`, restart if WiFi settings changed). A backup edited to carry `"***"` for a password keeps that password from the hub it is restored onto. A backup that is rejected or cannot be saved changes nothing.

## Remote Types

| Enum | Value | String | Config | Formatter | Groups | Capabilities |
|------|-------|--------|--------|-----------|--------|-------------|
| `REMOTE_TYPE_RGBW` | 0 | `"rgbw"` | FUT096Config | `RgbwPacketFormatter` | 4 | RGB, brightness |
| `REMOTE_TYPE_CCT` | 1 | `"cct"` | FUT007Config | `CctPacketFormatter` | 4 | Color temp, brightness (increment only) |
| `REMOTE_TYPE_RGB_CCT` | 2 | `"rgb_cct"` | FUT092Config | `RgbCctPacketFormatter` | 4 | RGB, color temp, brightness, saturation |
| `REMOTE_TYPE_RGB` | 3 | `"rgb"` | FUT098Config | `RgbPacketFormatter` | 0 | RGB, brightness (increment only) |
| `REMOTE_TYPE_FUT089` | 4 | `"fut089"` | FUT089Config | `FUT089PacketFormatter` | 8 | RGB, color temp, brightness, saturation (8-group) |
| `REMOTE_TYPE_FUT091` | 5 | `"fut091"` | FUT091Config | `FUT091PacketFormatter` | 4 | Color temp (v2) |
| `REMOTE_TYPE_FUT020` | 6 | `"fut020"` | FUT020Config | `FUT020PacketFormatter` | 0 | RGB, brightness (increment only) |

The V2 protocol types rgb_cct, fut089 and fut091 extend `V2PacketFormatter`. fut020 does not: `FUT020PacketFormatter` extends `FUT02xPacketFormatter`, which extends `PacketFormatter` directly. The enum order matches `ALL_REMOTES[]` array indexing — do not reorder.

### Radio Configs

5 radio configs in `MiLightRadioConfig::ALL_CONFIGS[]`, each with syncwords, 3 channels, packet length. Remote types share radio configs (e.g., rgb_cct, fut089, and fut091 all use config index 2).

## State Management

### GroupState

Bit-packed into 2 `uint32_t` (8 bytes persistent) + 1 `uint16_t` transient scratchpad. Fields: state(1b), brightness(7b), hue(8b), saturation(7b), mode(4b), bulbMode(3b), kelvin(7b), plus per-field `isSet` bits and dirty/mqttDirty flags.

`BulbMode` enum: `BULB_MODE_WHITE`, `BULB_MODE_COLOR`, `BULB_MODE_SCENE`, `BULB_MODE_NIGHT`.

Scratchpad tracks increment-only fields (CCT brightness/kelvin) that lack absolute values.

### GroupStateStore

Facade over `GroupStateCache` (LRU, `LinkedList`, max 100 entries) and `GroupStatePersistence` (file-per-group on LittleFS, write-then-rename, not strictly atomic).

- `limitedFlush()` — called every `loop()`. If `stateFlushInterval` (default 10s) has elapsed since the last write, persists the first dirty entry, searching from the most recently used. At most one write per call
- `flushAll()` — persists every dirty entry, ignoring the interval, with a `yield()` between writes. Called before the store is deleted in `applySettings()` and before planned restarts (`POST /system`, auto restart, WiFi settings change, portal timeout, low heap if the largest free block is at least 2 KB), and when an OTA upload starts
- On cache eviction, dirty state is persisted before removal
- **Group 0** (all-group broadcast): `get()` has no special case for it. On a cache miss any group, including 0, is loaded from persistence over `GroupState::defaultState()` and cached; `get()` returns NULL only for an unknown remote type. Setting group 0 also patches groups 1-N.

### Dirty Flags

Two independent flags: `dirty` (needs filesystem flush) and `mqttDirty` (needs MQTT publish). Cleared independently by `GroupStateStore` (`flush()`, `flushAll()`) and `BulbStateUpdater`.

## Files on Device (LittleFS)

| Path | Content | Written by |
|------|---------|-----------|
| `/config.json` | All settings as JSON (plaintext passwords) | `Settings::save()` |
| `/config.json.bak` | Copy of `/config.json` for `Settings::loadAtBoot()` (plaintext passwords) | `Settings::save()`, `Settings::loadAtBoot()` |
| `/aliases.bin` | Binary-encoded group aliases | `Settings::save()` |
| `/backup.json` | Temporary, during both backup download and restore (plaintext passwords); removed afterwards | `MiLightHttpServer` |
| `/config.json.upload`, `/aliases.bin.upload` | Temporary, during an upload (the first may hold plaintext passwords) | `MiLightHttpServer` |
| `/group_states/<compactId_hex>` | Binary GroupState (8 bytes) | `GroupStatePersistence` |

ESP32 requires `mkdir()` before creating files in subdirectories. Settings, aliases and group-state writes go to a temp file that is then renamed into place. Uploads go to a temporary file and are used only when complete.

## Main Loop Lifecycle

### Globals (in `main.cpp`)

All major objects are raw pointers, heap-allocated, owned by `main.cpp`: `settings` (stack), `milightClient`, `radios`, `packetSender`, `stateStore`, `httpServer`, `mqttClient`, `bulbStateUpdater`, `discoveryServer`, `udpServers`, `ledStatus`, `telnet`, `transitions` (stack).

### Startup Sequence

1. `setup()`: mount LittleFS → `Settings::loadAtBoot()` → `ESPMH_SETUP_WIFI()` (compile-time credentials if defined) → `applySettings()`
2. WiFi connect: try primary SSID → try secondary SSID → retry loop or fall through to WiFiManager captive portal (SSID: `ESP<id>`, password: `milightHub`, 180s timeout, then restart). The portal is non-blocking: `setup()` returns and `loop()` drives it through `wifiManager->process()`, so a wrong password leaves the portal open. While WiFiManager tries submitted credentials, `process()` blocks (up to 5 attempts × 20 s), and the LED and the portal page are frozen for that time
3. On the first connection, `onWifiConnected()` runs once, from `setup()` or from `loop()` when the portal connects later. A network joined through WiFiManager is written back to settings: a configured SSID joined with a different password gets its password updated; any other network is saved as the primary (`wifi_ssid`/`wifi_password`; the secondary is kept) → `postConnectSetup()`
4. `postConnectSetup()`: mDNS, SSDP, create `MiLightHttpServer`, register callbacks, start telnet on port 23, init UDP servers

### `applySettings()` — Destroy and Recreate

Called on startup and after every settings save over HTTP (`PUT /settings`, `POST /settings`, `POST /backup`, and the alias endpoints, which also save settings). It first resets `discoveryPacer`, and calls `stateStore->flushAll()` before deleting the store. Deletes and recreates: `milightClient`, `mqttClient`, `bulbStateUpdater`, `stateStore`, `packetSender`, `radios`. The HTTP server is always given the new `bulbStateUpdater`, which is null when MQTT is disabled. Re-subscribes MQTT, re-inits UDP servers, updates WiFi hostname and PHY mode. If WiFi settings changed, the HTTP settings-saved handler sets `wifiRestartPending`, and `loop()` flushes state and restarts about a second later, so the HTTP response is sent first.

### `loop()` Order

1. `ledStatus->handle()`
2. Auto-restart check (if configured, based on `millis()`), then the pending WiFi settings restart
3. WiFiManager process (if in portal mode)
4. If connected: on each new connection the LED returns to `led_mode_operating` and the failover state is set from the joined SSID. Then `httpServer->handleClient()` → `mqttClient->handleClient()` → `bulbStateUpdater->loop()` → `handleDiscovery()` → UDP servers → discovery server → `handleListen()` (radio RX) → mDNS update → `stateStore->limitedFlush()` → `packetSender->loop()` → `transitions.loop()` → `telnet.loop()`
5. If disconnected: the LED shows `led_mode_wifi_failed`; retry current SSID 3 times (5s apart), then failover to other SSID, alternating
6. Heap check every 60s: warning at <8KB, forced restart at <4KB (state is flushed first if the largest free block is at least 2 KB)

## Key Constraints

- **Memory**: ESP8266 has 80KB RAM, ~4KB stack. No VLAs with user-controlled sizes. Use `const char*` over `String` in hot paths. `MQTT_MAX_PACKET_SIZE=768`.
- **ArduinoJson v7**: elastic `JsonDocument`. RichHttpServer still uses deprecated v6 API — suppressed with `-Wno-deprecated-declarations` on ESP32.
- **Filesystem**: LittleFS on both platforms. ESP32 needs `mkdir()` for subdirs. Settings, aliases and group-state writes use write-then-rename; uploads go to a temporary file and are used only when complete.
- **MQTT**: PubSubClient with 5s socket timeout. Connection attempt throttled to every 5s. Client ID: `milight-hub-<ESP_ID>`.
- **WiFi**: dual-SSID failover (primary → secondary → retry or portal). Reconnect has no backoff: `loop()` retries on a fixed 5 s interval (three `WiFi.reconnect()` calls, then the other SSID). WiFi settings changes trigger full restart.
- **Radio**: one-way — no ACK from bulbs. Packet repeats configurable (default 50). Throttling reduces repeats when sending rapidly. `handleListen()` skipped while `packetSender->isSending()`.
- **Heap monitoring**: warning at <8KB, restart at <4KB (checked every 60s in `loop()`).

## Common Pitfalls

1. **Web UI must be rebuilt into firmware**: changing `web/src/` requires `npm run build` to regenerate `dist/*.gz.h` headers. The `.build_web.py` pre-build script does this automatically on `pio run`, but only if `npm` is on the PATH; if the web build fails it prints a warning and the firmware ships the previously committed headers.

2. **Password redaction round-trip**: `GET /settings` returns `"***"` for passwords (`GET /backup` does not redact). `PUT /settings` with `"***"` values are ignored (not saved). For `POST /settings` and `POST /backup`, `replaceAndSave()` copies the four current passwords into the new settings before applying the document. If you change the redaction logic in `serveSettings()`, keep that copy and the `"***"` skip in `applyFields()` in sync. The web UI maps `"***"` to an empty field and sends a password only if the user typed a new one or pressed Remove (`web/lib/settings-form.ts`), so keep that in sync too. In `load()`, never replace `resetPreservingPasswords()` with `settings = Settings()`.

3. **Remote type enum ordering**: `MiLightRemoteType` enum values are array indices into `MiLightRemoteConfig::ALL_REMOTES[]`. Adding a new type must go at the end with the next sequential value.

4. **Settings patch validates before applying**: `Settings::patch()` calls `validate()` first. If you add a new setting field, add it to `applyFields()` and `serialize()`, and to `validateFields()` if it has constraints, with a bad value in `BAD_FIELDS` in `test/test_native_settings/test_settings.cpp`. Validation errors must start with `<key>:`. Add the field to `docs/openapi.yaml` too.

5. **Aliases stored separately**: `groupIdAliases` are in memory as part of `Settings`, but persisted to `/aliases.bin` (binary), not inside `/config.json`. Backup/restore merges them into JSON for portability.

6. **`applySettings()` destroys everything**: after any settings change via HTTP (`PUT /settings`, `POST /settings`, backup restore, alias create/update/delete), all radio/MQTT/state objects are deleted and recreated. In-flight packets are lost. This is by design.

7. **Group 0 semantics**: group 0 means "all groups". Commands to group 0 are broadcast. State for group 0 is tracked but also patches groups 1-N. MQTT state is published for group 0 and for every group that changed.

8. **Platform `#ifdef` differences**: CSN default pin (15 on ESP8266, 5 on ESP32), WiFi hostname API (`WiFi.hostname()` vs `WiFi.setHostname()`), WiFi PHY mode API, SSDP library, mDNS update call. Check both paths when modifying platform-dependent code.

9. **`DiscoveryPacer`**: HA discovery messages are paced 1-per-loop-iteration to avoid overwhelming MQTT. Don't batch-publish discovery configs. The class is in `lib/MQTT/DiscoveryPacer.h`. It must not hold map iterators between steps, because the alias maps can change.

10. **WebSocket port 81**: separate from HTTP (80). Broadcasts state updates as compact JSON. No authentication on WebSocket.

## Remote Debugging

`telnet <device-ip> 23` — live log streaming. Commands: `heap`, `status`, `uptime`, `sync` (force MQTT republish), `help`. All `DebugSerial.print*` output mirrors to both Serial (9600 baud) and telnet. Zero overhead when no client connected.
