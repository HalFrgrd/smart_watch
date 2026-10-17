# SmartWatch Firmware Guide & Hardware Reference (`rev13`)

This directory contains the firmware, board definitions, and development environment for the ultra-low-power dual-MCU smartwatch (`pcb/rev13`) based on **nRF Connect SDK v3.4.1 (LTS)** and **Zephyr RTOS 4.4.2**.

---

## 1. System Architecture

The smartwatch employs an asymmetric dual-MCU architecture:

```
                                               +------------------+
                                               |    USB Type-C    |
                                               +---------+--------+
                                                         |
                                              USB 2.0 FS | (D+ / D-)
                                                         v
+------------------------+  SPI_A (Master)   +--------------------------+
|  U1: HJ-N54-SIP        |<=================>|  U2: STM32L432KBU6       |
|  (Nordic nRF54L15)     |  (SPIM21 / SPI1)  |  (Interface & Debug MCU) |
|                        |                   |                          |
|  - Zephyr RTOS v4.4.2  |  STM32_INT        |  - CMSIS-DAP v2 Probe    |
|  - BLE 5.4 Low Energy  |<------------------|  - USB-to-SPI Host Bridge|
|  - Sharp Memory LCD    |  (P1.15 <- PB7)   |  - Inter-MCU SPI Slave   |
|  - Sensor Fusion       |                   |  - Shared SW_1 (PA3)     |
|  - Step Counting (IMU) |  SWD Debug Lines  |  - Enters Stop 2 without |
|  - nPM1300 PMIC Mgmt   |<------------------|    USB VBUS (<2 uA)      |
+------------------------+  (PA1/PA2/PB6)    +--------------------------+
       |           |
       | I2C       | QSPI (512 Mbit / 64 MB)
       v           v
+-------------+ +---------------------------+
| I2C Sensors | | U6: W25Q512JVEIQ NOR Flash|
| & PMIC (3V0)| | - Assets, Fonts & UI Maps |
| - nPM1300   | | - LittleFS File System    |
| - BMI270    | | - Sensor Telemetry Logs   |
|   + BMM150  | |   (P2.00 - P2.05)         |
| - SHT41     | +---------------------------+
+-------------+
```

### MCU Roles & Power Management
1. **Main MCU (`U1` `HJ-N54-SIP` / `Nordic nRF54L15`):**
   * Primary application processor running Zephyr RTOS.
   * Controls the Sharp Memory LCD (`FPC1`), user interface, BLE 5.4 connectivity, NFC tag (`J6`), PWM magnetic buzzer (`U7`), WS2812B RGB LEDs (`LED1`, `LED2`), and background step tracking.
   * Directly manages the **512 Mbit (64 MB) QSPI NOR Flash** (`U6` `Winbond W25Q512JVEIQ`) on `P2.00`–`P2.05` via the FLPR Software-Defined QSPI (`sQSPI`) peripheral (or `SPIM00`). *(Note: The 1 GB SD-NAND `U4` was removed in `rev13`; bulk storage is now `U6`.)*
   * Acts as **SPI Master (`SPIM21`)** on the Inter-MCU `SPI_A` bus (up to 8 MHz).
   * Stays in ultra-low-power System ON idle (~1.5 µA), waking via GRTC RTC compare or GPIO SENSE interrupts.

2. **Interface & Debug MCU (`U2` `STM32L432KBU6`, powered by `3V0`):**
   * Acts as an **on-board CMSIS-DAP v2 hardware debugger** for the nRF54L15—no external J-Link required for development.
   * Acts as a **USB-to-SPI Bridge** for host PC communication.
   * Acts as an **SPI Slave (`SPI1`)** on `SPI_A` (`PA15`/`PB3`/`PB4`/`PB5`) to transfer packets to/from the nRF54L15.
   * **Power-Saving Rule:** The STM32 monitors `VBUS_3VSAFE` on `PA0` (`WKUP1`, Pin 6, scaled from `VBUS_PRESCENCE` via `R5=100 kΩ` / `R4=150 kΩ`). When USB is disconnected, the STM32 enters **Stop 2 mode (<2 µA)** to prevent draining the watch battery.

