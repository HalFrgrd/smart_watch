

Difficulties:

Having trouble getting pins to work.
I think this could be to do with the devicetree using certain pins for other tasks.

I might need to set one pin floating (`GPIO_DISCONNECTED`) if a button is connected to two pins.

Setting NFC pins as GPIO.
Stored in `UICR — User information configuration registers`.
Seems like these registers can be stored between times.

The UICR nfc register wasn't getting set!
If we run `nrfjprog --memrd 0x00FF8028` we get `0xFFFFFFFF`.
`0x00FF8000` is the UICR start range from the nrf53 manual.
`0x28` is the offset.
I wrote the desired value `nrfjprog --memwr 0x00FF8028 --val 0xFFFFFFFE`.
Then when I debugged, it seemed like the register wasn't changing, it stayed `0x0xFFFFFFFE`.
And I can control those gpios now!


nrfjprog -e

nrfjprog --memrd 0x00FF8028          
0x00FF8028: FFFFFFFF                              |....|

Flashing using nrfconnect vscode.

nrfjprog --memrd 0x00FF8028
0x00FF8028: FFFFFFFF                              |....|

NFC GPIO pins don't turn on, voltage reads 0 and other pins read 1.

nrfjprog --memwr 0x00FF8028 --val 0xFFFFFFFE
Parsing parameters.
Writing.

nrfjprog --memrd 0x00FF8028                 
0x00FF8028: FFFFFFFE                              |....|

NFC GPIO pins turn on, voltage reads 3v.


Good notes on cpuapp vs cpuapp_ns.
https://devzone.nordicsemi.com/nordic/nordic-blog/b/blog/posts/an-introduction-to-trusted-firmware-m-t-m#mcetoc_1gc9ihpcd0
https://devzone.nordicsemi.com/f/nordic-q-a/85003/type-of-project-cpuapp-cpuapp_ns-cpu_net
Gist of it is non_secure means that there are two partitions, secure and non-secure.
Normal cpuapp will only have one partition.
"Therefore, it is more secure to build for non-secure boards, such as nrf9160dk_nrf9160_ns".
Very confusing.

https://metebalci.com/blog/hello-trustzone/

### Build notes
prj_minimal.conf tries to turn off a lot of settings. 
This might cause an issue. https://github.com/zephyrproject-rtos/zephyr/issues/20666
Choose between prj and prj_minimal in the build configuration part.

Seems like `nrfjprog --recover` only does one core?
If there a problems detecting the board, try running recover.

If the device isn't showing anything on nrf terminal over rtt, try with JlinkRTTviewer. 
Restart vscode. Maybe delete build folder.
You can look in `zephyr/zephyr.map` and search for `.bss._SEGGER_RTT` to find the segger address.

### Bluetooth
The application core is the Host.
The network core is the Controller. 
The Controller deals with the radio hardware, real-time protocol (link layer), guarantees data delivery. 
The host and the controller communicate using the Host Controller Interface protocol.
This can be implemented over UART, USB, SPI.
Makes it easy to combine hosts and controllers from different vendors.
For the nrf53, the network and application core can communicate using shared memory.
This data exchange is dealt with by Open Asymmetric Multi-Processing.

When the host and controller are on the same chip (like nrf53) and use shared memory, HCI is not specified so the vendor can design a tailored protocol.

Errors sending commands: https://devzone.nordicsemi.com/f/nordic-q-a/90152/how-to-correctly-set-mtu-size-in-nordic-connect-sdk-v2-0
Seems fine with smaller commands, but once >=23 bytes ish then there is a problem.
This is the MTU (maximum transmission unit) so I haven't set it up for the right length.


There are multiple DCDC modes.
One general, one for app cpu, one for network cpu.
ISP2053 has the app and network one. ISP2053 test board has all three.
Rev8 board doesn't have the general one.



### TODO:
- Battery monitor
- Buzzer: need to the correct inductor
- 3d printed structure to better align screen and buttons.
- World time screen
- Maybe rethink ui: allow for forwards and backwards.
- Get BMA400 working.
- Consider power management
    - How aggressive is the sleeping
- Apple notifications.
- Try the AE-1200WH
    - Adapt pcb
    - get a pcb for the front cutout
- Improve PCB
    - Front pads for the buttons
    - consider how pcb will fit into the case.
    - No need for USB D+ and USB D-
    - Maybe just use USB as SWD and use the vertical micro usb.
- Test backlight
- Get tube times
- Crypto prices
- Wind direction
- OTA DFU
- Some real time graphs, maybe an accelerometer three arrows at 60 fps.
