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

## 2. Building Both Firmwares

```bash
cd firmware
nix --extra-experimental-features 'nix-command flakes' develop

# 1. Build U2 (STM32L432KBU6) CMSIS-DAP v2 Probe + Inter-MCU SPI1 Slave Firmware
west build --no-sysbuild -b nucleo_l432kc app_stm32_dap -d build_stm32_dap -p always

# 2. Build U1 (nRF54L15) Hardware Bring-Up & Self-Test Firmware
west build --no-sysbuild -b smart_watch/nrf54l15/cpuapp app -d build -p always -- -DBOARD_ROOT=$(pwd)
```

---

## 3. Step-by-Step Bring-Up & Flashing Workflow

### Step 1: Flash CMSIS-DAP onto `U2` (`STM32L432KBU6`)
* **Method A — Over USB Type-C (No External Probe Needed!):**
  1. On a brand-new `STM32L432KBU6` (`0x08000000 == 0xFFFFFFFF`), ST's hardware **Flash Empty Check** automatically boots into ST's factory ROM USB DFU bootloader (`0483:df11`) on power-up even with `BOOT0` (`R6=10 kΩ`) pulled low.
  2. Plug USB-C into your PC (leave battery disconnected for first power-on) and verify DFU enumeration:
     ```bash
     lsusb | grep -i -E "0483:df11|0d28:0204"
     ```
  3. Flash `build_stm32_dap/zephyr/zephyr.bin`:
     ```bash
     dfu-util -d 0483:df11 -a 0 -s 0x08000000:leave -D build_stm32_dap/zephyr/zephyr.bin
     ```
  4. Verify CMSIS-DAP enumeration:
     ```bash
     probe-rs list
     ```
  *(To re-enter ST ROM USB DFU on future STM32 firmware updates without jumpers: run `python3 scripts/stm32_enter_dfu.py`, or hold `SW_1` while plugging in USB.)*

* **Method B — Via External SlickBug SWD Probe on `J5`:**
  * `J5` (`Pad 1=GND`, `Pad 2=STM32_SWDCLK`, `Pad 3=STM32_SWDIO`, `Pad 4=VCC` via `JP1`). Power the board via USB-C (and bridge `JP1` if your probe requires `VTref`), then run:
    ```bash
    probe-rs download --chip STM32L432KB build_stm32_dap/zephyr/zephyr.elf
    ```

### Step 2: Flash & Run Bring-Up Suite on `U1` (`nRF54L15`) via On-Board CMSIS-DAP
```bash
probe-rs run --chip nRF54L15 build/zephyr/zephyr.elf
```

### Step 3: Re-Run Verification & Interactive RTT Console (No Reflashing!)
Once flashed, reconnect at any time **without erasing or reprogramming Flash**:
```bash
probe-rs attach --chip nRF54L15 build/zephyr/zephyr.elf
```
*(Or trigger a hardware reset from the host with `probe-rs reset --chip nRF54L15`.)*

Inside the `probe-rs` terminal (`sw13>` prompt), type any command + **Enter**:
* `cube` / `3d` — Enter real-time 9-axis (`BMI270` + `BMM150`) 3D Colored Cube mode on a Paper-White background (up to `60 FPS` via `2.00 MHz` Section 6.2 dirty-line DMA, live Accelerometer `m/s²` & Magnetometer `µT` readout below cube; `'c'` or `SW_1` centers yaw, `'q'` or `SW_3`/`SW_4` exits)
* `t` / `test` — Re-run the full 9-stage hardware verification suite on demand
* `s` / `status` — Instant snapshot of `VBAT`, `IBAT`, `VBUS`, `SHPHLD`, `SHT41`, `BMI270`, buttons, and `LDO2` LED rail
* `led` — 1.5 s cutout-safe LED test (`LED2=RED`, `LED1=BLUE` at `< 2 mW`), then disables `LDO2` (`0.00 mW`)
* `btns` — Read `SW_1..SW_4` GPIOs + `nPM1300` `SHPHLD` pin status (`0x0B05`)
* `pmic` / `imu` / `flash` / `stm32` / `lcd` / `beep` — Re-test individual subsystems
* `live` — Toggle continuous 5-second `[LIVE]` sensor stream ON/OFF
* `reboot` — Cold-reboot `nRF54L15`
* `h` / `help` — Print command menu
