# External connections and files

Mappings below come from the [official Tab5 pin map](https://docs.m5stack.com/en/core/Tab5)
and [M5Stack UserDemo](https://github.com/m5stack/M5Tab5-UserDemo).

| Interface | Connection |
|---|---|
| Grove / PORT.A | Black GND, red 5 V power, yellow SDA G53, white SCL G54; 100 kHz scan |
| RS-485 | Labelled A/B/GND terminal; P4 TX G20, RX G21, direction G34; 8N1; configurable baud |
| microSD SPI | MOSI G44, MISO G39, clock G43, CS G42; BSP manages the SD power rail |
| Internal I2C | SDA G31, SCL G32; managed by BSP, not the Grove scan |

External drivers: SHT30/31 at 0x44/0x45 with checked measurement CRC; BH1750 at
0x23. The scanner lists other responding addresses without pretending to know
their sensor type. Use compatible Grove carrier modules and appropriate logic
levels. No CO2 or pressure value is inferred from unrecognized hardware.

RS-485 sends only after an explicit Send action or USB `send TEXT`; it does not
automatically transmit probes or echo received traffic. Termination is a
physical switch on the board and belongs only at a bus end. Verify the peer's
baud and A/B naming. Empty RX does not prove a faulty interface.

SD mount never formats a card. CSV logs append to `/sdcard/dashboard.csv` with
UTC, validity flags, acceleration, gyro, power and Wi-Fi status. Stop logging
before removing the card. A failed mount cleans up resources for a later retry.
Recordings are mono, 16-bit PCM, 16 kHz WAV; camera snapshots are 320×240 RGB
PPM files. Files can be read directly from the card on a computer.
