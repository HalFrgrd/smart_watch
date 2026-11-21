# SmartWatch Firmware & Bring-Up Guide (`rev13`)

This directory contains the audited firmware, custom Zephyr board definition, and reproducible Nix environment for **`pcb/rev13`** based on **nRF Connect SDK v3.4.1 (LTS)** and **Zephyr RTOS 4.4.2**.

---

## 1. System Architecture (`rev13` Copper-Verified)

```
                                               +------------------+
                                               |   USB Type-C     |
                                               | (rev13_usb_shim) |
                                               +---------+--------+
                                                         |
                                              USB 2.0 FS | (PA11 D- / PA12 D+)
                                                         v
+------------------------+  SPI_A (Master)   +--------------------------+
|  U1: HJ-N54_SIP-L15    |<=================>|  U2: STM32L432KBU6       |
|  (Nordic nRF54L15)     |  (SPIM21 / SPI1)  |  (Interface & Debug MCU) |
|                        |                   |                          |
|  - Zephyr RTOS v4.4.2  |  STM32_INT        |  - CMSIS-DAP v2.1 Probe  |
|  - BLE 5.4 / 6.0       |<------------------|  - HSI48 + USB SOF CRS   |
|  - JDI LPM013M126A LCD |  (P1.15 <- PB7)   |  - SPI1 Slave Responder  |
|  - Sensor Fusion       |                   |  - USB DFU Reboot (0x80) |
|  - nPM1300 PMIC Mgmt   |  SWD Debug Lines  |  - High-Z SWD when idle  |
+------------------------+  (PA1/PA2/PB6)    +--------------------------+
       |           |         Pad 28/2/37
       | I2C20     | sQSPI (512 Mbit / 64 MB)
       v           v
+-------------+ +---------------------------+
| I2C Sensors | | U6: W25Q512JVEIQ NOR Flash|
| & PMIC (3V0)| | - P2.00..P2.05 (FLPR MSPI)|
| - nPM1300   | +---------------------------+
| - BMI270    |
|   + BMM150  |
| - SHT41     |
+-------------+
```

### Copper-Verified Pin Mapping (`rev13`)

#### Main MCU (`U1`: `HJSIP HJ-N54_SIP-L15` / `nRF54L15`)
* **Clocks:** Both `32 MHz` HFXO and `32.768 kHz` LFXO (`Pad 12 XL2`, `Pad 34 XL1` left floating externally) are integrated inside the SiP using internal load capacitors (`&lfxo` / `&hfxo`).
* **BLE Antenna:** `Pad 23 (RF)` $\to$ `R7 (0 Ω)` $\to$ `Pad 24 (BOARD_ANT)` internal SiP antenna.
* **SWD Target Port:** `Pad 2 (SWDIO)`, `Pad 28 (SWDCLK)`, `Pad 37 (nRESET)` $\to$ connected to `U2` (`PA2`/`PA1` via `470 Ω` `R16`/`R15`, `PB6` open-drain) and SlickBug header `J4` (`JP2` open by default).
* **Main I2C (`&i2c20`):** `P1.06` (`SDA`, Pad 9), `P1.08` (`SCL`, Pad 10) with `4.7 kΩ` pull-ups `R2`/`R3` to `3V0`:
  * `U8` `nPM1300-QEAA-R` PMIC @ `0x6B`
  * `U5` `Bosch BMI270` 6-axis IMU @ `0x68` (`INT1` = `P1.05` Pad 11)
    * `U9` `Bosch BMM150` magnetometer @ **`0x12`** (`PS=3V0`, `CSB=3V0`, `SDO=GND`) on `BMI270` Auxiliary I2C (`ASDx`/`ASCx` with `4.7 kΩ` `R13`/`R14` to `3V0`)
  * `U3` `Sensirion SHT41-P-NF` Temp/RH sensor @ `0x44`
* **External 64 MB NOR Flash (`U6` `W25Q512JVEIQ` on `&sqspi`):** `P2.00` (`IO3`), `P2.01` (`CLK`), `P2.02` (`IO0`), `P2.03` (`IO2`), `P2.04` (`IO1`), `P2.05` (`CS`).
* **Display (`FPC1` JDI `LPM013M126A` `176×176` 8-Color RGB MIP on `&spi00`):** `P2.06` (`SCLK`), `P2.08` (`SI`), `P2.10` (`SCS` active HIGH), `P1.13` (`DISP`); `EXTCOMIN` (Pin 4) & `EXTMODE` (Pin 8) tied to `GND` (serial VCOM via `M1` = `0x40` at `1 Hz`).
* **WS2812B RGB LEDs (`LED2` $\to$ `LED1`):** `P2.07` (`LED_DATA_IN` via `R8=100 Ω`), powered by switched `3V0_PERIPH_SECONDARY` (`nPM1300` `LDO2` in Load-Switch mode).
* **Magnetic Buzzer (`U7` `CMT-4023S-SMT-TR`):** `P1.09` (`PWM20`) $\to$ `R9=100 Ω` $\to$ `Q1` (`AO3400A`, `R10=100 kΩ` pull-down, `D3` `1N5819WS` flyback diode on `3V0`).
* **Buttons:** `SW_1` (`SW11` = `P0.04` + STM32 `PA3`), `SW_2` (`SW10` = `P1.07` + `D2` cathode $\to$ `nPM1300` `SHPHLD` Pin 15 — **MUST ALWAYS keep `GPIO_PULL_UP`**!), `SW_3` (`SW9` = `P0.00`), `SW_4` (`SW8` = `P0.01`).

---

## 2. Firmware Targets & Building

