### IMU sensors
**BMX160**: 
- 1.7-3.6v.
- 5gbp https://detail.tmall.com/item.htm?spm=a230r.1.14.144.63d67d7dzMkJfH&id=39231893708&ns=1&abbucket=17


### Environmental sensors


### USB connector
https://github.com/Pinuct/Eagle_PCB_USB_connectors


### LDO
https://training.ti.com/ldo-basics-quiescent-current#:~:text=Thus%20quiescent%20current%2C%20or%20IQ,still%20connected%20to%20the%20system.
https://www.mouser.co.uk/Search/Refine?Ntk=P_MarCom&Ntt=125988983


### HJ-840 / nrf52840 Configuration

https://infocenter.nordicsemi.com/index.jsp?topic=%2Fps_nrf52840%2Fpower.html&cp=3_0_0_4_2_7_1&anchor=unique_1179047869
In terms of power supply, we can use VDD and VDDH.
VDDH can take up to 5.5V (min of 2.5) whereas VDD can only take max 3.6V (min 1.7) input.
If VDDH pin is used as the main power supply, the device is in High Voltage mode.
In High Voltage mode, the no input should be provided on VDD.
There are two main supply regulator stages REG0 and REG1.
Each regulator contains an LDO and a Buck Regulator (DC/DC).
Only one of them can be used.
The DC/DC is a more efficient choice but requires more parts so LDO is used.

In High Voltage mode, the output of REG0 becomes the input to REG1.
In Normal mode, VDD is the input to REG1 and only REG1 is used.
REG1 powers the internal system on 1.3V.
If HV is used, the output voltage of REG0 can be controlled using the REGOUT0 register.
VDD output voltage is configured in REGOUT0 and by default it is 1.8V.
We can power external circuitry using VDD.
Additionally, GPIO would then output the level specified in REGOUT0.
I think this is how to interface with 1.8V sensors like (ICM-20948) without level shifters.

**USB supply**
When using the USB peripheral 5V must be supplied to VBUS.

VBUS only powers the USB peripherals. 
So there needs to be another power source to power the rest of the module.

https://devzone.nordicsemi.com/f/nordic-q-a/67928/can-supply-power-through-vdd-and-vbus-together
https://devzone.nordicsemi.com/f/nordic-q-a/19820/nrf52840-usb-power


I am trying to use the least amount of external parts.

Three power sources:
- Coin cell
- USB
- Debugger

USB is connected to VBUS and through a diode to VDDH.
The battery is connected directly to VDDH.
Debugger VCC is connected directly to VDD.

When only the USB is connected, the microcontroller goes into High Voltage mode since VDDH is powered at 5V.

When only the battery is connected, VBUS is floating, VDDH is powered at the battery voltage (say 3.7V), and VDD is as REGOUT0.

When only the debugger is connected, be in Normal mode except VDDH would be floating.
According to https://devzone.nordicsemi.com/f/nordic-q-a/44278/nrf52840-normally-supplied-via-vddh---can-it-be-supplied-just-via-vdd-for-swd-programming-without-connecting-vdd-and-vddh-together , leaving VDDH floating is ok for a bit. 
How long is a bit?

This https://devzone.nordicsemi.com/f/nordic-q-a/59711/normal-mode-power-handling-of-vddh says leaving VDDH floating can affect the start up of Normal mode.


We can just disable the usb peripheral. I think this even disables the regulator.
Assume that the usb is disabled by default now.
The board would still be powered through the VBUS to VDDH connection. 
So it would be powered and it could detect if one of the buttons is held down during start up.
If the button is being held down, then the usb peripheral is turned back on.
Perhaps a safety resistor between VBUS and VDDH. Circuit configuration no. 1 schematic


### PMIC
Ideal IC:
- Switch from battery to USB when USB is available.
- Charge battery when USB is plugged in.
- Reverse polarity protection.
- Low quiescent current.
- Reverse polarity protection on debugging. (Could treat usb and debugging as one source?)

