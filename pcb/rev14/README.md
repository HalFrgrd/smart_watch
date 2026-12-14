## Main MCU:
- SIWG917
- It can have some GPIO at 3v3 and some at 1v8.
- Dual row QFN that I can fan out easily.
- Some variants have the Matrix Vector Processor (MVP) that I could use for the heart rate algorithm.
- SIWG917M111MGTBA: has MVP, has 8MB flash in package, and has support for an external PSRAM chip.

The https://www.nordicsemi.com/Products/nRF7120 looks good but it is not yet available and it only comes as a compact WLCSP.

### RF front-end configuration
I think if I opted for the simple setup, then I can still use the +18dBm BLE transmitter when needed. I just don't get the the +8dBm BLE transmitter option.



### external PSRAM:
- A compact USON-8 would be good.
- Something with low quiescent current since I'm not sure I could actually use this.
- Need to match up the voltage requirements with the GPIO bank that can be used.

### crystals
Not sure yet.


### GNSS:
- Ublox f11 castellated pad module.
- I can use the f10s until the f11 is available.
- I can solder this myself.
