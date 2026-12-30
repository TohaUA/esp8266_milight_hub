# esp8266_milight_hub [![Build](https://github.com/TohaUA/esp8266_milight_hub/actions/workflows/build.yaml/badge.svg)](https://github.com/TohaUA/esp8266_milight_hub/actions/workflows/build.yaml) [![License][shield-license]][info-license]

This is a fork of [sidoh/esp8266_milight_hub](https://github.com/sidoh/esp8266_milight_hub) — a replacement for a Milight/LimitlessLED WiFi gateway hosted on an ESP8266/ESP32. Leverages [Henryk Plötz's awesome reverse-engineering work](https://hackaday.io/project/5888-reverse-engineering-the-milight-on-air-protocol).

[Milight bulbs](https://en.wikipedia.org/wiki/MiLight) are cheap smart bulbs that are controllable with an undocumented 2.4 GHz protocol. In order to control them, you either need a remote, which allows you to control them directly, or a WiFi gateway, which allows you to control them with a mobile app or a [UDP protocol](https://github.com/Fantasmos/LimitlessLED-DevAPI).

This project is a replacement for the wifi gateway.

## Features

* Fully-featured Web UI (React 18 + TypeScript + Tailwind)
* MQTT support with HomeAssistant auto-discovery
* MQTT state sync on reconnect (`POST /mqtt/sync`)
* UDP gateway (v5/v6 protocol emulation)
* REST API ([documentation](https://tohaua.github.io/esp8266_milight_hub/branches/latest/), [OpenAPI spec](docs/openapi.yaml))
* Server-side tracking of device state
* Passive listening for intercepted packets from other Milight devices
* Full ESP32 support
* Telnet debug console (port 23) with live log streaming
* Two WiFi networks with automatic failover
* Backup and restore of settings and aliases
* Settings and state are written to a temporary file first, which limits damage from a power loss
* Heap monitoring with auto-restart safety valve

## Quick Start

### What you'll need

1. An ESP8266 or ESP32. I used a NodeMCU.
2. A NRF24L01+ module (~$3 on ebay). Alternatively, you can use a LT8900.
3. Some way to connect the two (7 female/female dupont cables is probably easiest).

### Wiring Guide

This project technically supports both NRF24L01 and LT8900 radios, but I recommend using an NRF24.  Both modules are SPI devices and should be connected to the standard SPI pins on the ESP8266. See the below diagram for pin connections.

##### NRF24L01+

[This guide](https://www.mysensors.org/build/connect_radio#nrf24l01+-&-esp8266) details how to connect an NRF24 to an ESP8266. By default GPIO 4 for CE and GPIO 15 for CSN are used, but these can be configured later in the Web UI under Settings -> Hardware.

<img src="https://user-images.githubusercontent.com/40266/47967518-67556f00-e05e-11e8-857d-1173a9da955c.png" align="left" width="32%" />
<img src="https://user-images.githubusercontent.com/40266/47967520-691f3280-e05e-11e8-838a-83706df2edb0.png" align="left" width="22%" />

_Image source: [MySensors.org](https://mysensors.org)_

NodeMCU (Esp8266) | Esp32        | Radio | Color
--------- |--------------|----| --
GND | GND          | GND | Black        
3V3 | 3V3          | VCC | Red    
D2 (GPIO4) | D4 (GPIO4)   | CE | Orange 
D8 (GPIO15) | D5 (GPIO5)   | CSN/CS | Yellow 
D5 (GPIO14) | D18 (GPIO18) | SCK | Green 
D7 (GPIO13) | D23 (GPIO23) | MOSI | Blue  
D6 (GPIO12) | D19 (GPIO19) | MISO | Violet 


##### LT8900

Connect the SPI pins (SCK, MOSI, MISO) to the SPI pins of the ESP. Connect PKT to the pin set as `ce_pin` (GPIO 4 by default) and CSN to the pin set as `csn_pin` (GPIO 15 on ESP8266, GPIO 5 on ESP32). To let the hub reset the module, connect RST to a free GPIO and set `reset_pin` to it. With the default of 0 the hub does not drive a reset pin, so tie RST to 3.3 V instead.

### Install firmware

#### ESP8266

If you have [PlatformIO](http://platformio.org/) set up, you can compile from source and upload with:

```
platformio run -e d1_mini --target upload
```

(make sure to substitute `d1_mini` with the board that you're using.)

Alternatively, you can download a pre-compiled firmware image from the [releases](https://github.com/TohaUA/esp8266_milight_hub/releases). This can be used with [`esptool.py`](https://github.com/espressif/esptool):

```
esptool.py write_flash 0x0 <firmware_file.bin>
```

#### ESP32

The first flash must write the bootloader and the partition table as well as the firmware. The [releases](https://github.com/TohaUA/esp8266_milight_hub/releases) contain only the firmware, so do the first flash with [PlatformIO](http://platformio.org/):

```
platformio run -e esp32 --target upload
```

After that, update from the web UI (Settings -> System), or write a release image with `esptool.py`:

```
# >>> FOR ESP32 ONLY, AFTER THE FIRST FLASH <<<
esptool.py write_flash 0x10000 <firmware_file.bin>
```

Do not write the firmware to `0x1000`, as earlier versions of this page said: that is where the bootloader lives. If you did, repeat the PlatformIO upload.

The ESP32 has two firmware slots and updates from the web UI alternate between them, while the command above always writes the first. If the hub still runs the old version afterwards, use the web UI or PlatformIO instead.

#### Upgrading from 1.x

Version 2.0 changed the filesystem from SPIFFS to LittleFS. On its first boot it cannot read the old one and formats it, so **all settings, aliases and saved light states are lost**. A backup file made by 1.x or 2.0.0 cannot be restored on current versions either. Before upgrading, save the output of `/settings` and `/aliases` for reference (they may contain passwords), then enter the values again. Bulbs stay paired: reuse the same device and group IDs.

### Configure WiFi

This project uses [WiFiManager](https://github.com/tzapu/WiFiManager) to avoid the need to hardcode AP credentials in the firmware.

When the ESP powers on, you should be able to see a network named "ESPXXXXX", with XXXXX being an identifier for your ESP. Connect to this AP and a window should pop up prompting you to enter WiFi credentials.  If your board has a built-in LED (or you wire up an LED), it will [flash to indicate the status](#led-status).

The network password is "**milightHub**".

If nobody finishes the setup within three minutes, the hub restarts and tries again.

#### Two networks and failover

The network you join this way is saved in the settings. Under Settings -> Network you can change it and add a second one.

* **At boot** the hub tries the primary network, then the secondary, for 20 seconds each. If both fail it opens the setup network again. Before that it may retry the network stored by the WiFi chip for up to another 100 seconds, so allow two to three minutes. Set "Portal on Fail" (`wifi_portal_on_fail`) to Disabled to make it keep retrying the saved networks instead.
* **When the connection drops** it retries the current network three times, five seconds apart, then switches to the other one, and keeps alternating.
* Changing a network name, password, static IP setting, DNS server or "Portal on Fail" restarts the hub. Changing the hostname or WiFi mode does not.

#### Get IP Address

Both mDNS and SSDP are supported.

* OS X - you should be able to navigate to http://milight-hub.local.
* Windows - you should see a device called "ESP8266 MiLight Gateway" show up in your network explorer.
* The mDNS name is always `milight-hub.local`. Changing the `hostname` setting does not change it.
* Linux users can install [avahi](http://www.avahi.org/) (`sudo apt-get install avahi-daemon` on Ubuntu), and should then be able to navigate to http://milight-hub.local.

### Use it!

The default hostname is `milight-hub`. If your network supports local DNS, you can navigate to `http://milight-hub` (you may also want to try `http://milight-hub.local` if your client supports mDNS).

The UI should look like this:

![Web UI](https://github.com/user-attachments/assets/95fc6faa-eb08-48bd-a0ea-caff15bd4857)

Add devices using the "+" button. Use the "Sniffer" tab to intercept packets from existing remotes or milight devices if you wish to spoof their device IDs.

See [how to pair a bulb](docs/troubleshooting.md#pairing-a-bulb).

### (Optional) HomeAssistant

Set up HomeAssistant discovery by configuring an MQTT connection with the same broker your HomeAssistant instance is using. If all goes well, lights you create should automatically be discovered by HomeAssistant.

## Supported remotes

The following remotes can be emulated:

Support has been added for the following bulb types:

Model #|Name|Compatible Bulbs
-------|-----------|----------------
|FUT096|RGB/W|<ol><li>FUT014</li><li>FUT016</li><li>FUT103</li>|
|FUT005<br/>FUT006<br/>FUT007</li></ol>|CCT|<ol><li>FUT011</li><li>FUT017</li><li>FUT019</li></ol>|
|FUT098|RGB|Most RGB LED Strip Controlers|
|FUT020|RGB|Some other RGB LED strip controllers|
|FUT092|RGB/CCT|<ol><li>FUT012</li><li>FUT013</li><li>FUT014</li><li>FUT015</li><li>FUT103</li><li>FUT104</li><li>FUT105</li><li>Many RGB/CCT LED Strip Controllers</li></ol>|
|FUT091|CCT v2|Most newer dual white bulbs and controllers|
|FUT089|8-zone RGB/CCT|Most newer rgb + dual white bulbs and controllers|
|B05|4-zone RGB/CCT|?|

Other remotes or bulbs, but have not been tested.

If it does not work as expected see [Troubleshooting](docs/troubleshooting.md).

## Device Aliases

You can configure aliases or labels for a given _(Device Type, Device ID, Group ID)_ tuple.  For example, you might want to call the RGB+CCT remote with the ID `0x1111` and the Group ID `1` to be called `living_room`.  Aliases are useful in a couple of different ways:

* **In the UI**: These show up as named devices in the UI.
* **In the REST API**: standard CRUD verbs (`GET`, `PUT`, and `DELETE`) allow you to interact with aliases via the `/gateways/:device_alias` route.
* **MQTT**: you can configure topics to listen for commands and publish updates/state using aliases rather than IDs.
* **HomeAssistant**: if you've configured MQTT discovery, aliases that you configure will automatically be discovered by HomeAssistant.

## REST API

Read the [API documentation](https://tohaua.github.io/esp8266_milight_hub/branches/latest/) for the latest release. It is generated from the [OpenAPI spec](docs/openapi.yaml), which describes every setting. The copy in this repository may be newer than the published page.

## Backup and Restore

Settings -> System downloads and restores a backup of all settings and aliases. It does not include light states. The same is available from the command line:

```bash
curl -f -o backup.json http://<device-ip>/backup
curl -f -F "file=@backup.json" http://<device-ip>/backup
```

If you have set an admin login, add `-u <username>` to each command; curl then asks for the password. The same applies to every other `curl` command on this page.

The file contains your WiFi, MQTT and admin passwords in plain text, so keep it private. Restoring replaces all settings, and restarts the hub if the WiFi settings differ. A backup with an invalid setting is rejected and changes nothing.

## Security

The hub is meant for a network you trust.

* No login is required until you set both `admin_username` and `admin_password` (Settings -> Network). Until then, anyone on the network can control the hub, install firmware, and download every password through `/backup`.
* The login covers the web UI and the REST API only. The telnet console (port 23), the WebSocket (port 81) and the UDP gateways never ask for one.
* Traffic is not encrypted.

## MQTT

To configure your ESP to integrate with MQTT, fill out the following settings:

1. `mqtt_server`- IP or hostname should work. Specify a port with standard syntax (e.g., "mymqttbroker.com:1884").
1. (if necessary) `mqtt_username` and `mqtt_password`
1. (optional) topic patterns. These control which topics the device subscribes to for commands and publishes updates to. The command, state and client status topics come pre-configured with suitable values, but you can customize them if you'd like. `mqtt_update_topic_pattern` is empty by default, so delta updates are not published until you set it.

### MQTT State Sync

If MQTT state becomes out of sync with the hub (e.g., after broker restart), you can republish the state of every light the hub has in memory (up to 100). Those are the lights that were controlled, by the hub or a remote, or displayed since the hub last started or had its settings saved. Opening the web UI dashboard loads all lights that have an alias.

```bash
curl -X POST http://<device-ip>/mqtt/sync
```

The same sync runs automatically on every MQTT reconnection.

### Topics

There are a few different types of topics used by the light hub. In most cases, the topics are similar to API routes -- they contain the device identifiers in the topic.

A pattern of the form:

```
milight/commands/:device_id/:device_type/:group_id
```

Will cause the ESP to subscribe to the topic `milight/commands/+/+/+` and interpret the third, fourth, and fifth tokens as `:device_id`, `:device_type`, and `:group_id`, respectively.

Likewise, a pattern of the form:

```
milight/state/:device_id/:device_type/:group_id
```

will cause the ESP to publish state updates to the topic (for example) 

```
milight/state/0x1234/rgb_cct/1
```

Here's a brief description of supported topics:

1. `mqtt_topic_pattern` - controls the topic that the ESP subscribes to for commands. See the above example.
1. `mqtt_update_topic_pattern` - controls the topic that the ESP publishes delta updates to. These are a fairly direct translation of the raw RF packets submitted by milight control devices. They might look something like `{"state":"ON"}`.
1. `mqtt_state_topic_pattern` - controls the topic that the ESP publishes full state updates to. These are JSON objects that contain the entirety of the current state for a given device. The hub tracks state internally and applies updates as they come in.
1. `mqtt_client_status_topic` - nothing fancy for this one! It controls the topic that the ESP publishes client status updates to (in MQTT lingo, this is where birth and LWT messages are sent). 

### Customize state fields

If you're integrating with a platform that expects specific fields in the state update topic, you can customize which fields are included in the state updates published by the hub. The default is designed to be compatible with HomeAssistant!

There's a fair amount of duplication in the available fields (for example, `computed_color`, `oh_color`, `hex_color` all control the `color` field in state updates). Sorry this is confusing!

## UDP Gateways

If for whatever reason you wish to integrate with this hub using the UDP protocol used by the official Milight gateways, you can do that! 

1. In the Web UI, navigate to Settings -> UDP
1. Add a gateway with the "+" button.
1. Configure the remote ID you want to associate with this gateway. If you're wanting to mimic an existing gateway, use the "Sniffer" tab while the existing gateway is sending commands to snag its ID.
1. Choose a UDP port for the gateway -- it shouldn't matter, maybe choose something in the 5000 range.
1. Choose v5 or v6 based on your integration requirements.
1. Press "Save Changes".

The UDP protocol is documented [in this handy github archive](https://github.com/BKrajancic/LimitlessLED-DevAPI/). Version 6 has support for the newer RGB+CCT bulbs and also includes response packets, which can theoretically improve reliability. Version 5 has much smaller packets and is probably lower latency.

## Transitions

Transitions between two given states are supported.  Depending on how transition commands are being issued, the duration and smoothness of the transition are both configurable.  There are a few ways to use transitions:

#### `transition` field when issuing commands

When you issue a command to a bulb either via REST or MQTT, you can include a `transition` field.  The value of this field specifies the duration of the transition, in seconds (non-integer values are supported).

For example, the command:

```json
{"brightness":255,"transition":60}
```

will transition from whatever the current brightness is to `brightness=255` over 60 seconds.

#### Notes on transitions

* espMH's transitions should work seamlessly with [HomeAssistant's transition functionality](https://www.home-assistant.io/components/light/).
* You can issue commands specifying transitions between many fields at once.  For example:
  ```json
  {"brightness":255,"kelvin":0,"transition":10.5}
  ```
  will transition from current values for brightness and kelvin to the specified values -- 255 and 0 respectively -- over 10.5 seconds.
* Color transitions are supported.  Under the hood, this is treated as a transition between current values for r, g, and b to the r, g, b values for the specified color.  Because milight uses hue-sat colors, this might not behave exactly as you'd expect for all colors.
* You can transition to a given `status` or `state`.  For example,
  ```json
  {"status":"ON","transition":10}
  ```
  will turn the bulb on, immediately set the brightness to 0, and then transition to brightness=255 over 10 seconds.  If you specify a brightness value, the transition will stop there instead of 255.  If the hub already considers the bulb on, this command does nothing; specify a brightness to start a transition in that case.
* `mode`, `effect`, `command` and `commands` can't be transitioned.  If they are sent together with `transition`, they are applied immediately, and the other fields are transitioned as usual.  The transitioned fields are sent later, so they win if they conflict: `{"hue":100,"mode":3,"transition":5}` ends in color mode.
* `transition` is ignored if the command selects `night_mode` (through `effect`, `command` or `commands`), because later brightness or color updates would end night mode.

## Telnet Debug Console

A telnet server runs on port 23. Most firmware log output is streamed to connected telnet clients in real time. Boot and WiFi setup messages and firmware update errors appear only on the serial port (9600 baud). Interactive commands are available:

```bash
telnet <device-ip> 23
```

| Command | Description |
|---------|-------------|
| `heap` | Show free heap memory |
| `status` | Show full device status JSON |
| `uptime` | Show uptime in milliseconds |
| `sync` | Trigger MQTT state sync |
| `help` | List available commands |

## LED Status

Some ESP boards have a built-in LED, on pin #2.  This LED will flash to indicate the current status of the hub:

* Connecting to WiFi at boot, or waiting for setup: fast flashing, about five times per second.  See [Configure WiFi](#configure-wifi).
* Running: a short blip every 1.5 seconds.
* WiFi connection lost: the LED stays on until the hub reconnects (`led_mode_wifi_failed`).
* Packets sending/receiving: three rapid flashes.
* WiFi setup timed out: the LED stays on for ten seconds (`led_mode_wifi_failed`), then the hub restarts.

You can change each of these under Settings -> Hardware: "LED Mode: WiFi in Config Mode" (`led_mode_wifi_config`), "LED Mode: Idle" (`led_mode_operating`), "LED Mode: Packet Sent/Received" (`led_mode_packet`) and "LED Mode: WiFi Connection Failed" (`led_mode_wifi_failed`). The choices are:

| Mode | Pattern |
|------|---------|
| `Off` | Off |
| `Slow toggle` | 1 s on, 1 s off |
| `Fast toggle` | 0.1 s on, 0.1 s off |
| `Slow blip` | short blip every 1.5 s |
| `Fast blip` | short blip three times per second |
| `Flicker` | very fast flicker |
| `On` | On |

You can configure the LED pin from the web console.  Note that pin means the GPIO number, not the D number ... for example, D1 is actually GPIO5 and therefore its pin 5.  If you specify the pin as a negative number, it will invert the LED signal (the built-in LED on pin 2 (D4) is inverted, so the default is -2).

## Development

This project is developed and built using [PlatformIO](https://platformio.org/).

The Web UI is [documented here](./web/README.md). Architecture documentation is available in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

#### Running tests

Native unit tests run on your computer, without a board. See [test/native_shims/README.md](test/native_shims/README.md) for what they cover:

```
pio test -e native
```

On-board unit tests are available using PlatformIO. Tests are in `test/test_embedded/` and run on actual hardware:

```
pio test -e nodemcuv2 --upload-port <serial-port> --test-port <serial-port>
```

#### Running integration tests

A remote integration test suite built using rspec is available under [`./test/remote`](test/remote).

## Acknowledgements

This is a fork of [sidoh/esp8266_milight_hub](https://github.com/sidoh/esp8266_milight_hub). Original project by [@sidoh](https://github.com/sidoh).

* @WoodsterDK added support for LT8900 radios.
* @cmidgley contributed many substantial features to the 1.7 release.

[info-license]:   https://github.com/TohaUA/esp8266_milight_hub/blob/main/LICENSE
[shield-license]: https://img.shields.io/badge/license-MIT-blue.svg
