EESchema Schematic File Version 4
EELAYER 30 0
EELAYER END
$Descr A4 11693 8268
encoding utf-8
Sheet 1 1
Title ""
Date ""
Rev ""
Comp ""
Comment1 ""
Comment2 ""
Comment3 ""
Comment4 ""
$EndDescr
$Comp
L halfr_kicad_symbols:HRO-TYPE-C-31-M-12-nrfmicro USB1
U 1 1 610AC3D5
P 1550 3000
F 0 "USB1" H 1383 3797 60  0000 C CNN
F 1 "HRO-TYPE-C-31-M-12-nrfmicro" H 1383 3691 60  0000 C CNN
F 2 "halfr_kicad_footprints:HRO-TYPE-C-31-M-12" H 1550 3000 60  0001 C CNN
F 3 "" H 1550 3000 60  0001 C CNN
	1    1550 3000
	1    0    0    -1  
$EndComp
$Comp
L Connector_Generic:Conn_01x01 J6
U 1 1 6105EB14
P 4350 2600
F 0 "J6" H 4430 2642 50  0000 L CNN
F 1 "Conn_01x01" H 4100 2500 50  0000 L CNN
F 2 "halfr_kicad_footprints:5331_BATT_CONNECTOR" H 4350 2600 50  0001 C CNN
F 3 "~" H 4350 2600 50  0001 C CNN
	1    4350 2600
	1    0    0    -1  
$EndComp
$Comp
L Connector_Generic:Conn_01x01 J7
U 1 1 6105F2DF
P 4350 2850
F 0 "J7" H 4430 2892 50  0000 L CNN
F 1 "Conn_01x01" H 4100 2750 50  0000 L CNN
F 2 "halfr_kicad_footprints:5331_BATT_CONNECTOR" H 4350 2850 50  0001 C CNN
F 3 "~" H 4350 2850 50  0001 C CNN
	1    4350 2850
	1    0    0    -1  
$EndComp
$Comp
L Connector_Generic:Conn_01x01 J9
U 1 1 6105F422
P 4900 2600
F 0 "J9" H 4980 2642 50  0000 L CNN
F 1 "Conn_01x01" H 4700 2500 50  0000 L CNN
F 2 "halfr_kicad_footprints:5331_BATT_CONNECTOR" H 4900 2600 50  0001 C CNN
F 3 "~" H 4900 2600 50  0001 C CNN
	1    4900 2600
	-1   0    0    -1  
$EndComp
$Comp
L Connector_Generic:Conn_01x01 J8
U 1 1 6105F53B
P 4900 2850
F 0 "J8" H 4980 2892 50  0000 L CNN
F 1 "Conn_01x01" H 4700 2750 50  0000 L CNN
F 2 "halfr_kicad_footprints:5331_BATT_CONNECTOR" H 4900 2850 50  0001 C CNN
F 3 "~" H 4900 2850 50  0001 C CNN
	1    4900 2850
	-1   0    0    -1  
$EndComp
Text GLabel 3150 2100 2    50   Input ~ 0
VBUS
Text GLabel 2000 3100 2    50   Input ~ 0
USB_D+
Text GLabel 2000 2950 2    50   Input ~ 0
USB_D-
Text GLabel 4150 2600 0    50   Input ~ 0
USB_D+
Text GLabel 5100 2600 2    50   Input ~ 0
USB_D-
Text GLabel 3850 2850 0    50   Input ~ 0
VBUS
Wire Wire Line
	1650 3650 2950 3650
Wire Wire Line
	1650 3550 2950 3550
Wire Wire Line
	2950 3550 2950 3650
Wire Wire Line
	1650 2450 2950 2450
Wire Wire Line
	2950 2450 2950 2750
Connection ~ 2950 3550
NoConn ~ 1650 2650
NoConn ~ 1650 3250
Wire Wire Line
	1650 2850 1850 2850
Wire Wire Line
	1850 2850 1850 2950
Wire Wire Line
	1850 3050 1650 3050
Wire Wire Line
	1850 2950 2000 2950
Connection ~ 1850 2950
Wire Wire Line
	1850 2950 1850 3050
Wire Wire Line
	1650 2950 1750 2950
Wire Wire Line
	1750 2950 1750 3100
Wire Wire Line
	1750 3150 1650 3150
Wire Wire Line
	2000 3100 1750 3100
Connection ~ 1750 3100
Wire Wire Line
	1750 3100 1750 3150
$Comp
L Device:R R10
U 1 1 610F6781
P 2450 2750
F 0 "R10" V 2350 2750 50  0000 C CNN
F 1 "5.1K" V 2450 2750 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 2380 2750 50  0001 C CNN
F 3 "~" H 2450 2750 50  0001 C CNN
	1    2450 2750
	0    1    1    0   
$EndComp
$Comp
L Device:R R11
U 1 1 610F7020
P 2450 3350
F 0 "R11" V 2350 3350 50  0000 C CNN
F 1 "5.1K" V 2450 3350 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 2380 3350 50  0001 C CNN
F 3 "~" H 2450 3350 50  0001 C CNN
	1    2450 3350
	0    1    1    0   
$EndComp
Wire Wire Line
	2600 2750 2950 2750
Connection ~ 2950 2750
Wire Wire Line
	2950 2750 2950 3350
Wire Wire Line
	2600 3350 2950 3350
Connection ~ 2950 3350
Wire Wire Line
	2950 3350 2950 3550
Wire Wire Line
	2300 2750 1650 2750
Wire Wire Line
	1650 3350 2300 3350