* **`app/` (`build/`)** — **Primary SmartWatch OS (`nRF54L15`)**: Decoupled `zbus` + `SMF` (`WATCHFACE_IDLE`, `ACTIVE`, `USB_DOCKED`) smartwatch firmware with custom 8-color MIP UI engine (`1/min` `HH:MM` Main Clock Face, `60 FPS` 9-Axis 3D Rotating Cube, and interactive Settings screen with `BLE` `ADV`/`ON`/`OFF`, `SOUND`, `LIGHT`, `HOUR`/`MIN`, and `nrf_fuel_gauge` `SoH` learning).
* **`app_bringup/` (`build_bringup/`)** — **Preserved 9-Stage Hardware Bring-Up & Self-Test Suite (`nRF54L15`)**.
* **`app_stm32_dap/` (`build_stm32_dap/`)** — **Interface & Debug MCU (`STM32L432KBU6`)**: CMSIS-DAP v2.1.0 SWD probe + `SPI_A` slave responder + fail-safe `STOP2` (`~1.1 µA`) battery sleep when USB is unplugged, waking instantly via `PA0` (`EXTI0` $\to$ `NVIC_SystemReset()`) whenever USB is plugged in.

```bash
cd firmware
nix --extra-experimental-features 'nix-command flakes' develop

# 1. Build U2 (STM32L432KBU6) CMSIS-DAP v2 Probe + STOP2 Battery Sleep Firmware
west build --no-sysbuild -b nucleo_l432kc app_stm32_dap -d build_stm32_dap -p always

# 2. Build U1 (nRF54L15) Production SmartWatch OS Firmware
west build --no-sysbuild -b smart_watch/nrf54l15/cpuapp app -d build -p always -- -DBOARD_ROOT=$(pwd)

# 3. (Optional) Build Preserved 9-Stage Hardware Bring-Up Suite
west build --no-sysbuild -b smart_watch/nrf54l15/cpuapp app_bringup -d build_bringup -p always -- -DBOARD_ROOT=$(pwd)
```

---

## 3. Physical Watch Button Controls (`app/`)

Viewing the watch face (`B.Cu`, `LED1` at 12 o'clock, `LED2` at 6 o'clock):
* **Bottom-Right (`SW_4`, `P0.01`)**: Short press cycles screens: **`Clock` $\to$ `3D Cube` $\to$ `Settings` $\to$ `Clock`**.
* **Top-Left (`SW_2`, `P1.07`)**:
  * **Hold (`~0.6 s`)**: Turns on the white cutout LED backlight for **5 seconds** (`+ 50 Hz` VCOM boost) on any screen.
  * **Short press (in `Settings`)**: Scrolls **Up (`▲`)** (with wrap-around).
* **Bottom-Left (`SW_3`, `P0.00`)**:
  * **Short press (in `Settings`)**: Scrolls **Down (`▼`)** (with wrap-around).
  * **Short press (in `3D Cube`)**: Re-centers 3D yaw.
* **Top-Right (`SW_1`, `P0.04`)**:
  * **Short press (in `Settings`)**: Toggles or cycles the selected setting (`BLUETOOTH` `ADV`/`ON`/`OFF`, `SOUND`, `LIGHT 5S`, `SET HOUR`, `SET MIN`, `SOH`/Battery refresh).
  * **Short press (in `3D Cube`)**: Re-centers 3D yaw.

---

## 4. Flashing & Interactive RTT Console Workflow

### Step 1: Flash CMSIS-DAP + `STOP2` Sleep Firmware onto `U2` (`STM32L432KBU6`)
* **Over USB Type-C (No External Probe Needed):**
  1. Enter ST's factory ROM USB DFU bootloader (`0483:df11`) via `python3 scripts/stm32_enter_dfu.py` (or hold `SW_1` LOW for `>= 0.5 s` while plugging in USB-C).
  2. Flash `build_stm32_dap/zephyr/zephyr.bin`:
     ```bash
     dfu-util -d 0483:df11 -a 0 -s 0x08000000:leave -D build_stm32_dap/zephyr/zephyr.bin
     ```
  3. Verify CMSIS-DAP enumeration (`probe-rs list`). When unplugged on battery for `>= 3 s`, `U2` drops into `~1.1 µA` `STOP2` sleep with SWD isolated; plugging USB back in drives `PA0` (`VBUS_3VSAFE`) HIGH and cold-boots `U2` fresh onto USB every time.

### Step 2: Flash & Run SmartWatch OS on `U1` (`nRF54L15`)
```bash
probe-rs run --chip nRF54L15 build/zephyr/zephyr.elf
```
*(Or reconnect without reflashing via `probe-rs attach --chip nRF54L15 build/zephyr/zephyr.elf`.)*

### RTT Developer Commands (`app/` `sw13>` prompt)
* `status` — Live snapshot of SMF power state (`WATCHFACE_IDLE` / `ACTIVE` / `USB_DOCKED`), `VBAT`, `IBAT`, `nrf_fuel_gauge` `SoC %` / `SoH %` / `TTE` / `TTF`, BLE status, active screen, calendar, and `SHT41`.
* `next` / `screen [0..2]` — Cycle or jump directly to `0` (`Clock`), `1` (`3D Cube`), or `2` (`Settings`).
* `ble [adv|on|off]` — Cycle or set BLE mode directly.
* `bl` — Trigger 5-second white cutout backlight.
* `beep` — Play confirmation buzzer chirp.
* `time YYYY-MM-DD HH:MM[:SS]` — Set wall-clock calendar & persist in internal RRAM.
* `btn <1..4> [long]` — Inject virtual button press (`1`=TR, `2`=TL, `3`=BL, `4`=BR).
* `reboot` — Cold-reboot `nRF54L15`.
* `help` — Show command list.
