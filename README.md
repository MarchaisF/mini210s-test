# mini210s-test

Interactive hardware test suite for the **FriendlyARM Mini210s** (Samsung S5PV210) running mainline [Linux 7.3.11](https://github.com/MarchaisF/linux-mini210s) and [Barebox 2023.03.0](https://github.com/MarchaisF/barebox-mini210s).

## What It Tests (10 Sequential Steps)

1. **4 User LEDs (`GPJ2_0..3`)** ? toggles `mini210s:led1..led4` individually and runs a chase pattern via `/sys/class/leds/`.
2. **PWM0 Buzzer (`GPD0_0`)** ? plays 4 audible tones (`523 / 659 / 784 / 1046 Hz`, 1 s spacing) through `/dev/input/event*` (`pwm-beeper`, `EV_SND` / `SND_TONE`).
3. **Board & LCD Buttons** ? monitors `gpio-keys` (board buttons + S700 `HOME` button on `GPH1_7`) and `friendlyarm-1wire-keys` in real time.
4. **Potentiometer ADC (`AIN0`)** ? live 12-bit reading (`0..4095`) with an ASCII bar graph via `/sys/bus/iio/devices/iio:device0/in_voltage0_raw`.
5. **24c08 EEPROM (`i2c-0 @ 0x50`)** ? read-only hex dump of the first 64 bytes from `/sys/bus/i2c/devices/0-0050/eeprom`.
6. **S700 7" LCD (`/dev/fb0`) & 1-Wire Backlight** ? renders full-screen 800x480 32bpp RGBW color bars on `/dev/fb0` and sweeps `/sys/class/backlight/friendlyarm-1wire/brightness` (`20 -> 0 -> 64 -> 127`, 2.5 s per step).
7. **Goodix GT801 Capacitive Touchscreen (`i2c-2 @ 0x55`)** ? live touch coordinate monitor (`X`, `Y`) on `/dev/input/event*` (`Goodix GT80x Touchscreen`).
8. **DM9000A Ethernet (`eth0`)** ? brings up `eth0`, reports carrier and MAC address, and requests an IPv4 lease via `udhcpc`.
9. **WM8960 Audio Codec (`i2c-0 @ 0x1a` + `I2S0`)** ? checks ALSA card 0 (`Mini210s-WM8960`), playback (`pcmC0D0p`), and microphone capture (`pcmC0D0c`) devices.
10. **Internal RTC (`/dev/rtc0`)** ? attempts NTP sync (`busybox ntpd`) or sets a fallback date if uninitialized (`hwclock -w`), then verifies the 2-second hardware tick increment.

## Building

### Prerequisites

On Debian / Ubuntu / WSL:

```bash
sudo apt install gcc-arm-linux-gnueabihf make
```

### Static Cross-Compilation (for minimal BusyBox rootfs)

```bash
make
```

### Dynamic Cross-Compilation (for Debian `armhf` or native build on the Mini210s)

```bash
# Cross-compile dynamically:
make STATIC=0

# Native build directly on the Mini210s:
make CROSS_COMPILE= STATIC=0
```

## Usage on the Mini210s

```sh
# Guided interactive mode (prompts between steps):
mini210s-test

# Non-interactive quick check:
mini210s-test --auto
```
