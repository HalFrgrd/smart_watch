# SmartWatch Firmware Guide & Hardware Reference

This directory contains the firmware, board definitions, and development environment for the ultra-low-power dual-MCU smartwatch based on **nRF Connect SDK v3.4.1 (LTS)** and **Zephyr RTOS 4.4.2**.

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
|  Nordic nRF54L15       |<=================>|  STM32L432KBU6           |
|  (Main Application MCU)|  (SPIM21 / SPI1)  |  (Interface & Debug MCU) |
|                        |                   |                          |
|  - Zephyr RTOS v4.4.2  |  STM32_INT        |  - CMSIS-DAP v2 Probe    |
|  - BLE 5.4 Low Energy  |<------------------|  - USB-to-SPI Host Bridge|
|  - Sharp Memory LCD    |  (P1.15 <- PB7)   |  - Inter-MCU SPI Slave   |
|  - Sensor Fusion       |                   |  - Enters Stop 2 without |
|  - Step Counting (IMU) |  SWD Debug Lines  |    USB VBUS (<2 uA)      |
|  - nPM1300 PMIC Mgmt   |<------------------|                          |
+------------------------+  (PA1/PA2/PB6)    +--------------------------+
       |           |
       | I2C       | QSPI (64 Mbit / 8 MB)
       v           v
