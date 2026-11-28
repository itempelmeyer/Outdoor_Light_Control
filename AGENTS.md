# Outdoor Light Control Firmware

## Purpose

This PlatformIO/Arduino firmware runs an ESP8266 NodeMCU connected to a CC1101
433 MHz transceiver. It receives and transmits the outdoor-light remote's RF
protocol, exposes a small HTTP status/control UI, and bridges circuit 1 to Home
Assistant through MQTT.

## Hardware and build target

- PlatformIO environment: `nodemcuv2`
- MCU/framework: ESP8266 with Arduino (despite the project sometimes being
  described informally as ESP32)
- RF module: CC1101 at 433.920 MHz
- Verified USB adapter: Silicon Labs CP210x; discover its current COM port with
  `pio device list` rather than assuming the port is stable
- Build: `pio run -e nodemcuv2`
- Upload: `pio run -e nodemcuv2 -t upload --upload-port <COM_PORT>`
- Serial monitor: `pio device monitor -b 115200 -p <COM_PORT>`

## Network identity

- The device hostname is defined by `Config::HOSTNAME` in `include/config.h`.
- The primary web URL is `http://outdoorlightcontrol.local/`; the DHCP IPv4
  address is diagnostic only and may change.
- The ESP8266 advertises the HTTP service through mDNS. Keep `MDNS.update()` in
  the main processing path, and restart mDNS after Wi-Fi reconnects.
- The MQTT broker is addressed as `homeassistant.local` by default. Local
  hostname resolution depends on mDNS working on the relevant network segment;
  do not replace it with a DHCP IPv4 address unless explicitly troubleshooting.

## Secrets and configuration

- For a fresh checkout, copy `include/secrets.example.h` to `include/secrets.h`
  and replace the placeholders with your Wi-Fi and MQTT credentials.
- `include/secrets.h` is intentionally gitignored. It contains `WIFI_SSID`,
  `WIFI_PASSWORD`, `MQTT_USERNAME`, and `MQTT_PASSWORD`. Legacy MQTT host and
  port definitions there are ignored by the current firmware.
- Non-secret, project-wide settings such as hostnames, MQTT port, RF timing,
  and pin mappings belong in `include/config.h`.
- Never print, commit, or copy secret values into logs, documentation, tests,
  or source files.

## Code map

- `src/main.cpp`: setup and cooperative main loop
- `src/web_server.cpp`: Wi-Fi, mDNS, NTP, HTTP UI, and JSON APIs
- `src/mqtt_client.cpp`: MQTT connection, subscriptions, and state publication
- `src/rx_receiver.cpp` / `src/tx_transmitter.cpp`: CC1101 receive/transmit paths
- `src/rf_protocol.cpp` / `src/rf_state.cpp`: RF decoding and circuit state
- `include/web_page.h`: embedded browser UI

## Change and verification guidance

- Preserve the non-blocking main loop: web, RF receive, MQTT, and mDNS all need
  frequent processing.
- Keep MQTT topics and retained state compatible with the existing Home
  Assistant configuration unless a migration is requested.
- After networking changes, build first, upload to the detected CP210x port,
  then check serial output for Wi-Fi, mDNS, and MQTT connection status.
- Treat RF transmissions as real outdoor-light commands. Do not trigger test
  ON/OFF transmissions unless the user asks for an end-to-end control test.