### File Storage & Transfer Architecture
* **Single Authoritative Storage Master:** All user files, watch faces, fonts, UI bitmap assets, and historical sensor logs are stored in a dedicated partition (formatted with **LittleFS**) on the **64 MB QSPI NOR Flash (`U6` `W25Q512JVEIQ`)** connected directly to the nRF54L15 (`P2.00`–`P2.05`).
* **Bridge Communication Pattern:** When the PC interacts with the smartwatch over USB (e.g. file synchronizer, mass storage emulation, or WebUSB), the STM32 acts as the protocol converter. The STM32 raises `STM32_INT` (`PB7` $\to$ `P1.15`) to request data from the nRF54 or forwards write commands; the nRF54 performs the actual read/write operations to the QSPI NOR Flash, ensuring atomic filesystem access and eliminating multi-master bus contention.

---

## 2. Hardware Mapping & Peripheral Guidelines (`rev13`)

### A. Main MCU (`U1` `HJ-N54-SIP` / `nRF54L15`) Pinout & Peripheral Blocks
On the nRF54L15, serial peripherals are grouped into independent hardware blocks. Peripherals in different blocks run simultaneously without resource contention:

| Peripheral / Function | Devicetree Node | Base Address | `rev13` Pins (`U1` Pad) | Connected Hardware & Notes |
| :--- | :---: | :---: | :--- | :--- |
| **Main I2C (`TWIM20`)** | **`&i2c20`** | `0x500C6000` | `P1.06` (`SDA`, Pad 9)<br>`P1.08` (`SCL`, Pad 10, Clk) | `3V0` rail (`4.7 kΩ` pull-ups `R2`, `R3`):<br>- `U8` `nPM1300` PMIC (`0x6B`)<br>- `U5` `Bosch BMI270` IMU (`0x68`)<br>- `U3` `Sensirion SHT41-P-NF` (`0x44`, replaced `MAX30101`) |
| **Inter-MCU `SPI_A` (`SPIM21`)** | **`&spi21`** | `0x500C7000` | `P1.10` (`CS`, Pad 18)<br>`P1.11` (`MISO`, Pad 15)<br>`P1.12` (`CLK`, Pad 17, Clk)<br>`P1.14` (`MOSI`, Pad 32)<br>`P1.15` (`STM32_INT`, Pad 31) | Inter-MCU link to `U2` `STM32L432` `SPI1` (max 8 MHz):<br>- `P1.10` $\leftrightarrow$ `PA15` (`SPI1_NSS`)<br>- `P1.11` $\leftrightarrow$ `PB4` (`SPI1_MISO`)<br>- `P1.12` $\leftrightarrow$ `PB3` (`SPI1_SCK`)<br>- `P1.14` $\leftrightarrow$ `PB5` (`SPI1_MOSI`)<br>- `P1.15` $\leftarrow$ `PB7` (`STM32_INT`) |
| **QSPI Flash (`FLPR sQSPI`)** | **`&sqspi` / `&w25q512jv`** | `0x5004C000` | `P2.00` (`QSPI_IO3`, Pad 5)<br>`P2.01` (`QSPI_CLK`, Pad 6, Clk)<br>`P2.02` (`QSPI_IO0`, Pad 13)<br>`P2.03` (`QSPI_IO2`, Pad 35)<br>`P2.04` (`QSPI_IO1`, Pad 38)<br>`P2.05` (`QSPI_CS`, Pad 4) | `U6` `Winbond W25Q512JVEIQ` (512 Mbit / 64 MB QSPI NOR Flash on `3V0` rail). Driven via FLPR `sQSPI` (`SDP_MSPI`) or 1-bit `SPIM00`. |
| **Display `SPI_B` (`SPIM00`)** | **`&spi00` / `&ls0xx`** | `0x5004A000` | `P2.06` (`SPI_B_CLK`, Pad 29, Clk)<br>`P2.08` (`SPI_B_MOSI`, Pad 16)<br>`P2.10` (`SPI_B_CS_LCD`, Pad 3)<br>`P1.13` (`LCD_DISP`, Pad 14) | Sharp Memory LCD (`LS013B7DH03` / `LS013B7DH05`) on `FPC1` (`3V0` rail). `EXTCOMIN` & `EXTMODE` tied to `GND` (software SPI COM inversion via `M1` bit). |
| **Buzzer PWM (`PWM20`)** | **`&pwm20` / `&buzzer_pwm`** | `0x500D2000` | `P1.09` (`BUZZER_PWM`, Pad 36) | Drives N-MOSFET `Q1` (`AO3400A`) + magnetic buzzer `U7` (`CMT-4023S-SMT-TR` on `3V0`, `D3` `1N5819WS` flyback diode). |
| **RGB LEDs (`WS2812B`)** | **`&rgb_leds`** | `0x50050400` | `P2.07` (`LED_DATA_IN`, Pad 21) | `LED2` $\to$ `LED1` (`XL-2121RGBC-WS2812B`), powered by switched `3V0_PERIPH_SECONDARY` (`nPM1300` `LSOUT2/LDO2`). |
| **NFC Tag (`NFCT`)** | **`&nfct`** | `0x500D6000` | `P1.02` (`NFC1`, Pad 8)<br>`P1.03` (`NFC2`, Pad 30) | Connected to NFC antenna header `J6` with `C35` (`22 pF`) tuning capacitor. |
| **Pushbuttons & Sensor IRQ** | **`&gpio0` / `&gpio1`** | `0x5010A000`<br>`0x500D8200` | `P0.04` (`SW_1` / `SW11`, Pad 20)<br>`P1.07` (`SW_2` / `SW10`, Pad 7)<br>`P0.00` (`SW_3` / `SW9`, Pad 1)<br>`P0.01` (`SW_4` / `SW8`, Pad 27)<br>`P1.05` (`BMI270_INT`, Pad 11) | - `SW_1` (`SW11`): shared with STM32 `PA3`<br>- `SW_2` (`SW10`): wired via `D2` (`1N5819WS`) to `nPM1300` `SHPHLD` (Pin 15)<br>- `BMI270_INT`: `U5` `INT1` output |

