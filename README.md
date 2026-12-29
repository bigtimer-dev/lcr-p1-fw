# LCR-P1 firmware, neutrin0ton fork

Open firmware for the FNIRSI LCR-P1 component tester that also draws **curves**: Id(Vgs) of MOSFETs and I(V) of diodes.
Fork of [bigtimer-dev/lcr-p1-fw](https://github.com/bigtimer-dev/lcr-p1-fw) 1.2, whose author wrote the firmware this
builds on.

| | |
|---|---|
| ![FS2KM-12 in the socket](docs/img/fs2km-socket.jpg) | ![Curve of the FS2KM-12](docs/img/fs2km-curve.jpg) |
| Mitsubishi FS2KM-12, 600 V n-MOSFET | its curve on the meter: 3.01 V at 250 µA |
| ![Curve of a 10N65](docs/img/10n65-curve.jpg) | ![SBL2045CT in the socket](docs/img/sbl2045ct-socket.jpg) |
| a 10N65 class MOSFET: 2.92 V at 250 µA | SBL2045CT, dual Schottky: 0.197 V / 0.195 V |

The photos show a real meter with the first build of this fork (1.2-fet).

### What this fork adds

- transfer curve of n- and p-channel enhancement MOSFETs, up to about 7 mA
- Vth at 250 µA, as many data sheets specify it
- curves and symbols of single and dual diodes
- comparing parts: store one curve as reference, see the next part against it with the difference in mV
- battery and Zener readings scaled by the 2.5 V reference
- a cat at start-up

![Screens of version 1.3.1](docs/img/screens.png)

*Screens of 1.3.1, rendered by the emulator test (modelled parts, not measurements).* Details, limits and what has been
checked on a meter: [Curves](#curves-this-fork).

### Flash it on Windows

No build tools needed. Uses PowerShell, which is part of Windows 10 and 11.

1. Put `flash.bat` and `flash.ps1` from [`windows/`](windows) and one firmware `.bin` in the same folder.
2. Connect the meter by USB. Switch it off, hold **ZENER**, then press **TEST** (update mode).
3. Double-click `flash.bat`. It checks the image, finds the port and asks before it writes.

`Update successful` means done. If the transfer breaks off, enter update mode again and repeat: FNIRSI's bootloader is not
touched. If no port is found, use a USB cable with data lines and install WCH's CH340 driver
([CH341SER](https://www.wch-ic.com/downloads/CH341SER_EXE.html)).

FNIRSI's own `BootTool.exe` sends the same data and takes these images too. It is FNIRSI's and is not distributed here: get it
with their firmware download; it needs the [.NET 6 Desktop Runtime](https://dotnet.microsoft.com/download/dotnet/6.0) (x64).

### Build and flash on Linux

```sh
sudo apt install git make gcc-arm-none-eabi binutils-arm-none-eabi python3
git clone https://github.com/neutrin0ton/lcr-p1-fork.git
git clone https://github.com/bigtimer-dev/lcr-p1-linux.git
make -C lcr-p1-fork
cd lcr-p1-linux
PYTHONPATH=app python3 -m lcrp1 flash ../lcr-p1-fork/build/lcrp1-fw.bin
```

Meter in update mode before the last command. Download FNIRSI's stock firmware first if you may want to go back. At your own
risk.

---

*From here on this is the upstream README, with this fork's changes worked in.*

Replacement firmware for the **FNIRSI LCR-P1** component tester, written from scratch. The plan is to bring
the measurement algorithms of Markus Reschke's ComponentTester (the refined successor of Karl-Heinz
Kübbeler's TransistorTester, which the stock firmware is also derived from) to this board.

Hardware: Nations **N32G032C8L7** (Cortex-M0, 48 MHz, 64 KB flash, 16 KB RAM), the classic 3-probe network
(680 Ω + 470 kΩ per probe), 1.44" 128x128 ST7735S panel, probe-shorting relay, HV boost for Zener tests,
IR receiver, CH340 USB serial.

Not affiliated with FNIRSI. The FNIRSI bootloader (0x08000000–0x080017FF) is not touched: hold **ZENER**,
then press **TEST** to enter update mode at any time, so stock firmware can always be restored.

## Status

Version 1.2 runs on the meter and measures with ComponentTester's algorithms:

| | |
|---|---|
| resistors | 1 or 2 per test (checked on the meter from 10 Ω to 1 MΩ) |
| capacitors | pF to mF, with **ESR** (from 10 nF) and leakage current |
| diodes | forward voltage, I(V) curve, dual diodes with their connection |
| BJTs | NPN / PNP, pinout, hFE, Iceo |
| FETs | pinout, gate threshold (Vth); enhancement MOSFETs: transfer curve Id(Vgs) up to about 7 mA |
| inductors | from about 20 µH, when the coil is below 2 kΩ (shown with its resistance) |
| IR remotes | mode switch on IR: NEC, Samsung32, Sony 12/15/20, RC5, Gree/Kelvinator AC |
| Zener diodes | ZENER key: K-A-A socket, 0.1 to 33 V (boost open voltage ~37 V), ~5 mA |
| self-adjustment | R0 (probe resistance), RiL / RiH (MCU pin resistance), C0 (probe capacitance) |
| battery / power | battery icon and charge %, auto power-off 1 / 3 / 10 / 30 min (ZENER held 2 s) |

All functions of the stock firmware are covered. Results with one part (resistor, coil, capacitor, diode,
BJT, MOSFET, JFET) are drawn as a symbol with the probe numbers at its terminals, values below.

Typical test times: empty socket 1.1 s, resistor 1.2 s, 330 µF electrolytic 5.6 s (large caps need time to
charge and discharge).

### Use

- **TEST**: measure the part in the socket. The result stays on screen until the next key.
- **ZENER** (press and release): Zener screen for the K-A-A socket. **TEST** measures: the boost converter
  is switched on until the reading settles (up to 3 s), then off again; Vz is shown ("open" above 33 V,
  "short" below 0.1 V). ZENER goes back. On the meter: 5.1 V Zener 5.005 V, 12 V Zener 11.98 V.
- **ZENER on a result with "ZENER: curve"**: the curve of a MOSFET or diode, see [Curves](#curves-this-fork).
- **ZENER held + TEST**: self-adjustment. Short all three probes and press TEST, then remove the short and
  press TEST. The values are stored in flash and survive firmware updates. ZENER cancels.
- **ZENER held 2 s, then released** (no TEST in between): settings, auto power-off after 1, 3 (default),
  10 or 30 min. ZENER changes, TEST saves (stored with the adjustment values), 10 s untouched leaves
  without saving.
- **TEST held 1 s**: power off. The meter also switches off after the auto power-off time without use and at
  3.3 V battery.
- **Battery**: icon at the top right of the screen (red below 15 %), voltage and charge on the start screen
  (LiPo curve, so it reads a few % high while charging). There is no charging indication: the board has no
  USB or charger status line (the CH340 runs from the 3.3 V rail).
- **ZENER held, then TEST** while off: FNIRSI update mode (bootloader, untouched).

### ESR

As upstream: 255 short current pulses through the 680 Ω resistors in both directions, the voltage sampled
at the end of each pulse, the cap's own voltage cancelled by a reverse pre-charge pulse. Upstream's AVR
timer delays are replaced by GPIO writes timed against the measured sampling instant of the ADC
(`#E`, debug build), and the result is computed from the full voltage divider instead of upstream's
small-ESR approximation (with 2 kΩ in series: 1913 Ω instead of 504 Ω). Low ESR readings agree with a
DE-5000 at 10 kHz; near 0 Ω repeated readings vary by about 0.1 Ω.

### Curves (this fork)

**ZENER** on a result that offers it ("ZENER: curve") draws the curve (`src/curve.c`), ZENER again goes
back to the result. The Zener screen opens from the start screen or any result without that hint (e.g. empty socket).

- **MOSFETs** (enhancement, n- and p-channel): Id(Vgs). The gate is charged through its 470 kΩ resistor in pulses
  from 0.1 µs up; between the pulses it floats and gate and drain are read at rest. Id follows from the drop over
  the drain's 680 Ω resistor, so it ends at about 7 mA: the curve shows the region around the threshold, not the
  power range, and Vds falls along the 680 Ω load line. **Vth** on the result screen is Vgs at 250 µA from this
  curve, the current at which many data sheets specify V_GS(th). (Upstream's value is Vgs where the drain passes
  half the supply, about 3.5 mA.)
- **Diodes**: I(V) from 0 V, both diodes of a dual one, with symbols for common cathode, common anode, series and
  anti-parallel pairs. The squares are the three measured points (about 10 µA, 3 mA, 6 mA); the line between
  them is calculated (V = a log I + b I + c). The title is a guess from the forward voltage: Schottky/Ge below
  0.45 V, silicon below 1 V, LED from 1.5 V.
- **Comparing parts**: hold ZENER 1 s on the curve screen to store the curve as reference; the next parts of the
  same kind are drawn over it (reference in purple) with the difference in mV at 250 µA (diodes: 1 mA). Hold it
  again on the same curve to forget it. The reference is lost at power-off.

`#V` prints the points. Checked in the emulator against the device models. On a meter: n-channel curves of an
IRLZ44N (1.63 V at 250 µA), an FS2KM-12 (3.01 V; Rds 5.04 Ω, data sheet 5.0 Ω typical) and a 10N65 class part (2.92 V).
P-channel, diode curves and the comparison are **not checked on a meter yet**.

The battery and Zener readings use the ADC full scale derived from the 2.5 V reference instead of the fixed
4.94 V of the stock firmware.

### Inductors

As upstream: probe-1 is switched high and the time until the current through the coil (on Rl, or for
coils below 40 Ω on the pin's own resistance) reaches the comparator threshold gives L. The comparator
and timer are COMP1 and TIM3 at 48 MHz. Two corrections were fitted on the meter against a DE-5000 (10 kHz):
10 timer ticks of fixed delay, and the threshold scaled by 0.885 in the high-current mode, where the pin
reaches it sooner than its resistance at low current predicts. Expected within ±2.5 %: 44.49 µH, 31.01 µH
and 2.016 mH (25 Ω, reads 2.059 mH); plain resistors (0 Ω, 10 Ω, 2 kΩ) show no inductance. Coils above
40 Ω (the low-current mode) are not checked on the meter yet.

### IR remotes

With the slide switch on IR the meter only listens to the receiver (PA11), polled against the 1 MHz
timer: a capture ends after 50 ms without a mark, so air-conditioner frames with 20/40 ms gaps stay whole.
The screen shows the protocol with address and command (AC: all 8 bytes); the serial port gets
`#I <protocol> <bytes>`, and for unknown or long frames `#I raw <n>: <mark> <space> ...` in µs.
Checked on the meter with a Gree-type AC remote (temperature steps and off, checksums valid); the other
protocols are checked in the emulator with generated frames.

### Serial port

USB serial, 115200 8N1. The meter logs events and the ADC once a second (`#A ...`) and takes commands
(`#` + letter + optional number, then Enter):

| | |
|---|---|
| `#T` | run a test (result as `#R` lines) |
| `#J` | self-adjustment (`T` / `Z` over serial stand for TEST / ZENER) |
| `#N` | print the adjustment values |
| `#V` | curve of the last test (`#V <mV> <µA>`, second diode `#V2`) |
| `#A` | ADC status page on/off (Zener mode logs `#Z <mV> <raw>`) |
| `#?` | status line |
| `#S<n>`, `#P<n>` | ADC sample time code for measurements / fast polls |
| `#W` | measure with sample time codes 12..15 |
| `#D`, `#G`, `#X` | probe network diagnostics, FET gate trace, drive experiment |

The debug build (`make CT_DEBUG=1 BUILD=build-dbg`) adds upstream's measurement details (`#C`), per-step
timing (`#T <step> ms= sleep= adc=`) and the ADC timing scan `#E<code>`. `tools/serlog.py` streams the
port line by line and follows the adapter when the meter is switched off and on.

## Build, test, flash

```sh
make                       # build/lcrp1-fw.bin (needs arm-none-eabi-gcc)
python3 -m venv .venv && .venv/bin/pip install unicorn
make test                  # boots the image in an emulated board, renders build/screen_*.png
lcrp1 flash build/lcrp1-fw.bin   # from github.com/bigtimer-dev/lcr-p1-linux, meter in update mode
```

The emulator test runs the image on a model of the board (probe network, relay, comparator + timer capture,
ADC, flash controller, LCD, UART) and checks start-up, keys, power-off, the LCD init (byte-identical to
stock), measurements of resistors, capacitors with ESR, diodes, transistors and inductors, IR remote
frames, the Zener mode (HV boost only on there), the self-adjustment and the flash store.

## ComponentTester code

`ct/upstream/` holds the unmodified ComponentTester 1.57m sources (© Markus Reschke, EUPL-1.2, from
github.com/madires/Transistortester-Warehouse). `tools/ctport.py` converts the files in use into `ct/ported/`:
Latin-1 to UTF-8, the AVR port register statements (`R_DDR = x;` ...) into calls to the LCR-P1 probe layer
(`src/ct_hal.c`), a few marked MCU-specific blocks, and the board selections in `config.h`. The board
configuration is `ct/config_lcrp1.h`. Re-run the script after an upstream update.

## Licence

EUPL-1.2 (see LICENSE). Fonts: Terminus Font 4.49.1, © Dimitar Toshkov Zhekov, SIL Open Font License 1.1
(`fonts/OFL.TXT`), converted to bitmaps by `tools/mkfont.py`. Component symbols are drawn by
`tools/mksym.py` (Pillow) into `src/sym_data.c`.
