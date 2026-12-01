# MellowESP

> Mellow but on ESP and with HomeKit

HomeKit RGB strip controller for a S2 Mini esp32-S2 built on HomeSpan.


## Wiring

- strip data to GPIO 16
- strip 5V and ground to its own supply. an external power supply is required
- 178 pixels, GRB, change `LED_COUNT` and `LED_PIN` in `MellowESP.ino`

## Setup

1. `cp secrets.example.h secrets.h` and fill in wifi and an 8 digit pairing code.
2. put the board in download mode: hold `0`, tap `RST`, release `0`.
3. `make upload`, then tap `RST`.
4. open http://mellow.local/ and scan the QR code with the Home app.

## HTTP

- `GET /` setup page with pairing QR code and current state
- `GET /led/R/G/B` solid colour, 0-255 each; `/led/0/0/0` turns it off
- `GET /rainbow` toggles rainbow mode

HomeKit itself listens on port 1201.

## Development

- `make test` host tests for the colour and animation logic in `MellowCore.h`
- `make build` compile with arduino-cli, needs the esp32 core, HomeSpan and QRCodeGenerator libraries

The board button GPIO 0 is the HomeSpan control button, the on-board LED GPIO 15 shows HomeSpan status.