+-------------+ +---------------------------+
| I2C Sensors | | Onboard QSPI NOR Flash    |
| & PMIC      | | - Assets, Fonts & UI Maps |
|             | | - LittleFS File System    |
|             | | - Sensor Telemetry Logs   |
+-------------+ +---------------------------+
```

### MCU Roles & Power Management
1. **Nordic nRF54L15 (Main MCU):**
   * Primary application processor running Zephyr RTOS
   * Controls the Sharp reflective display, user interface, BLE connectivity, and background step tracking.
   * Directly manages the **64 Mbit (8 MB) QSPI NOR Flash** (`MX25R6435F` / `W25Q512JV`).
   * Acts as **SPI Master (`SPIM21`)** on the Inter-MCU bus.
   * Stays in ultra-low-power System ON idle (~1.5 µA), waking via GRTC RTC compare or GPIO SENSE interrupts.

2. **STM32L432 (Interface & Debug MCU):**
   * Acts as an **on-board CMSIS-DAP v2 hardware debugger** for the nRF54L15—no external J-Link required for development.
   * Acts as a **USB-to-SPI Bridge** for host PC communication.
   * Acts as an **SPI Slave (`SPI1`)** to transfer packets to/from the nRF54.
   * **Power-Saving Rule:** The STM32 monitors `VBUS_PRESENCE` on `PA0`. When USB is disconnected, the STM32 enters **Stop 2 mode (<2 µA)** to prevent draining the watch battery.

### File Storage & Transfer Architecture
* **Single Authoritative Storage Master:** All user files, watch faces, fonts, UI bitmap assets, and historical sensor logs are stored in a dedicated partition (TBD: formatted with **LittleFS**) on the **QSPI NOR Flash** connected directly to the nRF54L15.
* **Bridge Communication Pattern:** When the PC interacts with the smartwatch over USB (e.g. file synchronizer, mass storage emulation, or WebUSB), the STM32 acts as the protocol converter. The STM32 raises `STM32_INT` to request data from the nRF54 or forwards write commands; the nRF54 performs the actual read/write operations to the QSPI NOR Flash, ensuring atomic filesystem access and eliminating multi-master bus contention.

---

## 2. Hardware Mapping & Peripheral Guidelines

### A. nRF54L15 Serial Block Architecture (Zero Hardware Collision)
On the nRF54L15, serial peripherals on Port 1 are grouped into independent hardware blocks. Peripherals in different blocks run simultaneously without resource contention:

| Peripheral Node | Hardware Block | Base Address | Pins Used | Description |
| :--- | :---: | :---: | :--- | :--- |
| **`&i2c20`** | Block 20 | `0x500C6000` | `P1.06` (SDA), `P1.08` (SCL) | Main sensor & PMIC I2C bus (400 kHz) |
| **`&spi21`** | Block 21 | `0x500C7000` | `P1.11` (SCK), `P1.12` (MISO), `P1.13` (MOSI), `P1.14` (CS) | Inter-MCU SPI bus (up to 8 MHz) |
| **`&pwm20`** | PWM20 | `0x500D2000` | `P1.09` | Magnetic buzzer driver |
| **`&spi00`** | Block 00 | `0x5004A000` | `P2.09` (SCK), `P2.08` (MOSI), `P2.10` (CS) | Sharp Memory LCD high-speed SPI on Port 2 |
| **`&gpio0` / `&gpiote30`** | Port 0 | `0x5010A000` | `P0.00`–`P0.03` (Buttons), `P0.04` (IMU INT) | Pushbuttons SW1–SW4 and BMI270 interrupt |
| **`&gpio1` / `&gpiote20`** | Port 1 | `0x500D8000` | `P1.15` (`STM32_INT`) | Inter-MCU wakeup interrupt from STM32 |

> [!IMPORTANT]
> Because `i2c20` uses **Block 20** and `spi21` uses **Block 21**, the nRF54L15 can poll sensors over I2C while simultaneously streaming SPI packets to the STM32 with zero hardware collision or EasyDMA blocking.

---

### B. Inter-MCU Communication Protocol
* **Physical Interface:** 4-wire SPI (nRF54 = Master, STM32 = Slave) + 1-wire Interrupt (`STM32_INT`).
* **nRF54-Initiated Transfer:** nRF54 asserts `SPI_A_CS_MCU` (`P1.14` LOW) and clocks data over `spi21`.
* **STM32-Initiated Transfer:** When the STM32 receives packets from the PC over USB, the STM32 raises `STM32_INT` (`PB7` $\to$ nRF54 `P1.15` HIGH). This triggers a GPIO SENSE wakeup on the nRF54, prompting it to initiate the SPI transaction.

---

### C. On-Board SWD Programmer Pinout (STM32 -> nRF54)
The STM32 runs the Zephyr CMSIS-DAP v2 probe connected to the nRF54 SWD interface:
* **SWDCLK:** STM32 `PA1` $\to$ `R15` (33 $\Omega$) $\to$ nRF54 `ISP2454_SWDCLK`
* **SWDIO:** STM32 `PA2` $\to$ `R16` (33 $\Omega$) $\to$ nRF54 `ISP2454_SWDIO`
* **nRESET:** STM32 `PB6` $\to$ nRF54 `ISP2454_nRESET`
* *Bus Isolation:* When an external hardware debugger is plugged into header J4, or when the STM32 is sleeping, the STM32 pins (`PA1`, `PA2`, `PB6`) must remain in high-impedance (Analog input / tri-state) mode.

---

### D. Power Domains & Leakage Prevention Rules
* **`3V0` (Always-On Buck):** Powers nRF54, PMIC I2C, Sharp LCD, QSPI Flash, and BMI270.
* **`3V0_PERIPH_PRIMARY` (PMIC LDSW1 / LDO2):** Powers SHT41 temperature/humidity sensor ($<1\,\mu\text{A}$ sleep).
* **`3V0_PERIPH_SECONDARY` (PMIC LDSW2):** Dedicated power gate for the BMM350 magnetometer.
  > [!WARNING]
  > **Phantom Back-Powering Prevention:** When `3V0_PERIPH_SECONDARY` is turned OFF, ensure any shared I2C or control pins connected to gated sensors are not held in a pull-up or driven state to prevent leakage through internal ESD protection diodes.

---

### E. Sensors & Display Firmware Notes
* **Bosch BMI270 (IMU) & BMM150/BMM350 (Compass):**
  * `BMI270` is on main `i2c20` address `0x68`.
  * Magnetometer is interfaced via the BMI270 auxiliary I2C master. Configure the BMI270 auxiliary FIFO engine to sample the compass automatically—the main MCU reads combined 9-axis data in a single burst.
  * Internal hardware pedometer runs at ~14 µA inside the BMI270.
* **Sharp Memory LCD (LS013B7DH05):**
  * Reflective memory display retaining state without refresh power.
  * **VCOM Polarity Inversion:** To prevent DC bias damage, VCOM must be toggled periodically (1 Hz to 60 Hz). Use hardware timer on `P2.06` (`EXTCOMIN`) or software toggle flag in the SPI write command byte.
* **Sensirion SHT41:**
  * I2C address `0x44`. Supports high-repeatability single-shot measurements in ~8.2 ms followed by automatic sleep.

---

## 3. Directory Layout

```
firmware/
├── flake.nix                # Hermetic Nix development environment (gcc, west, probe-rs)
├── west.yml                 # Root West manifest anchor
├── boards/
│   └── halfr/
│       └── smart_watch/     # Custom Zephyr board definition (HWMv2)
│           ├── board.yml
│           ├── smart_watch_nrf54l15_cpuapp.dts
│           ├── smart_watch-pinctrl.dtsi
│           └── smart_watch_nrf54l15_cpuapp_defconfig
├── app/                     # nRF54L15 SmartWatch Application (NCS v3.4.1 LTS)
│   ├── CMakeLists.txt
│   ├── prj.conf
│   ├── west.yml             # Project West manifest
│   └── src/main.c
└── app_stm32_dap/           # STM32L432 CMSIS-DAP Debugger & Bridge
    ├── CMakeLists.txt
    ├── Kconfig              # USB and DAP stack configuration
    ├── prj.conf
    ├── app.overlay          # SWD and USB pin mapping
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
* **Binary:** `build/zephyr/zephyr.elf` (Flash: ~43.4 KB, RAM: ~7.5 KB)

### Step 3: Build the STM32 CMSIS-DAP Debugger Firmware
```bash
west build --no-sysbuild -b nucleo_l432kc app_stm32_dap -d build_stm32_dap -p always
```
* **Binary:** `build_stm32_dap/zephyr/zephyr.elf` (Flash: ~59.1 KB, RAM: ~15.3 KB)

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
