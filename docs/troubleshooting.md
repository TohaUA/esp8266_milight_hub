# Pairing and troubleshooting

Condensed from the original project's wiki pages on [pairing](https://github.com/sidoh/esp8266_milight_hub/wiki/Pairing-new-bulbs) and [troubleshooting](https://github.com/sidoh/esp8266_milight_hub/wiki/Troubleshooting), which go into more depth.

## Pairing a bulb

Pairing teaches a bulb which address to listen to. An address is a device ID (`0x0000` to `0xFFFF`, your choice) plus a group ID. The bulb never answers, so the hub cannot tell whether pairing worked.

1. Turn the bulb's power off.
2. In the web UI, add a light with the "+" button: pick the remote type, a device ID and a group.
3. Open the new light.
4. Turn the bulb's power on and press **Pair** within about five seconds.
5. The bulb flashes a few times when it has paired.

**Unpair** works the same way: press it right after powering the bulb on.

Group 0 addresses every group of a device ID at once. The form has no button for it: do not press any group button and the light is added with group 0. If you already pressed one, reopen the form, because deselecting it does not bring group 0 back.

To take over bulbs that already obey a remote, open the Sniffer page, press a button on the remote, and add a light with the type, device ID and group it shows.

## The bulb does not react

Work through these in order:

1. **Remote type.** A bulb only understands its own protocol. Check the type against the [supported remotes](../README.md#supported-remotes).
2. **Distance.** Try with the hub right next to the bulb. Radio modules vary a lot in range.
3. **Wiring.** Check it against the [wiring guide](../README.md#wiring-guide), and the CE and CSN pins under Settings -> Hardware. Soldered joints are more reliable than jumper cables.
4. **Radio module.** Poor NRF24L01+ copies are common, and some receive but do not send. A 10 µF capacitor across the module's power pins helps some of them. Otherwise try another module.
5. **Interference.** The ESP and the radio share the 2.4 GHz band. Move the two boards further apart.

The Sniffer page lists packets the hub sends, but that does not prove the radio transmitted them. Only a second hub, or a bulb, can show that.

## The hub is not on the network

- **It opens its own `ESP…` network:** no saved WiFi network could be joined. See [Configure WiFi](../README.md#configure-wifi).
- **`milight-hub.local` does not resolve:** look up the address in your router. The hub's log on the serial port (9600 baud) also prints it.
- **It keeps retrying and never opens its own network:** the setup network opens only at boot, so power-cycle the hub first. If it still does not appear after a few minutes, "Portal on Fail" (`wifi_portal_on_fail`) is disabled. Bring one of the saved networks back, or erase the flash, which deletes all settings, and set the hub up again.

## Reading the log

`telnet <device-ip> 23` streams the log. See [Telnet Debug Console](../README.md#telnet-debug-console).

## Asking for help

[Open an issue](https://github.com/TohaUA/esp8266_milight_hub/issues/new/choose) with the firmware version, board, bulb model, and the output of `/about` and `/settings`. `/settings` hides passwords but not network names or user names. Never attach a `/backup` file: it contains every password.