> [!CAUTION]
> **Critical `SW_2` (`P1.07` / `SHPHLD`) Configuration Rule:**
> `P1.07` (`SW_2` / `SW10`) is connected via Schottky diode `D2` (`1N5819WS`, cathode toward `SW_2`/`P1.07`, anode to `nPM1300` `SHPHLD` Pin 15). **`P1.07` MUST ALWAYS be configured as an input with internal pull-up (`GPIO_PULL_UP`), and must NEVER be configured with pull-down or driven low**, as pulling `P1.07` low forward-biases `D2` and pulls `SHPHLD` low, triggering a PMIC ship-mode shutdown or long-press power reset!

---

### B. Inter-MCU Communication Protocol (`SPI_A`)
* **Physical Interface:** 4-wire SPI (`nRF54L15` `SPIM21` = Master, `STM32L432` `SPI1` = Slave, max 8 MHz) + 1-wire Interrupt (`STM32_INT`).
  * `SPI_A_CS_STM32`: `P1.10` (Pad 18) $\leftrightarrow$ STM32 `PA15` (`SPI1_NSS`, Pin 25)
  * `SPI_A_MISO`: `P1.11` (Pad 15) $\leftrightarrow$ STM32 `PB4` (`SPI1_MISO`, Pin 27)
  * `SPI_A_CLK`: `P1.12` (Pad 17, Clock pin) $\leftrightarrow$ STM32 `PB3` (`SPI1_SCK`, Pin 26)
  * `SPI_A_MOSI`: `P1.14` (Pad 32) $\leftrightarrow$ STM32 `PB5` (`SPI1_MOSI`, Pin 28)
  * `STM32_INT`: `P1.15` (Pad 31) $\leftarrow$ STM32 `PB7` (Pin 30)
* **nRF54-Initiated Transfer:** nRF54 asserts `SPI_A_CS_STM32` (`P1.10` LOW) and clocks data over `spi21`.
* **STM32-Initiated Transfer:** When the STM32 receives packets from the PC over USB, the STM32 raises `STM32_INT` (`PB7` $\to$ nRF54 `P1.15` HIGH). This triggers a GPIO SENSE wakeup on the nRF54, prompting it to initiate the SPI transaction.

---

### C. Interface MCU (`U2` `STM32L432KBU6`) Pinout & On-Board SWD Programmer
The `STM32L432KBU6` (`U2`, powered by `3V0`) runs the Zephyr CMSIS-DAP v2 probe and USB-to-SPI bridge:

