
# Design

- Picoblade battery connector
- 

# Ordering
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

# Assembly
- Mostly assembled by JLCPCB
- The LEDs will be soldered manually upside down through a cutout. And make sure the leds are flush with the back of the pcb so they don't get in the way of the lcd 
- The USB shim should be carefully positioned to align with the cutout in the backplate. It should be held in place by the internal jig while soldering. Make sure you trip the shell legs so they don't poke beyond the shim pcb.
- The buttons need care. Consult the schematic and 3d model.
- Desolder the leads from the lipo to solder on some picoblade connector. Then you can get the right length without excess wire getting in the way.
- The battery connector will need to be trimmed before soldering

