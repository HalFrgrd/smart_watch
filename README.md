
# Rev 13

This one fits inside of an AE1200 case.

## Design

- Picoblade battery connector
- 

## Ordering
- Main pcb from JLCPCB: 0.8mm, ENIG, no paricular stackup.
- USB shim pcb: 0.8mm, 2 layer

Non PCB assembled parts that you need to get seperately:
- AE1200 (or a SKMEI fake)
- Buttons
- LEDs 
- Display (LPM013M126A)
- Battery
- Battery male and female connectors
- Pogo pin for the backplate
- Buzzer (I had my own but LCSC do stock it.)


## Assembly
- Mostly assembled by JLCPCB
- The LEDs will be soldered manually upside down through a cutout. And make sure the leds are flush with the back of the pcb so they don't get in the way of the lcd 
- The USB shim should be carefully positioned to align with the cutout in the backplate. It should be held in place by the internal jig while soldering. Make sure you trip the shell legs so they don't poke beyond the shim pcb.
- The buttons need care. Consult the schematic and 3d model.
- Desolder the leads from the lipo to solder on some picoblade connector. Then you can get the right length without excess wire getting in the way.
- The battery connector will need to be trimmed before soldering


### Step by step


#### Filing and sanding the stainless steel backplate
It was a bit rough so with a small file tidy up the usb c port chamfer.

Then I started with 240 grit sandpaper sanding the mating face of the backplate. Figure of 8 shape.
One corner looked to have wrapped a tiny bit and quickly came down to 1.34mm (model was 1.4mm.)


#### Solder the USB C connector to the shim

Pick a USBC shim that has good castellated pads.
Tin the pcb.
Maybe trim the usb c shim legs.
Inspect the tinning. make sure they all look uniform and good.
Put some flux down.
Put usb c on to pcb.
Solder one of hte legs so that you can see it reflow and use that as a proxy of the under pads reflowing.

Using the MHP30.
We can adjust target temp on the fly.
the goal is 140c for 45-60 secs. we can ramp up slowly to it.
Then we ramp up to 220 for leaded sodler or 250 for unleaded.
Wait until you see the leg solder reflow. very lightly touch the top.
Maybe don't push it down from the top, that might create shorts.
exit heating mode and let the temp go down. leave it for 2-3 mins then once it is below 150 remove it.

Then solder the remaining legs. When soldering the legs, solder it from the top not the bottom.
The bottom should be flushso that it sits perfectly flat on the main board.

Then I test it with a usb c breakout tester. Test for shorts and test for connection.

#### Soldering usb shim to the main board
Important: I would increase the spacing of the pads for the next revision to make them easier to solder and less likely to bridge.

Use the soldering jig 3d printed part.
Solder the front two joints while everything is in place in the watch and lining up nicely.
Remove it from the jig and watch case and solder the rest.
Test for shorts.

#### Initial bring up
Test the main board for shorts.
Plug in usb c. Check that the voltage between the buck and GND is 3V.

`lsusb` should show and STM device in DFU mode. (No programmer needed since STM32 comes with a USB DFU bootloader from the factory!)

`sudo dfu-util -d 0483:df11 -a 0 -s 0x08000000:leave -D build_stm32_dap/zephyr/zephyr.bin`

```bash
probe-rs list
The following debug probes were found:
[0]: SmartWatch CMSIS-DAP -- 0d28:0204-0:39363830313551100001003A (CMSIS-DAP)

probe-rs run --chip nRF54L15 build/zephyr/zephyr.elf

```



## notes
the 1.20mm backplate was 1.27mm thick. Measure in a few places. Likely due to roughness.
