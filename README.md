## ESP-03 (esp8266) Serial host

This project was based on [ESP8266-WiFi-UART-Bridge](https://github.com/roboremo/ESP8266-WiFi-UART-Bridge). But I had to rewrite it some to work fully so I did not fork it. Hope no one will mind.

I bought a [Single Board Relay Computer](https://www.tindie.com/products/jhallen/single-board-relay-computer/) and managed to put it together. Way faster than I imagined actually. It was pretty easy to order all the parts and I only had a couple minor problems that was easy to fix (one small solder mistake + CFLAG relay that could not hold, easy fix just swap with other relay not needing to hold).

The SBRC also has a serial interface, but I didn't want to hook it up to my computer (macbook) with dongles etc, and I had a couple ESP-03 I bought long ago but never used. So, quick solder up and program as a simple accespoint with a 9600 baud serial host. I did not use any level shifter as it seems the esp8266 has been designed to work with 5v (not on VCC!) See [Is ESP8266 I/O really 5V tolerant?](https://www.ba0sh1.com/blog/2016/08/03/is-esp8266-io-really-5v-tolerant/)

![](assets/pic_side.jpg)

![](assets/pic_top.jpg)

## Flashing

The ESP-03 has no USB, so it is flashed over its serial pins. Disconnect it from the relay
computer first (both the serial and the power wires), so the SBC doesn't fight the programmer
on the ESP RX line. The board's own 3.3V regulator is fed 5V by the programmer.

### Using an Arduino Uno as the USB-serial adapter

Jumper the Uno's **RESET to GND**. This holds the Uno's ATmega328 in reset so its USB chip
talks straight to pins 0/1. Because of that, TX and RX are wired *straight*, not crossed:

| Arduino Uno | ESP board |
|---|---|
| RESET | Uno GND (jumper on the Uno) |
| 5V | regulator input (where the red wire goes) |
| GND | GND |
| pin 0 (RX) | ESP **RX** |
| pin 1 (TX) | ESP **TX** |

(With a regular USB-serial adapter use the same power/GND wiring but cross the data lines:
adapter TX → ESP RX, ESP TX → adapter RX.)

1. Close the **PROG** link (GPIO0 → GND), then plug the Uno into USB. The ESP boots into flash mode.
2. Find the port: `ls /dev/cu.*` (genuine Uno: `cu.usbmodem…`, clones: `cu.usbserial…` / `cu.wchusbserial…`).
3. Erase old settings and flash:
   ```
   pio run -t erase  --upload-port /dev/cu.usbmodemXXXX
   pio run -t upload --upload-port /dev/cu.usbmodemXXXX
   ```
   If the upload can't connect after the erase, replug USB (PROG still closed) and retry.
4. Open the PROG link and power-cycle. Do the WiFi setup below while still powered from the Uno,
   then reconnect the wires to the relay computer.

Troubleshooting: no connection → swap pins 0/1, check PROG was closed at power-up, and that the
SBC is disconnected. Uploads failing part-way → lower `upload_speed` in `platformio.ini` to 57600.

### Using an Arduino Leonardo

The Leonardo has native USB and no separate USB-serial chip, so the RESET trick doesn't work
(pins 0/1 are not connected to USB). Instead upload the passthrough sketch
[`tools/leonardo-passthrough/leonardo-passthrough.ino`](tools/leonardo-passthrough/leonardo-passthrough.ino)
with the Arduino IDE (board: Arduino Leonardo). It copies bytes between USB and pins 0/1.
Data lines are *crossed*, like a regular adapter, and there is no RESET jumper:

| Arduino Leonardo | ESP board |
|---|---|
| 5V | regulator input (where the red wire goes) |
| GND | GND |
| pin 1 (TX) | ESP **RX** |
| pin 0 (RX) | ESP **TX** |

Then follow the same steps as for the Uno (the port shows up as `cu.usbmodem…`), but use the
`esp03_leonardo` environment for both erase and upload:

```
pio run -e esp03_leonardo -t erase  --upload-port /dev/cu.usbmodemXXXX
pio run -e esp03_leonardo -t upload --upload-port /dev/cu.usbmodemXXXX
```

Why: esptool's default reset toggles DTR and leaves it low, and the Leonardo silently drops
everything it would send back over USB while DTR is low, so esptool never hears the ESP. The
`esp03_leonardo` environment leaves the control lines alone. If a failed attempt leaves the ESP
unresponsive, power-cycle it with PROG still closed and retry.

The sketch also works around an Arduino AVR core bug where a zero-length USB packet from the host
(macOS sends one after transfers that are a multiple of 64 bytes) hangs the CDC receive path.
Tested: flashing a 368KB image through a Leonardo from macOS at 115200.

## WiFi setup (WiFiManager + mDNS)

1. Flash it (see above).
2. First boot: the ESP opens the WiFi network `sbrc-setup` (open, no password) at 192.168.0.1.
   Join it; a captive portal opens (or browse to http://192.168.0.1). Pick your network and enter its password.
3. The ESP saves the credentials, joins your network and is reachable as `sbrc.local:4200`
   (mDNS service `_sbrc._tcp`). The bridge also works on the setup AP at `192.168.0.1:4200`.
4. If the saved network can't be reached at boot, or is lost for 60s, the setup portal reopens.
   If nobody uses the portal for 3 minutes, the ESP reboots and tries the saved network again (it keeps
   doing this until the network is back, e.g. after a power cut where the router boots slowly).
   If the saved network comes back while the portal is open, the portal closes immediately.

Change the names (or set an AP password) with the `build_flags` in `platformio.ini`.

Talk to the relay computer: `nc sbrc.local 4200`

PlatformIO commands:

- `pio run` - process/build project from the current directory

- `pio run --target upload` or `pio run -t upload` - upload firmware to a target

- `pio run --target clean` - clean project (remove compiled files)

- `pio run --help` - additional information


## Wiring

```mermaid
flowchart LR
    subgraph SBC["Relay computer"]
        TTL["TTL serial header<br/>TX · RX · GND"]
        PWR["5V supply"]
    end
    REG["3.3V regulator"]
    subgraph ESP["ESP-03"]
        U["UART RX / TX<br/>9600 8N1"]
        V["3.3V · CH_PD"]
    end
    TTL -- "SBC TX → ESP RX" --> U
    U -- "ESP TX → SBC RX" --> TTL
    PWR --> REG --> V
    ESP -. "WiFi, TCP 4200<br/>sbrc.local" .-> Host["Laptop / nc"]
```

No level shifter: the ESP8266 I/O pins tolerate the 5V serial levels (its VCC must still be 3.3V).

## ESP-03 (512k) top view

![ESP-03 pinout with solder bridges](assets/esp03-pinout.svg)

- **3.3V → CH_PD**: chip enable, always on.
- **GPIO15 → GND**: boot strap for normal boot from flash.
- **GPIO0 → GND (PROG)**: close only while powering up to flash new firmware.
