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


## Connecting to Android
Android doesn't have a builtin method of sending notifications to a smartwatch.
Apple has the ANCS. There is a nordic example using this.
For Android, use Gadgetbridge.
Seems like gadgetbridge uses the name of the device in the advertising data to determine whether or not it should connect.
For instance, the Nordic BLE UART example with name "Espruino P8" works.
https://gitter.im/nRF51822-Arduino-Mbed-smart-watch/Lobby?at=5f5f1206ce5bbc7ffdc3743f https://www.espruino.com/Gadgetbridge