Text GLabel 4450 2050 0    50   Input ~ 0
USB_D+
Text GLabel 4450 2150 0    50   Input ~ 0
USB_D-
$Comp
L Device:R R12
U 1 1 611259A5
P 3050 2300
F 0 "R12" V 3150 2300 50  0000 C CNN
F 1 "4k7" V 3050 2300 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 2980 2300 50  0001 C CNN
F 3 "~" H 3050 2300 50  0001 C CNN
	1    3050 2300
	1    0    0    -1  
$EndComp
Wire Wire Line
	3050 2450 3050 2550
Wire Wire Line
	3050 3650 2950 3650
Connection ~ 2950 3650
Wire Wire Line
	1650 3450 3050 3450
Wire Wire Line
	3050 2550 3050 3450
Connection ~ 3050 2550
Wire Wire Line
	3050 2100 3050 2150
Wire Wire Line
	1650 2550 3050 2550
Wire Wire Line
	3050 2100 3150 2100
Wire Notes Line
	400  1450 6400 1450
Wire Notes Line
	6400 1450 6400 4150
Wire Notes Line
	6400 4150 400  4150
Wire Notes Line
	400  4150 400  1450
Text Notes 450  1550 0    50   ~ 0
Adapter board
$Comp
L Connector_Generic:Conn_01x04 J10
U 1 1 6112504C
P 4650 1950
F 0 "J10" H 4730 1942 50  0000 L CNN
F 1 "Conn_01x04" H 4730 1851 50  0000 L CNN
F 2 "Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical" H 4650 1950 50  0001 C CNN
F 3 "~" H 4650 1950 50  0001 C CNN
	1    4650 1950
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR0101
U 1 1 61066BDF
P 3050 3650
F 0 "#PWR0101" H 3050 3400 50  0001 C CNN
F 1 "GND" V 3055 3522 50  0000 R CNN
F 2 "" H 3050 3650 50  0001 C CNN
F 3 "" H 3050 3650 50  0001 C CNN
	1    3050 3650
	0    -1   -1   0   
$EndComp
$Comp
L power:GND #PWR0102
U 1 1 61066F78
P 5100 2850
F 0 "#PWR0102" H 5100 2600 50  0001 C CNN
F 1 "GND" V 5105 2722 50  0000 R CNN
F 2 "" H 5100 2850 50  0001 C CNN
F 3 "" H 5100 2850 50  0001 C CNN
	1    5100 2850
	0    -1   -1   0   
$EndComp
$Comp
L power:GND #PWR0103
U 1 1 610674C5
P 4450 1950
F 0 "#PWR0103" H 4450 1700 50  0001 C CNN
F 1 "GND" V 4455 1822 50  0000 R CNN
F 2 "" H 4450 1950 50  0001 C CNN
F 3 "" H 4450 1950 50  0001 C CNN
	1    4450 1950
	0    1    1    0   
$EndComp
$Comp
L Jumper:SolderJumper_2_Bridged JP1
U 1 1 610848A9
P 4000 2850
F 0 "JP1" H 4000 3100 50  0000 C CNN
F 1 "SolderJumper_2_Bridged" H 4200 3000 50  0000 C CNN
F 2 "Jumper:SolderJumper-2_P1.3mm_Bridged2Bar_Pad1.0x1.5mm" H 4000 2850 50  0001 C CNN
F 3 "~" H 4000 2850 50  0001 C CNN
	1    4000 2850
	-1   0    0    1   
$EndComp
$Comp
L Connector_Generic:Conn_01x01 J1
U 1 1 610864A2
P 4350 3400
F 0 "J1" H 4430 3442 50  0000 L CNN
F 1 "Conn_01x01" H 4150 3300 50  0000 L CNN
F 2 "halfr_kicad_footprints:5331_BATT_CONNECTOR" H 4350 3400 50  0001 C CNN
F 3 "~" H 4350 3400 50  0001 C CNN
	1    4350 3400
	1    0    0    -1  
$EndComp
$Comp
L Connector_Generic:Conn_01x01 J2
U 1 1 61086C67
P 4350 3650
F 0 "J2" H 4430 3692 50  0000 L CNN
F 1 "Conn_01x01" H 4150 3550 50  0000 L CNN
F 2 "halfr_kicad_footprints:5331_BATT_CONNECTOR" H 4350 3650 50  0001 C CNN
F 3 "~" H 4350 3650 50  0001 C CNN
	1    4350 3650
	1    0    0    -1  
$EndComp
$Comp
L Connector_Generic:Conn_01x01 J3
U 1 1 61086FC1
P 4900 3400
F 0 "J3" H 4980 3442 50  0000 L CNN
F 1 "Conn_01x01" H 4700 3300 50  0000 L CNN
F 2 "halfr_kicad_footprints:5331_BATT_CONNECTOR" H 4900 3400 50  0001 C CNN
F 3 "~" H 4900 3400 50  0001 C CNN
	1    4900 3400
	-1   0    0    -1  
$EndComp
$Comp
L Connector_Generic:Conn_01x01 J4
U 1 1 61087388
P 4900 3650
F 0 "J4" H 4980 3692 50  0000 L CNN
F 1 "Conn_01x01" H 4700 3550 50  0000 L CNN
F 2 "halfr_kicad_footprints:5331_BATT_CONNECTOR" H 4900 3650 50  0001 C CNN
F 3 "~" H 4900 3650 50  0001 C CNN
	1    4900 3650
	-1   0    0    -1  
$EndComp
Text GLabel 4150 2850 3    50   Input ~ 0
DIRECT_VCC
Text GLabel 4450 1850 0    50   Input ~ 0
DIRECT_VCC
$EndSCHEMATC