PMIC:
https://www.analog.com/en/parametricsearch/11451#/&qsfv=chem|_vmax|_icharge|&ps5=|20-Lead%20QFN%20(3mm%20x%203mm%20x%200.75mm%20w/%20EP)|20-Lead%20QFN%20(3mm%20x%204mm%20x%200.75mm%20w/%20EP)|20-Lead%20TSSOP%20w/%20EP|22-Lead%20DFN%20(6mm%20x%203mm%20w/%20EP)|24-Lead%20QFN%20(4mm%20x%204mm%20x%200.75mm%20w/%20EP)|28-Lead%20QFN%20(4mm%20x%204mm%20x%200.75mm%20w/%20EP)|28-Lead%20QFN%20(4mm%20x%205mm%20x%200.75mm%20w/%20EP)|38-Lead%20QFN%20(4mm%20x%206mm%20x%200.75mm%20w/%20EP)|44-Lead%20QFN%20(4mm%20x%207mm%20x%200.75mm%20w/%20EP)&sort=s5,asc&p5574=5.1|10
https://www.analog.com/en/products/ltc3554.html#product-overview

https://www.mouser.co.uk/datasheet/2/268/20002090C-1223734.pdf

https://www.mouser.co.uk/datasheet/2/389/dm00496177-1799318.pdf

https://www.ti.com/lit/ds/symlink/bq24232.pdf?ts=1623913540530&ref_url=https%253A%252F%252Fwww.ti.com%252Fproduct%252FBQ24232


### LCD connector
https://www.youtube.com/watch?v=Xqly1rXbZTk&ab_channel=MuxallOpenIoT
No need for a connector even though there is a stiffener.

Called hot bar soldering.

https://designspark.zendesk.com/hc/en-us/community/posts/360024838014-FPC-Ribbon-Cable-for-surface-mount-PCB

https://www.amadaweldtech.eu/knowlegde-base/hot-bar-reflow-soldering

### Reverse polarity protection

Diodes decrease voltage normally by quite a bit.
MOSFETs are a better idea.

**MOSFETs**

Gate, drain and source pins.
Gate voltage means voltage between gate and source (V<sub>GS</sub>).

**Types of MOSFET**

Four types of MOSFET:
- N-Channel Depletion mode MOSFET
- P-Channel Depletion mode MOSFET
- N-Channel Enhancement mode MOSFET
- P-Channel Enhancement mode MOSFET

N-Channel MOSFET: MOSFET switch between drain and source will remain open until a gate voltage is provided.
P-Channel MOSFET: Switch will remain closed until a gate voltage is provided.

Enhancement mode MOSFET: Gate voltage should be positive and there is a threshold above which it completely turns on.
Depletion mode MOSFET: Gate voltage can be either positive or negative and it never turns on completely.

N-Channel Enhancement is the most common.

**MOSFET as a switch**

When V<sub>GS</sub> is positive, the switch from drain and source will be closed.
Gate should be pulled to source by a 10k resistor to keep gate voltage normally at 0V.
A current limiting resistor is a good idea to sotp a high inrush of current to through the gate.

**MOSFET reverse polarity protection**

P-channel MOSFET:
https://www.youtube.com/watch?v=IrB-FPcv1Dc&ab_channel=Afrotechmods

Power loss in this configuration is determined by R<sub>DS(on)</sub> (resistance across drain and source) and the current of the device.
Switching losses are negligible since a battery is only put in once.


### Buzzer

Going to reuse the inductor on the watch already.


## BLE
https://learn.adafruit.com/introduction-to-bluetooth-low-energy/gap

### **GAP Generic access profile**:
Contorls connections and advertising.

Advertising send out an **Advertising Data** payload containing 31 bytes of data.
Central devices can additionally request a **Scan Response** payload also of 31 bytes. 
This might contain information like a device name.

Once they connect, a central and peripheral device can share more data using GATT services and characteristics.
If the peripheral must send data to multiple devices, you can keep it in advertising mode and send data on the advertising payloads.
This is known as **Broadcasting**.

