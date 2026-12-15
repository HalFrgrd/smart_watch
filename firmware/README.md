# SmartWatch Firmware & Architecture Guide (`rev13`)

This directory contains the firmware, custom Zephyr board definition, host UI simulator, and reproducible Nix environment for **`pcb/rev13`** based on **nRF Connect SDK v3.4.1 (LTS)** and **Zephyr RTOS 4.4.2**.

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
* **Display (`FPC1` JDI `LPM013M126A` `176×176` 8-Color RGB MIP on `&spi00`):** `P2.06` (`SCLK`), `P2.08` (`SI`), `P2.10` (`SCS` active HIGH), `P1.13` (`DISP`); `EXTCOMIN` (Pin 4) & `EXTMODE` (Pin 8) tied to `GND` (serial VCOM via `M1` = `0x40`).
* **WS2812B RGB LEDs (`LED2` $\to$ `LED1`):** `P2.07` (`LED_DATA_IN` via `R8=100 Ω`), powered by switched `3V0_PERIPH_SECONDARY` (`nPM1300` `LDO2` in Load-Switch mode).
* **Magnetic Buzzer (`U7` `CMT-4023S-SMT-TR`):** `P1.09` (`PWM20`) $\to$ `R9=100 Ω` $\to$ `Q1` (`AO3400A`, `R10=100 kΩ` pull-down, `D3` `1N5819WS` flyback diode on `3V0`).
* **Buttons (viewing watch face on `B.Cu`, `LED1` at 12 o'clock, `LED2` at 6 o'clock):**
  * `SW_1` (Top-Right): `SW11` = `P0.04` (+ STM32 `PA3`)
  * `SW_2` (Top-Left): `SW10` = `P1.07` (+ `D2` cathode $\to$ `nPM1300` `SHPHLD` Pin 15 — **MUST ALWAYS keep `GPIO_PULL_UP`**!)
  * `SW_3` (Bottom-Left): `SW9` = `P0.00`
  * `SW_4` (Bottom-Right): `SW8` = `P0.01`

### Critical Hardware Safety Invariants (`rev13`)
* **`nPM1300` `BUCK1` & `LDO1`:** Must remain permanently disabled (`BUCK2` provides the main `3V0` rail; `LDO2` in Load-Switch mode gates `3V0_PERIPH_SECONDARY` for the WS2812B LEDs).
* **`SW_2` (`P1.07`) Pull-Up:** Must always keep its internal `GPIO_PULL_UP` enabled so `nPM1300` `SHPHLD` is never allowed to float low.
* **`NRF_TAD` Trace Ports:** Never enable `NRF_TAD->ENABLE`, as trace pins multiplex over `P2.06..P2.10` (used by the MIP display and WS2812B LEDs).

---

## 2. Firmware Architecture & Targets

### Main SmartWatch OS (`app/`)
* **Event Bus (`zbus`):** Decoupled managers publish typed state updates over `zbus` channels (`chan_input`, `chan_time`, `chan_power`, `chan_ble`, `chan_sensor`).
* **Power State Machine (`SMF`):** Manages transitions between `WATCHFACE_IDLE` (ultra-low-power battery idle), `ACTIVE` (interactive user session with inactivity timeout), and `USB_DOCKED` (unconstrained power while `VBUS` is present).
* **Iterable Screen Applets (`WATCH_APP_DEFINE`):** Self-contained screen modules in `app/src/watch_apps/` register via `STRUCT_SECTION_ITERABLE(watch_app_api, ...)` and are sorted and dispatched automatically by `app_mgr`.
* **Reference-Counted Sensor Leases (`sensor_mgr`):** Screens declare required sensor rates via `.sensor_leases`; high-rate IMU/magnetometer polling is only enabled while an active screen holds a lease, dropping back to low-power wearable/suspend modes automatically on exit.
* **Storage & Persistence:** Internal `nRF54L15` RRAM (`zephyr/settings`) stores configuration and bonded BLE keys; a LittleFS partition (`/lfs`) on `U6` (`W25Q512JV`) stores rotating `.jsonl` telemetry logs.

### Targets
* **`app/` (`build/`)** — Primary SmartWatch OS (`nRF54L15`).
* **`app_stm32_dap/` (`build_stm32_dap/`)** — Interface & Debug MCU (`STM32L432KBU6`): CMSIS-DAP v2.1 SWD probe + `SPI_A` slave responder + automatic `STOP2` (`~1.1 µA`) battery sleep when USB is unplugged (waking via `PA0` `EXTI0` $\to$ `NVIC_SystemReset()` on USB plug-in).
* **`app_bringup/` (`build_bringup/`)** — Standalone hardware bring-up and peripheral self-test suite (`nRF54L15`).
* **`sim/`** — Native Linux SDL2 desktop UI simulator that compiles `app/src/ui/` and `app/src/watch_apps/` directly for fast UI iteration and headless screenshot generation (`make -C sim run` / `make -C sim snap`).

```bash
cd firmware
nix develop

# 1. Build U2 (STM32L432KBU6) CMSIS-DAP v2 Probe + STOP2 Battery Sleep Firmware
west build --no-sysbuild -b nucleo_l432kc app_stm32_dap -d build_stm32_dap -p always

# 2. Build U1 (nRF54L15) SmartWatch OS Firmware
west build --no-sysbuild -b smart_watch/nrf54l15/cpuapp app -d build -p always -- -DBOARD_ROOT=$(pwd)

# 3. (Optional) Build Hardware Bring-Up Suite
west build --no-sysbuild -b smart_watch/nrf54l15/cpuapp app_bringup -d build_bringup -p always -- -DBOARD_ROOT=$(pwd)

# 4. (Optional) Build & Run Desktop SDL2 UI Simulator
make -C sim run
```

---

## 3. Flashing & Debugging

### Step 1: Flash CMSIS-DAP Firmware onto `U2` (`STM32L432KBU6`)
1. Enter ST's factory ROM USB DFU bootloader (`0483:df11`) via `python3 scripts/stm32_enter_dfu.py` (or hold `SW_1` LOW for `>= 0.5 s` while plugging in USB-C).
2. Flash `build_stm32_dap/zephyr/zephyr.bin`:
   ```bash
   dfu-util -d 0483:df11 -a 0 -s 0x08000000:leave -D build_stm32_dap/zephyr/zephyr.bin
   ```
3. Verify CMSIS-DAP enumeration with `probe-rs list`.

### Step 2: Flash & Attach to `U1` (`nRF54L15`)
```bash
# Flash and open the SEGGER RTT console
probe-rs run --chip nRF54L15 build/zephyr/zephyr.elf

# Or attach to a running target without reflashing
probe-rs attach --chip nRF54L15 build/zephyr/zephyr.elf
```
An interactive SEGGER RTT developer console is available when attached via `probe-rs`; type `help` in the RTT terminal to see the available debug and inspection commands.



# Recovering after a mid flash problem
```
probe-rs download --chip nRF54L15 --allow-erase-all --disable-double-buffering --speed 1000 build/zephyr/zephyr.elf && probe-rs reset --chip nRF54L15
```