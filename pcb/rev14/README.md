# Main PCB
0.8mm.
With impedance controlled stackup: 
ENIG.

## Main MCU:
- SIWG917
- It can have some GPIO at 3v3 and some at 1v8.
- Dual row QFN that I can fan out easily.
- Some variants have the Matrix Vector Processor (MVP) that I could use for the heart rate algorithm.
- SIWG917M111MGTBA: has MVP, has 8MB flash in package, and has support for an external PSRAM chip.
- It has some audio related peripherals that I could use for speaker / microphone.

The https://www.nordicsemi.com/Products/nRF7120 looks good but it is not yet available and it only comes as a compact WLCSP.

### RF front-end configuration
I think if I opted for the simple setup, then I can still use the +18dBm BLE transmitter when needed. I just don't get the the +8dBm BLE transmitter option.

### external PSRAM:
- A compact USON-8 would be good.
- Something with low quiescent current since I'm not sure I could actually use this.
- Need to match up the voltage requirements with the GPIO bank that can be used.
- It probably won't always be in use so I can put it on a 1v8 npm1300 switch.

### crystals
Not sure yet.

## Power
npm1300 qfn.
But it only outputs max of 200mA on the buck outputs.
The SiWG917 can have a peak current of 400mA for WiFi transmit.

- nPM1300 VSYS:
  - This is what comes from the battery or USB and feeds the BUCKNs
- nPM1300 BUCK1:
  - 1v8
  - This powers some of the SiWG917 GPIOs, PSRAM, nRF9151 gpio, esim.
- nPM1300 BUCK2:
  - 3v0 (or 3v3?)
  - This powers some of the SiWG917 GPIOs and display.
- nPM1300 LDSW1 / LDSW2:
  - Could have the GNSS chip on one.
  - Backlight maybe?

External 3v3 BUCK that can handle 500mA.
- Feeds the SiWG917 PA2G_AVDD.
- Maybe the TPS631000DRLR?

Perhaps a real coulomb counter: MAX17262REWL?

## Interface MCU
I have 4 STM32L432KBU6TR from the rev13. It seems to work well.
I might even have to use this for some stuff if the main MCU is short on pins.

## GNSS:
- Ublox f11 castellated pad module.
- I can use the f10s until the f11 is available.
- I can solder this myself.

## LTE-M and NTN
- nrf9151
- Need to make sure to the use the correct silicone to be able to use NTN.

### esim
There is software sim stuff but I think adding eSim if there is room is sensible.


## Display
Probably the LPM013M126C.
The backlit version of the LPM013M126A.

## Passives
I think with the Standard PCBA service, I can use 0201.
Some ones might have to be 0603 to guarantee quality like larger capacitors.
Inductors will probs be 0805.

## RTC
Maybe a good idea so that we can keep time between firmware resets.
RV-3032-C7-32.768KHZ-2.5PPM-TA-QA can be powered directly off of VBAT and uses 160nA.
Or another option is to provide the stm32 with a 32khz crystal so that it keeps track of the time during flashes / crashes of the main MCU.

## Antenna tuning
IPEX MHF4 probably the best to use so I can tune it in place.

## Magnetometer
I have 2 BMM150 in my parts library.

## Accelerometer / Gyroscope
I'm thinking of having 2.
- One that is low power and always on. like the LIS2DUXS12 (not LIS2DUX12)
- And one cooler one like the BHI385.

## Temp humid sensor
For internal monitoring.
SHT4x looks good.

## Haptic motor

### Haptic driver IC
- DRV2605LDGSR is quite big.
- DRV2625YFFR is a 1.5mm x 1.5mm 9 ball WLCSP. I don't need to route out the center pad so I can use it.

### Motor:
- https://www.vybronics.com/products/linear-lra-vibration-motors
- VLV041035L-FP249: 10 x 4 x 3.5 mm | 1.8 Vrms | 250hz | LRA Z-Axis | Vibration Force (Grms): 	1.40
- VLV051240L-FP188: 12 x 4.5 x 4 mm | 1.8 Vrms | 235hz | LRA Z-Axis | Vibration Force (Grms): 	2.60

## Speaker
AS01508MS-SC14-WP: IPX8 | 2.3mm x 6mm x 15mm

How do I drive it:
- I need an audio amplifier MAX98357AEWL+T C2682619


# Front, beneath acrylic display
Light sensor, gesture sensor.
RBG led?
Capacitive sensing? I can use Qvar from the main board's LIS2DUXS12.


# USB PCBs
I'm looking at:
USB: CX90BW-16P1


# External side wet PCBs
2x3mm push switch.

ILPS28QSW. It seems better than the BMP585 (better water depth gauging).
LPS28DFW is also very similar. ILPS28QSW has Qvar. that is the main difference.

LED torch?


# Internal side dry PCB
One microphone on each one.
BME690



# Battery
The Garmin Epix gen 2 has a large, high density battery.

# Health PCB
Analog front end:
- ADPD4101BCBZR7
- It is a compact WLCSP but I can fan it out on a 4 layer standard pcb without tiny vias or capped vias.

LEDs
- SFH 7018A_C28598189
- Should I consider more wavelengths?

Skin temperature:
- The IC should be on an isolated island that is thermally coupled to the skin contact (copper pads or thermal material).