| STM32 Pin (UFQFPN-32) | Schematic Net | Direction / Function | Description |
| :--- | :--- | :--- | :--- |
| **`PA0` (`WKUP1`, Pin 6)** | `VBUS_3VSAFE` | Input (Wakeup) | USB VBUS presence sense (`R5=100 kΩ` / `R4=150 kΩ` divider from `VBUS_PRESCENCE`) |
| **`PA1` (Pin 7)** | `NRF_SWDCLK` | Output / Hi-Z | SWD Clock to `nRF54L15` Pad 24 via **`R15 = 470 Ω`** |
| **`PA2` (Pin 8)** | `NRF_SWDIO` | Bidir / Hi-Z | SWD Data I/O to `nRF54L15` Pad 25 via **`R16 = 470 Ω`** |
| **`PA3` (Pin 9)** | `SW_1` | Input (Pull-up) | Shared pushbutton `SW11` (also connected to `nRF54L15` `P0.04`) |
| **`PA11` / `PA12` (Pins 21/22)** | `USB_D-` / `USB_D+` | USB 2.0 FS | Routed via ESD protection `D1` (`TPD4E05U06DQAR`) to USB-C `J1` / shim `J2`/`J3` |
| **`PA13` / `PA14` (Pins 23/24)** | `STM32_SWDIO` / `STM32_SWDCLK` | SWD | Dedicated STM32 programming pads |
| **`PA15` (Pin 25)** | `SPI_A_CS_STM32` | `SPI1_NSS` (In) | Inter-MCU SPI Slave Chip Select from `nRF54L15` `P1.10` |
| **`PB3` (Pin 26)** | `SPI_A_CLK` | `SPI1_SCK` (In) | Inter-MCU SPI Slave Clock from `nRF54L15` `P1.12` |
| **`PB4` (Pin 27)** | `SPI_A_MISO` | `SPI1_MISO` (Out) | Inter-MCU SPI Slave MISO to `nRF54L15` `P1.11` |
| **`PB5` (Pin 28)** | `SPI_A_MOSI` | `SPI1_MOSI` (In) | Inter-MCU SPI Slave MOSI from `nRF54L15` `P1.14` |
| **`PB6` (Pin 29)** | `NRF_nRESET` | Open-Drain / Hi-Z | Reset line to `nRF54L15` `nRESET` (Pad 23) |
| **`PB7` (Pin 30)** | `STM32_INT` | Output | Interrupt/wakeup request line to `nRF54L15` `P1.15` |

* **SWD Bus Isolation:** When the STM32 is not actively debugging (or when sleeping in Stop 2 mode), `PA1`, `PA2`, and `PB6` must remain in high-impedance (Analog / input tri-state) mode.

---

### D. Power Architecture (`U8` `nPM1300`) & Firmware Safety Rules
* **`BUCK1` (Unused — DO NOT ENABLE):** `VOUT1` is tied to `VSYS`, `VSET1` is tied to `GND`, and `SW1` is left floating. **Firmware must NEVER enable `BUCK1`** (`npm1300_buck1` is marked `status = "disabled"` in Devicetree).
* **`BUCK2` (`3V0` Always-On Rail):** Configured via hardware resistor `R1 = 150 kΩ` on `VSET2` to output continuous **`3.0 V` (`3V0`)**. Powers:
  * `U1` (`nRF54L15`)
  * `U2` (`STM32L432KBU6`)
  * `U6` (`W25Q512JVEIQ` 64 MB QSPI Flash)
  * `U5` (`BMI270` IMU) & `U9` (`BMM150` Magnetometer)
  * `U3` (`SHT41-P-NF` Temperature/Humidity Sensor)
  * `FPC1` (`Sharp Memory LCD`)
  * `U7` (`CMT-4023S-SMT-TR` Buzzer via `Q1`)
* **`LOADSW1 / LDO1` (Unused):** `LSIN1` and `LSOUT1` are grounded in `rev13` (`3V0_PERIPH_PRIMARY` was removed; all low-quiescent-current sensors run directly from `3V0`). `npm1300_ldo1` is marked `status = "disabled"`.
* **`LOADSW2 / LDO2` (`3V0_PERIPH_SECONDARY` Switched Rail):** `LSIN2` (Pin 30) is supplied by `3V0`, and `LSOUT2` (Pin 31) outputs the switched **`3V0_PERIPH_SECONDARY`** rail dedicated to powering the **WS2812B RGB LEDs (`LED1`, `LED2`)**, eliminating their ~1 mA quiescent current when LEDs are off.
  > [!WARNING]
  > **Phantom Back-Powering Prevention:** When `3V0_PERIPH_SECONDARY` (`LDO2`/`LOADSW2`) is turned OFF, ensure `P2.07` (`LED_DATA_IN`) is driven LOW or disconnected so `LED2` is not back-powered through its DIN ESD diode.
* **Battery Charger NTC Disable (`Pin 18`):** `NTC` (Pin 18) on `U8` (`nPM1300`) is tied directly to `GND`. **Firmware MUST set `BCHGDISABLESET.DISABLENTC = 1` before enabling battery charging** (configured via `thermistor-ohms = <0>;` in the `npm1300_charger` Devicetree node).

---

