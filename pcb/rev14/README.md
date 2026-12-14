# Main PCB
0.8mm.
Need to pick a stackup.
Probably pick ENIG.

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

## Magnetometer
I have 2 BMM150 in my parts library.

## Accelerometer / Gyroscope
The BMI270 is good. I use it in rev13.
But would it be good to have something more configurable?
Some can be programmed and run your own code on them.
Or perhaps there is a lower power version.


# Health PCB
Analog front end:
- ADPD4101BCBZR7
- It is a compact WLCSP but I can fan it out.

LEDs
- SFH 7018A_C28598189
- Should I consider more wavelengths.

Skin temperature:
- Im planning to mount this one upside down so that it contacts a metal skin contact.
- Maybe this is silly.

# Backplate PCBs
I'm looking at:
USB: CX90BW-16P1
Speaker: AS01508MS-SC14-WP


# External side wet PCBs
2x3mm push switch.
BME690
LED torch?

# Internal side dry PCB
One microphone on each one.


# Front, beneath acrylic display
Light sensor, gesture sensor.
Capacitive sensing?

# Battery
The Garmin Epix gen 2 has a large, high density battery.