Connections are exclusive, a peripheral can only form a proper connectoin with one central.
Central devices can have multiple connections.

### **GATT (Generic Attribute Profile)**:
Defines the way that two BLE devices transfer data back and forth.
This is defined by two concepts, Services and Characteristics.

The peripheral is known as the **GATT Server**.
The central is known as the **GATT Client**.
The central connects to the server on a regular interval.
This interval is not definite though.

The peripheral (GATT Server) has an **Attribute Protocol (ATT)** simple lookup table that contains Services, Characteristics and related data using 16-bit IDs for each entry.

GATT transactions are based on Profiles, Services and Characteristics.
Profiles can contain multiple Services and Services can contain multiple Characteristics.

**Profiles**: Profiles don't actually exist on the BLE peripheral.
They are a pre-defined collection of Services that the Bluetooth Special interest group or the peripheral designers have defined.
For instance, the Heart Rate Profile contains the Heart Rate Service and the Device Information Service.

**Services**: Services are useful for break up data.
Each one contains Characteristics.
Services use 16-bit UUID's for offical BLE services or 128-bit UUID's for custom services.
For instance, the Heart Rate Service has UUID 0x180D and contains up to 3 characteristics.

**Characteristics**: Encapsulate a datapoint. 
Might be an array of data like XYZ values for an accelerometer.
These two have a UUID.



[00:00:05.052,795] <info> app: Connection between: 38 and 24
[00:00:06.511,169] <info> app: Connection between: 10 and 23
[00:00:06.581,604] <info> app: Connection between: 10 and 47
[00:00:06.641,967] <info> app: Connection between: 10 and 27
[00:00:06.732,299] <info> app: Connection between: 10 and 8
[00:00:10.037,902] <info> app: Connection between: 23 and 10
[00:00:10.178,222] <info> app: Connection between: 23 and 47
[00:00:10.238,586] <info> app: Connection between: 23 and 27
[00:00:10.328,918] <info> app: Connection between: 23 and 8
[00:00:10.489,074] <info> app: Connection between: 42 and 10
[00:00:13.184,753] <info> app: Connection between: 47 and 10
[00:00:13.265,136] <info> app: Connection between: 47 and 23
[00:00:13.385,437] <info> app: Connection between: 47 and 27
[00:00:13.475,769] <info> app: Connection between: 47 and 8
[00:00:13.636,047] <info> app: Connection between: 2 and 10
[00:00:13.716,369] <info> app: Connection between: 2 and 23
[00:00:15.884,521] <info> app: Connection between: 27 and 10
[00:00:15.964,843] <info> app: Connection between: 27 and 23
[00:00:16.035,217] <info> app: Connection between: 27 and 47
[00:00:16.175,537] <info> app: Connection between: 27 and 8
[00:00:16.335,815] <info> app: Connection between: 30 and 10
[00:00:16.416,137] <info> app: Connection between: 30 and 23
[00:00:16.486,511] <info> app: Connection between: 30 and 47
[00:00:19.931,640] <info> app: Connection between: 8 and 10
[00:00:20.012,023] <info> app: Connection between: 8 and 23
[00:00:20.082,397] <info> app: Connection between: 8 and 47
[00:00:20.142,761] <info> app: Connection between: 8 and 27
[00:00:20.382,934] <info> app: Connection between: 4 and 10
[00:00:20.463,317] <info> app: Connection between: 4 and 23
[00:00:20.533,630] <info> app: Connection between: 4 and 47
[00:00:20.594,055] <info> app: Connection between: 4 and 27


## Connecting to Android
Android doesn't have a builtin method of sending notifications to a smartwatch.
Apple has the ANCS. There is a nordic example using this.
For Android, use Gadgetbridge.
Seems like gadgetbridge uses the name of the device in the advertising data to determine whether or not it should connect.
For instance, the Nordic BLE UART example with name "Espruino P8" works.
https://gitter.im/nRF51822-Arduino-Mbed-smart-watch/Lobby?at=5f5f1206ce5bbc7ffdc3743f https://www.espruino.com/Gadgetbridge