### E. Sensors & Display Firmware Notes
* **Bosch BMI270 (`U5`) & Bosch BMM150 (`U9`):**
  * `BMI270` (`U5`) is on main `i2c20` at address `0x68` with `INT1` wired to **`P1.05`** (`U1` Pad 11).
  * `BMM150` (`U9`, WLCSP-12, replaced `BMM350` in `rev13`) is connected to the **BMI270 auxiliary I2C bus** (`ASDx`/`ASCx` on the `3V0` rail with `4.7 kΩ` pull-ups `R13`, `R14`; `PS` tied to `3V0` for I2C mode). Configure the BMI270 auxiliary I2C master interface to poll `BMM150` automatically.
  * Internal hardware step counter / wrist gesture engine runs at ~14 µA inside the BMI270.
* **Sharp Memory LCD (`LS013B7DH03` / `LS013B7DH05` on `FPC1`):**
  * Connected to `spi00` (`SPI_B_CLK` = `P2.06`, `SPI_B_MOSI` = `P2.08`, `SPI_B_CS_LCD` = `P2.10` active HIGH) and `LCD_DISP` = **`P1.13`** (`U1` Pad 14).
  * **VCOM Polarity Inversion:** In `rev13`, `EXTCOMIN` and `EXTMODE` on `FPC1` are tied to `GND`. VCOM inversion is performed in software via the SPI `M1` bit (`serial-vcom-inversion` enabled in Devicetree).
* **Sensirion SHT41-P-NF (`U3`):**
  * Connected to `i2c20` at address `0x44` (replaced `MAX30101`). Supports high-repeatability single-shot temperature and humidity measurements followed by automatic <0.3 µA idle sleep.

---

## 3. Directory Layout

```
firmware/
├── flake.nix                # Hermetic Nix development environment (gcc, west, probe-rs)
├── west.yml                 # Root West manifest anchor
├── boards/
│   └── halfr/
│       └── smart_watch/     # Custom Zephyr board definition (HWMv2, rev13)
│           ├── board.yml
│           ├── smart_watch_nrf54l15_cpuapp.dts
│           ├── smart_watch-pinctrl.dtsi
│           └── smart_watch_nrf54l15_cpuapp_defconfig
├── app/                     # nRF54L15 SmartWatch Application (NCS v3.4.1 LTS)
│   ├── CMakeLists.txt
│   ├── prj.conf
│   ├── west.yml             # Project West manifest
│   └── src/main.c
└── app_stm32_dap/           # STM32L432 CMSIS-DAP Debugger & SPI_A Bridge
    ├── CMakeLists.txt
    ├── Kconfig              # USB and DAP stack configuration
    ├── prj.conf
    ├── app.overlay          # rev13 SWD, USB, SPI1, PA0 VBUS, PA3 SW_1, PB7 INT mapping
    └── src/main.c
```

---

## 4. Development & Build Instructions

All builds use the reproducible Nix Flake environment (`flake.nix`), which pins `gcc-arm-embedded-15.3`, `cmake`, `ninja`, `dtc`, `west`, `probe-rs-tools`, and Python 3.14.

### Step 1: Enter the Development Shell
```bash
cd firmware
nix develop
```

### Step 2: Build the Main nRF54L15 Application
```bash
west build --no-sysbuild -b smart_watch/nrf54l15/cpuapp app -p always -- -DBOARD_ROOT=/home/hal/projects/smart_watch/firmware
```
* **Binary:** `build/zephyr/zephyr.elf`

### Step 3: Build the STM32 CMSIS-DAP Debugger Firmware
```bash
west build --no-sysbuild -b nucleo_l432kc app_stm32_dap -d build_stm32_dap -p always
```
* **Binary:** `build_stm32_dap/zephyr/zephyr.elf`

---

## 5. Debugging & Flashing Workflow with `probe-rs`

The smartwatch development workflow uses **`probe-rs`** (bundled directly in `nix develop`) for flashing, running, and reading live RTT logs through the STM32 CMSIS-DAP probe:

### 1. Detect the SmartWatch Debug Probe
When plugged into USB, verify that the STM32 CMSIS-DAP probe is detected:
```bash
probe-rs list
```

### 2. Flash and Run the nRF54L15
To flash the firmware and immediately start execution with live RTT log output:
```bash
probe-rs run --chip nRF54L15 build/zephyr/zephyr.elf
```

### 3. Flash Only (Download)
To program the binary into Flash without launching an interactive RTT session:
```bash
probe-rs download --chip nRF54L15 build/zephyr/zephyr.hex
```

### 4. Attach & View Real-Time RTT Logs
To attach to an already running watch and stream RTT console output:
```bash
probe-rs attach --chip nRF54L15
```

