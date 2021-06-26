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
L halfr_kicad_symbols:HJ-840 U1
U 1 1 60CA6116
P 2000 2250
F 0 "U1" H 2000 3865 50  0000 C CNN
F 1 "HJ-840" H 2000 3774 50  0000 C CNN
F 2 "halfr_kicad_footprints:HJ-840" H 2100 3600 50  0001 C CNN
F 3 "" H 2100 3600 50  0001 C CNN
	1    2000 2250
	1    0    0    -1  
$EndComp
$Comp
L Sensor_Pressure:BMP280 U3
U 1 1 60CA9489
P 7350 1350
F 0 "U3" H 7050 1000 50  0000 L CNN
F 1 "BMP280" H 6950 1100 50  0000 L CNN
F 2 "Package_LGA:Bosch_LGA-8_2x2.5mm_P0.65mm_ClockwisePinNumbering" H 7350 650 50  0001 C CNN
F 3 "https://ae-bst.resource.bosch.com/media/_tech/media/datasheets/BST-BMP280-DS001.pdf" H 7350 1350 50  0001 C CNN
	1    7350 1350
	1    0    0    -1  
$EndComp
$Comp
L halfr_kicad_symbols:LS010B7DH04 U4
U 1 1 60CAB421
P 10800 1150
F 0 "U4" H 10750 1650 50  0000 L CNN
F 1 "LS010B7DH04" H 10550 1550 50  0000 L CNN
F 2 "halfr_kicad_footprints:FPC_10_PIN_DIRECT" H 10600 1150 50  0001 C CNN
F 3 "https://media.digikey.com/pdf/Data%20Sheets/Sharp%20PDFs/LS027B7DH01_Rev_Jun_2010.pdf" H 10600 1150 50  0001 C CNN
	1    10800 1150
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR0101
U 1 1 60CAD650
P 1250 4050
F 0 "#PWR0101" H 1250 3800 50  0001 C CNN
F 1 "GND" H 1255 3877 50  0000 C CNN
F 2 "" H 1250 4050 50  0001 C CNN
F 3 "" H 1250 4050 50  0001 C CNN
	1    1250 4050
	0    1    1    0   
$EndComp
$Comp
L power:GND #PWR0102
U 1 1 60CADEA3
P 7350 1650
F 0 "#PWR0102" H 7350 1400 50  0001 C CNN
F 1 "GND" H 7355 1477 50  0000 C CNN
F 2 "" H 7350 1650 50  0001 C CNN
F 3 "" H 7350 1650 50  0001 C CNN
	1    7350 1650
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR0103
U 1 1 60CAE2B3
P 7450 1650
F 0 "#PWR0103" H 7450 1400 50  0001 C CNN
F 1 "GND" H 7455 1477 50  0000 C CNN
F 2 "" H 7450 1650 50  0001 C CNN
F 3 "" H 7450 1650 50  0001 C CNN
	1    7450 1650
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR0104
U 1 1 60CAE517
P 9650 2050
F 0 "#PWR0104" H 9650 1800 50  0001 C CNN
F 1 "GND" H 9655 1877 50  0000 C CNN
F 2 "" H 9650 2050 50  0001 C CNN
F 3 "" H 9650 2050 50  0001 C CNN
	1    9650 2050
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR0105
U 1 1 60CAEDE4
P 9650 1250
F 0 "#PWR0105" H 9650 1000 50  0001 C CNN
F 1 "GND" V 9655 1122 50  0000 R CNN
F 2 "" H 9650 1250 50  0001 C CNN
F 3 "" H 9650 1250 50  0001 C CNN
	1    9650 1250
	0    1    1    0   
$EndComp
Text GLabel 9650 950  0    50   Input ~ 0
LCD_SCLK
Text GLabel 9650 1050 0    50   Input ~ 0
LCD_SDI
Text GLabel 9650 1150 0    50   Input ~ 0
LCD_CS
Text GLabel 8800 1350 0    50   Input ~ 0
LCD_DISP
Wire Wire Line
	9650 1650 9650 1750
Connection ~ 9650 1750
Wire Wire Line
	9650 1750 9650 1850
Connection ~ 9650 1850
Text GLabel 6500 1150 0    50   Input ~ 0
BMP_SLCK
Text GLabel 6500 1450 0    50   Input ~ 0
BMP_CS
Text GLabel 6500 1350 0    50   Input ~ 0
BMP_SDO
Text GLabel 6500 1250 0    50   Input ~ 0
BMP_SDI
Text GLabel 2750 1850 2    50   Input ~ 0
LCD_SCLK
Text GLabel 2750 1950 2    50   Input ~ 0
LCD_SDI
Text GLabel 2750 2050 2    50   Input ~ 0
LCD_CS
Text GLabel 2750 2150 2    50   Input ~ 0
LCD_DISP
Wire Wire Line
	2750 1850 2600 1850
Wire Wire Line
	2600 2050 2750 2050
Wire Wire Line
	2750 1950 2600 1950
Text GLabel 2750 1000 2    50   Input ~ 0
BMP_SLCK
Text GLabel 2750 1200 2    50   Input ~ 0
BMP_CS
Text GLabel 2750 900  2    50   Input ~ 0
BMP_SDO
Text GLabel 2750 1100 2    50   Input ~ 0
BMP_SDI
Wire Wire Line
	1400 2900 1250 2900
Wire Wire Line
	1250 2800 1400 2800
Wire Wire Line
	1400 3100 1250 3100
Wire Wire Line
	1250 3200 1400 3200
Wire Wire Line
	7450 950  7450 900 
Wire Wire Line
	1400 2700 1250 2700
$Comp
L Device:C C3
U 1 1 60CBBD6B
P 8900 1800
F 0 "C3" H 8950 1900 50  0000 L CNN
F 1 "0.1uF" H 8900 1700 50  0000 L CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 8938 1650 50  0001 C CNN
F 3 "~" H 8900 1800 50  0001 C CNN
	1    8900 1800
	1    0    0    -1  
$EndComp
$Comp
L Device:C C4
U 1 1 60CBC6A1
P 9150 1800
F 0 "C4" H 9200 1900 50  0000 L CNN
F 1 "1uF" H 9150 1700 50  0000 L CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 9188 1650 50  0001 C CNN
F 3 "~" H 9150 1800 50  0001 C CNN
	1    9150 1800
	1    0    0    -1  
$EndComp
$Comp
L Device:C C5
U 1 1 60CBC9B7
P 9400 1800
F 0 "C5" H 9450 1900 50  0000 L CNN
F 1 "1uF" H 9400 1700 50  0000 L CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 9438 1650 50  0001 C CNN
F 3 "~" H 9400 1800 50  0001 C CNN
	1    9400 1800
	1    0    0    -1  
$EndComp
Wire Wire Line
	8800 1450 8900 1450
Wire Wire Line
	8800 1350 9400 1350
Wire Wire Line
	9400 1650 9400 1350
Connection ~ 9400 1350
Wire Wire Line
	9150 1650 9150 1450
Connection ~ 9150 1450
Wire Wire Line
	9650 1850 9650 2050
$Comp
L power:GND #PWR0106
U 1 1 60CC1589
P 8900 2050
F 0 "#PWR0106" H 8900 1800 50  0001 C CNN
F 1 "GND" H 8905 1877 50  0000 C CNN
F 2 "" H 8900 2050 50  0001 C CNN
F 3 "" H 8900 2050 50  0001 C CNN
	1    8900 2050
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR0107
U 1 1 60CC1B6B
P 9150 2050
F 0 "#PWR0107" H 9150 1800 50  0001 C CNN
F 1 "GND" H 9155 1877 50  0000 C CNN
F 2 "" H 9150 2050 50  0001 C CNN
F 3 "" H 9150 2050 50  0001 C CNN
	1    9150 2050
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR0108
U 1 1 60CC1D24
P 9400 2050
F 0 "#PWR0108" H 9400 1800 50  0001 C CNN
F 1 "GND" H 9405 1877 50  0000 C CNN
F 2 "" H 9400 2050 50  0001 C CNN
F 3 "" H 9400 2050 50  0001 C CNN
	1    9400 2050
	1    0    0    -1  
$EndComp
Wire Wire Line
	9400 2050 9400 1950
Wire Wire Line
	9150 1950 9150 2050
Wire Wire Line
	8900 2050 8900 1950
$Comp
L Connector:USB_B_Micro J1
U 1 1 60CEBF6E
P 1050 5000
F 0 "J1" H 1107 5467 50  0000 C CNN
F 1 "USB_B_Micro" H 1107 5376 50  0000 C CNN
F 2 "halfr_kicad_footprints:MICRO_USB_ON_BOARD" H 1200 4950 50  0001 C CNN
F 3 "~" H 1200 4950 50  0001 C CNN
	1    1050 5000
	1    0    0    -1  
$EndComp
Text GLabel 1500 5000 2    50   Input ~ 0
USB_D+
Text GLabel 1500 5100 2    50   Input ~ 0
USB_D-
Text GLabel 1250 1650 0    50   Input ~ 0
USB_D+
Text GLabel 1250 2500 0    50   Input ~ 0
USB_D-
NoConn ~ 950  5400
$Comp
L power:GND #PWR0110
U 1 1 60D06BF0
P 1050 5400
F 0 "#PWR0110" H 1050 5150 50  0001 C CNN
F 1 "GND" H 1055 5227 50  0000 C CNN
F 2 "" H 1050 5400 50  0001 C CNN
F 3 "" H 1050 5400 50  0001 C CNN
	1    1050 5400
	1    0    0    -1  
$EndComp
$Comp
L Switch:SW_Push SW1
U 1 1 60D07785
P 10500 5200
F 0 "SW1" H 10500 5485 50  0000 C CNN
F 1 "SW_Push" H 10500 5394 50  0000 C CNN
F 2 "halfr_kicad_footprints:CASIO_W217H_BUTTON_TYPE_2" H 10500 5400 50  0001 C CNN
F 3 "~" H 10500 5400 50  0001 C CNN
	1    10500 5200
	1    0    0    -1  
$EndComp
$Comp
L Switch:SW_Push SW2
U 1 1 60D07C25
P 10500 5700
F 0 "SW2" H 10500 5985 50  0000 C CNN
F 1 "SW_Push" H 10500 5894 50  0000 C CNN
F 2 "halfr_kicad_footprints:CASIO_W217H_BUTTON" H 10500 5900 50  0001 C CNN
F 3 "~" H 10500 5900 50  0001 C CNN
	1    10500 5700
	1    0    0    -1  
$EndComp
$Comp
L Switch:SW_Push SW3
U 1 1 60D080BA
P 10500 6200
F 0 "SW3" H 10500 6485 50  0000 C CNN
F 1 "SW_Push" H 10500 6394 50  0000 C CNN
F 2 "halfr_kicad_footprints:CASIO_W217H_BUTTON" H 10500 6400 50  0001 C CNN
F 3 "~" H 10500 6400 50  0001 C CNN
	1    10500 6200
	1    0    0    -1  
$EndComp
NoConn ~ 1350 5200
Wire Wire Line
	1500 4800 1350 4800
Wire Wire Line
	1350 5000 1500 5000
Wire Wire Line
	1500 5100 1350 5100
$Comp
L Device:C C2
U 1 1 60D114B6
P 8000 1150
F 0 "C2" H 7900 1050 50  0000 C CNN
F 1 "0.1uF" H 7850 1250 50  0000 C CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 8038 1000 50  0001 C CNN
F 3 "~" H 8000 1150 50  0001 C CNN
	1    8000 1150
	-1   0    0    1   
$EndComp
Wire Wire Line
	7350 950  7350 900 
Wire Wire Line
	7350 900  7450 900 
Connection ~ 7450 900 
Connection ~ 7350 900 
$Comp
L power:GND #PWR0111
U 1 1 60D1C8FC
P 7850 1650
F 0 "#PWR0111" H 7850 1400 50  0001 C CNN
F 1 "GND" H 7855 1477 50  0000 C CNN
F 2 "" H 7850 1650 50  0001 C CNN
F 3 "" H 7850 1650 50  0001 C CNN
	1    7850 1650
	1    0    0    -1  
$EndComp
Wire Wire Line
	2600 1400 2650 1400
Wire Wire Line
	2650 1400 2650 1500
Wire Wire Line
	2650 1500 2600 1500
NoConn ~ 1400 2600
NoConn ~ 1400 3850
NoConn ~ 2600 2800
NoConn ~ 1400 3350
$Comp
L Device:LED D1
U 1 1 60D2DF50
P 8800 5400
F 0 "D1" H 8793 5145 50  0000 C CNN
F 1 "LED" H 8793 5236 50  0000 C CNN
F 2 "LED_SMD:LED_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 8800 5400 50  0001 C CNN
F 3 "~" H 8800 5400 50  0001 C CNN
	1    8800 5400
	-1   0    0    1   
$EndComp
$Comp
L Connector_Generic:Conn_01x02 J3
U 1 1 60D2E81E
P 5800 5700
F 0 "J3" H 5880 5692 50  0000 L CNN
F 1 "Battery_connector" H 5880 5601 50  0000 L CNN
F 2 "halfr_kicad_footprints:W217H_BATTERY_CONN" H 5800 5700 50  0001 C CNN
F 3 "~" H 5800 5700 50  0001 C CNN
	1    5800 5700
	1    0    0    -1  
$EndComp
$Comp
L Jumper:SolderJumper_2_Open JP1
U 1 1 60D2F2CA
P 4500 4950
F 0 "JP1" H 4500 5155 50  0000 C CNN
F 1 "VDD(H)" H 4500 5064 50  0000 C CNN
F 2 "Jumper:SolderJumper-2_P1.3mm_Open_TrianglePad1.0x1.5mm" H 4500 4950 50  0001 C CNN
F 3 "~" H 4500 4950 50  0001 C CNN
	1    4500 4950
	1    0    0    -1  
$EndComp
Text GLabel 1950 4800 2    50   Input ~ 0
VDDH
Text Notes 4050 5300 0    50   ~ 0
When debugging, these might need to be connected for Normal mode startup.\nIn my experience, this isn't necessary.
$Comp
L Device:R R1
U 1 1 60D30808
P 1650 4800
F 0 "R1" V 1443 4800 50  0000 C CNN
F 1 "4k7" V 1534 4800 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 1580 4800 50  0001 C CNN
F 3 "~" H 1650 4800 50  0001 C CNN
	1    1650 4800
	0    1    1    0   
$EndComp
Text GLabel 5000 5650 0    50   Input ~ 0
VDDH
$Comp
L power:GND #PWR0112
U 1 1 60D382B2
P 5050 5950
F 0 "#PWR0112" H 5050 5700 50  0001 C CNN
F 1 "GND" V 5055 5822 50  0000 R CNN
F 2 "" H 5050 5950 50  0001 C CNN
F 3 "" H 5050 5950 50  0001 C CNN
	1    5050 5950
	0    1    1    0   
$EndComp
Text GLabel 4350 4950 0    50   Input ~ 0
VDDH
Text GLabel 1250 3450 0    50   Input ~ 0
VDDH
Wire Wire Line
	1400 3450 1250 3450
$Comp
L Connector_Generic:Conn_01x10 J6
U 1 1 60D43EC1
P 10150 1350
F 0 "J6" H 10100 1900 50  0000 L CNN
F 1 "Conn_01x10" H 9900 2000 50  0000 L CNN
F 2 "halfr_kicad_footprints:10_PIN_BREAKOUT_CONN" H 10150 1350 50  0001 C CNN
F 3 "~" H 10150 1350 50  0001 C CNN
	1    10150 1350
	1    0    0    -1  
$EndComp
Wire Wire Line
	9650 950  9950 950 
Connection ~ 9950 950 
Wire Wire Line
	9950 950  10450 950 
Wire Wire Line
	9650 1050 9950 1050
Connection ~ 9950 1050
Wire Wire Line
	9950 1050 10450 1050
Wire Wire Line
	9650 1150 9950 1150
Connection ~ 9950 1150
Wire Wire Line
	9950 1150 10450 1150
Wire Wire Line
	9650 1250 9950 1250
Connection ~ 9950 1250
Wire Wire Line
	9950 1250 10450 1250
Wire Wire Line
	9400 1350 9950 1350
Connection ~ 9950 1350
Wire Wire Line
	9950 1350 10450 1350
Wire Wire Line
	9150 1450 9850 1450
Connection ~ 9950 1450
Wire Wire Line
	9950 1450 10450 1450
Wire Wire Line
	9950 1550 10450 1550
Wire Wire Line
	9650 1650 9950 1650
Connection ~ 9950 1650
Wire Wire Line
	9950 1650 10450 1650
Wire Wire Line
	9650 1750 9950 1750
Connection ~ 9950 1750
Wire Wire Line
	9950 1750 10450 1750
Wire Wire Line
	9650 1850 9950 1850
Connection ~ 9950 1850
Wire Wire Line
	9950 1850 10450 1850
$Comp
L Connector_Generic:Conn_01x05 J4
U 1 1 60D64B09
P 6700 1200
F 0 "J4" H 6700 1700 50  0000 L CNN
F 1 "Conn_01x05" H 6450 1600 50  0000 L CNN
F 2 "halfr_kicad_footprints:BMP280_BREAKOUT_CONN" H 6700 1200 50  0001 C CNN
F 3 "~" H 6700 1200 50  0001 C CNN
	1    6700 1200
	-1   0    0    -1  
$EndComp
$Comp
L Device:R R2
U 1 1 60D85108
P 8500 5400
F 0 "R2" V 8293 5400 50  0000 C CNN
F 1 "R" V 8384 5400 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 8430 5400 50  0001 C CNN
F 3 "~" H 8500 5400 50  0001 C CNN
	1    8500 5400
	0    1    1    0   
$EndComp
$Comp
L power:GND #PWR0113
U 1 1 60D85BD7
P 8950 5400
F 0 "#PWR0113" H 8950 5150 50  0001 C CNN
F 1 "GND" V 8955 5272 50  0000 R CNN
F 2 "" H 8950 5400 50  0001 C CNN
F 3 "" H 8950 5400 50  0001 C CNN
	1    8950 5400
	0    -1   -1   0   
$EndComp
Text GLabel 1250 3750 0    50   Input ~ 0
LED
Wire Wire Line
	1400 1650 1250 1650
Wire Wire Line
	1400 2500 1250 2500
Text GLabel 3150 6800 2    50   Input ~ 0
SWDCLK
Text GLabel 3150 6700 2    50   Input ~ 0
SWDIO
Text GLabel 3150 6900 2    50   Input ~ 0
DEBUG_SWO
Text GLabel 3150 7100 2    50   Input ~ 0
RESET
Text GLabel 2750 2700 2    50   Input ~ 0
SWDCLK
Text GLabel 2750 2600 2    50   Input ~ 0
SWDIO
Text GLabel 2750 3450 2    50   Input ~ 0
DEBUG_SWO
Text GLabel 1250 900  0    50   Input ~ 0
TDI
Text GLabel 1250 800  0    50   Input ~ 0
RESET
$Comp
L Device:Q_NMOS_GSD Q2
U 1 1 60D04484
P 5250 5850
F 0 "Q2" V 5499 5850 50  0000 C CNN
F 1 "Si2302" V 5590 5850 50  0000 C CNN
F 2 "Package_TO_SOT_SMD:SOT-23" H 5450 5950 50  0001 C CNN
F 3 "~" H 5250 5850 50  0001 C CNN
	1    5250 5850
	0    1    1    0   
$EndComp
Text GLabel 5600 5950 2    50   Input ~ 0
BATT_GND
Wire Wire Line
	5600 5800 5600 5950
Wire Wire Line
	5600 5950 5450 5950
Connection ~ 5250 5650
Wire Wire Line
	5250 5650 5000 5650
Wire Wire Line
	5600 5700 5600 5650
Wire Wire Line
	5250 5650 5600 5650
$Comp
L Device:Q_NMOS_GSD Q1
U 1 1 60D20D91
P 1600 6900
F 0 "Q1" V 1849 6900 50  0000 C CNN
F 1 "Si2302" V 1940 6900 50  0000 C CNN
F 2 "Package_TO_SOT_SMD:SOT-23" H 1800 7000 50  0001 C CNN
F 3 "~" H 1600 6900 50  0001 C CNN
	1    1600 6900
	0    1    1    0   
$EndComp
$Comp
L power:VCC #PWR0114
U 1 1 60D23CE2
P 7850 850
F 0 "#PWR0114" H 7850 700 50  0001 C CNN
F 1 "VCC" H 7865 1023 50  0000 C CNN
F 2 "" H 7850 850 50  0001 C CNN
F 3 "" H 7850 850 50  0001 C CNN
	1    7850 850 
	1    0    0    -1  
$EndComp
Wire Wire Line
	1600 6700 1200 6700
Connection ~ 1600 6700
Wire Wire Line
	1400 7000 1200 7000
$Comp
L power:VCC #PWR0115
U 1 1 60D379B0
P 1200 6700
F 0 "#PWR0115" H 1200 6550 50  0001 C CNN
F 1 "VCC" H 1215 6873 50  0000 C CNN
F 2 "" H 1200 6700 50  0001 C CNN
F 3 "" H 1200 6700 50  0001 C CNN
	1    1200 6700
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR0116
U 1 1 60D380E3
P 1200 7000
F 0 "#PWR0116" H 1200 6750 50  0001 C CNN
F 1 "GND" H 1205 6827 50  0000 C CNN
F 2 "" H 1200 7000 50  0001 C CNN
F 3 "" H 1200 7000 50  0001 C CNN
	1    1200 7000
	1    0    0    -1  
$EndComp
Text GLabel 9750 3300 0    50   Input ~ 0
BMA_SDX
Text GLabel 9750 3400 0    50   Input ~ 0
BMA_SDO
Text GLabel 9750 3200 0    50   Input ~ 0
BMA_SCX
$Comp
L power:GND #PWR0117
U 1 1 60D4B6E9
P 9800 4000
F 0 "#PWR0117" H 9800 3750 50  0001 C CNN
F 1 "GND" H 9805 3827 50  0000 C CNN
F 2 "" H 9800 4000 50  0001 C CNN
F 3 "" H 9800 4000 50  0001 C CNN
	1    9800 4000
	1    0    0    -1  
$EndComp
Text GLabel 9750 3100 0    50   Input ~ 0
BMA_CS
Text GLabel 9750 2950 0    50   Input ~ 0
BMA_INT1
Text GLabel 9750 2850 0    50   Input ~ 0
BMA_INT2
$Comp
L Device:C C1
U 1 1 60D57552
P 9300 3800
F 0 "C1" H 9050 3850 50  0000 L CNN
F 1 "0.1uF" H 9000 3700 50  0000 L CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 9338 3650 50  0001 C CNN
F 3 "~" H 9300 3800 50  0001 C CNN
	1    9300 3800
	1    0    0    -1  
$EndComp
$Comp
L power:VCC #PWR0118
U 1 1 60D695CA
P 9300 3650
F 0 "#PWR0118" H 9300 3500 50  0001 C CNN
F 1 "VCC" H 9315 3823 50  0000 C CNN
F 2 "" H 9300 3650 50  0001 C CNN
F 3 "" H 9300 3650 50  0001 C CNN
	1    9300 3650
	1    0    0    -1  
$EndComp
Wire Wire Line
	9900 3400 9750 3400
Wire Wire Line
	9750 3300 9900 3300
Wire Wire Line
	9900 3200 9750 3200
Wire Wire Line
	9750 3100 9900 3100
Text GLabel 1250 2900 0    50   Input ~ 0
BMA_SDX
Text GLabel 1250 3000 0    50   Input ~ 0
BMA_SDO
Text GLabel 1250 3100 0    50   Input ~ 0
BMA_SCX
Text GLabel 1250 3200 0    50   Input ~ 0
BMA_CS
Text GLabel 1250 2700 0    50   Input ~ 0
BMA_INT1
Text GLabel 1250 2800 0    50   Input ~ 0
BMA_INT2
Text GLabel 8350 5400 0    50   Input ~ 0
LED
Wire Wire Line
	8000 900  8000 1000
Wire Wire Line
	7450 900  7700 900 
Connection ~ 6900 1150
Wire Wire Line
	6900 1150 6950 1150
Wire Wire Line
	6500 1150 6900 1150
Wire Wire Line
	6900 900  7350 900 
Wire Wire Line
	6900 900  6900 1000
Wire Wire Line
	6900 1150 6900 1100
Wire Wire Line
	6500 1450 6900 1450
Wire Wire Line
	6500 1250 6900 1250
Wire Wire Line
	6500 1350 6900 1350
Wire Wire Line
	6900 1250 6900 1200
Connection ~ 6900 1250
Wire Wire Line
	6900 1250 6950 1250
Wire Wire Line
	6900 1350 6900 1300
Connection ~ 6900 1350
Wire Wire Line
	6900 1350 6950 1350
Wire Wire Line
	6900 1400 6900 1450
Connection ~ 6900 1450
Wire Wire Line
	6900 1450 6950 1450
Text GLabel 10300 5200 0    50   Input ~ 0
SW1
Text GLabel 10300 5700 0    50   Input ~ 0
SW2
Text GLabel 10300 6200 0    50   Input ~ 0
SW3
$Comp
L power:GND #PWR0119
U 1 1 60DE228E
P 10700 5200
F 0 "#PWR0119" H 10700 4950 50  0001 C CNN
F 1 "GND" V 10705 5072 50  0000 R CNN
F 2 "" H 10700 5200 50  0001 C CNN
F 3 "" H 10700 5200 50  0001 C CNN
	1    10700 5200
	0    -1   -1   0   
$EndComp
$Comp
L power:GND #PWR0120
U 1 1 60DE28B8
P 10700 5700
F 0 "#PWR0120" H 10700 5450 50  0001 C CNN
F 1 "GND" V 10705 5572 50  0000 R CNN
F 2 "" H 10700 5700 50  0001 C CNN
F 3 "" H 10700 5700 50  0001 C CNN
	1    10700 5700
	0    -1   -1   0   
$EndComp
$Comp
L power:GND #PWR0121
U 1 1 60DE2CA2
P 10700 6200
F 0 "#PWR0121" H 10700 5950 50  0001 C CNN
F 1 "GND" V 10705 6072 50  0000 R CNN
F 2 "" H 10700 6200 50  0001 C CNN
F 3 "" H 10700 6200 50  0001 C CNN
	1    10700 6200
	0    -1   -1   0   
$EndComp
Text GLabel 2750 2350 2    50   Input ~ 0
SW1
Text GLabel 2750 1300 2    50   Input ~ 0
SW2
Text GLabel 2750 3350 2    50   Input ~ 0
SW3
$Comp
L Device:L L1
U 1 1 60DEB8F6
P 6750 3300
F 0 "L1" H 6900 3250 50  0000 C CNN
F 1 "L" H 6900 3350 50  0000 C CNN
F 2 "halfr_kicad_footprints:CASIO_W217H_INDUCTOR" H 6750 3300 50  0001 C CNN
F 3 "~" H 6750 3300 50  0001 C CNN
	1    6750 3300
	-1   0    0    1   
$EndComp
Text GLabel 6050 3700 0    50   Input ~ 0
BUZZER_PIN
$Comp
L Device:R R3
U 1 1 60DF1A6E
P 6350 3700
F 0 "R3" V 6143 3700 50  0000 C CNN
F 1 "R" V 6234 3700 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 6280 3700 50  0001 C CNN
F 3 "~" H 6350 3700 50  0001 C CNN
	1    6350 3700
	0    1    1    0   
$EndComp
$Comp
L Device:Q_NPN_BEC Q3
U 1 1 60DF2762
P 6750 3700
F 0 "Q3" H 6941 3746 50  0000 L CNN
F 1 "BC846" H 6941 3655 50  0000 L CNN
F 2 "Package_TO_SOT_SMD:SOT-23" H 6950 3800 50  0001 C CNN
F 3 "~" H 6750 3700 50  0001 C CNN
	1    6750 3700
	1    0    0    -1  
$EndComp
$Comp
L Connector_Generic:Conn_01x02 J5
U 1 1 60DF4595
P 7250 3250
F 0 "J5" H 7330 3242 50  0000 L CNN
F 1 "Backplate_buzzer" H 7330 3151 50  0000 L CNN
F 2 "halfr_kicad_footprints:BACKPLATE_BUZZER_CONN" H 7250 3250 50  0001 C CNN
F 3 "~" H 7250 3250 50  0001 C CNN
	1    7250 3250
	1    0    0    -1  
$EndComp
$Comp
L power:VCC #PWR0122
U 1 1 60DF4BD0
P 6900 3100
F 0 "#PWR0122" H 6900 2950 50  0001 C CNN
F 1 "VCC" H 6915 3273 50  0000 C CNN
F 2 "" H 6900 3100 50  0001 C CNN
F 3 "" H 6900 3100 50  0001 C CNN
	1    6900 3100
	1    0    0    -1  
$EndComp
Wire Wire Line
	6750 3150 6750 3100
Wire Wire Line
	6750 3100 6900 3100
Wire Wire Line
	7050 3100 7050 3250
Connection ~ 6900 3100
Wire Wire Line
	6900 3100 7050 3100
Wire Wire Line
	7050 3350 7050 3500
Wire Wire Line
	7050 3500 6850 3500
Wire Wire Line
	6750 3500 6750 3450
Connection ~ 6850 3500
Wire Wire Line
	6850 3500 6750 3500
Wire Wire Line
	6550 3700 6500 3700
Wire Wire Line
	6200 3700 6050 3700
$Comp
L power:GND #PWR0123
U 1 1 60E02D2C
P 6850 3900
F 0 "#PWR0123" H 6850 3650 50  0001 C CNN
F 1 "GND" H 6855 3727 50  0000 C CNN
F 2 "" H 6850 3900 50  0001 C CNN
F 3 "" H 6850 3900 50  0001 C CNN
	1    6850 3900
	1    0    0    -1  
$EndComp
Text GLabel 2750 1750 2    50   Input ~ 0
BUZZER_PIN
Text GLabel 7050 3500 2    50   Input ~ 0
BACKPLATE_BUZZER
Text Notes 5600 2750 0    50   ~ 0
Inductor is tall so needs a through hole mount style
Wire Wire Line
	9950 1550 9850 1550
Wire Wire Line
	9850 1550 9850 1450
Connection ~ 9950 1550
Connection ~ 9850 1450
Wire Wire Line
	9850 1450 9950 1450
Wire Wire Line
	8900 1450 8900 1650
Connection ~ 8900 1450
Wire Wire Line
	8900 1450 9150 1450
$Comp
L power:VCC #PWR0124
U 1 1 60D24026
P 8800 1450
F 0 "#PWR0124" H 8800 1300 50  0001 C CNN
F 1 "VCC" H 8815 1623 50  0000 C CNN
F 2 "" H 8800 1450 50  0001 C CNN
F 3 "" H 8800 1450 50  0001 C CNN
	1    8800 1450
	0    -1   -1   0   
$EndComp
Wire Wire Line
	2750 2600 2600 2600
Wire Wire Line
	2600 2700 2750 2700
Wire Wire Line
	1400 800  1250 800 
Wire Wire Line
	1400 1750 1250 1750
$Comp
L power:VCC #PWR0125
U 1 1 60D4534E
P 1250 3550
F 0 "#PWR0125" H 1250 3400 50  0001 C CNN
F 1 "VCC" V 1265 3677 50  0000 L CNN
F 2 "" H 1250 3550 50  0001 C CNN
F 3 "" H 1250 3550 50  0001 C CNN
	1    1250 3550
	0    -1   -1   0   
$EndComp
$Comp
L power:VCC #PWR0126
U 1 1 60D4567E
P 1250 3650
F 0 "#PWR0126" H 1250 3500 50  0001 C CNN
F 1 "VCC" V 1265 3777 50  0000 L CNN
F 2 "" H 1250 3650 50  0001 C CNN
F 3 "" H 1250 3650 50  0001 C CNN
	1    1250 3650
	0    -1   -1   0   
$EndComp
Wire Wire Line
	1250 3550 1400 3550
Wire Wire Line
	1400 3650 1250 3650
Wire Wire Line
	1250 3750 1400 3750
Wire Wire Line
	1400 4050 1250 4050
$Comp
L power:GND #PWR0127
U 1 1 60D61745
P 2750 800
F 0 "#PWR0127" H 2750 550 50  0001 C CNN
F 1 "GND" V 2755 672 50  0000 R CNN
F 2 "" H 2750 800 50  0001 C CNN
F 3 "" H 2750 800 50  0001 C CNN
	1    2750 800 
	0    -1   -1   0   
$EndComp
Wire Wire Line
	2600 800  2750 800 
Wire Wire Line
	2750 900  2600 900 
Wire Wire Line
	2750 1000 2600 1000
Wire Wire Line
	2600 1100 2750 1100
Wire Wire Line
	2750 1200 2600 1200
Wire Wire Line
	2600 1300 2750 1300
Wire Wire Line
	2750 1650 2600 1650
Wire Wire Line
	2600 1750 2750 1750
Wire Wire Line
	1400 3950 1250 3950
Wire Wire Line
	2750 2500 2600 2500
Wire Wire Line
	2750 3350 2600 3350
Wire Wire Line
	2600 3450 2750 3450
NoConn ~ 2600 3000
NoConn ~ 2600 3550
NoConn ~ 2600 3650
NoConn ~ 2600 3850
NoConn ~ 2600 3950
NoConn ~ 2600 4050
NoConn ~ 1400 1850
NoConn ~ 1400 1950
NoConn ~ 1400 2150
NoConn ~ 1400 2250
NoConn ~ 1400 2350
NoConn ~ 1400 1000
NoConn ~ 1400 1100
Wire Notes Line
	8350 550  8350 2350
Wire Notes Line
	8350 2350 11150 2350
Wire Notes Line
	11150 2350 11150 550 
Wire Notes Line
	8350 550  11150 550 
Wire Notes Line
	8250 550  8250 2350
Wire Notes Line
	8250 2350 6050 2350
Wire Notes Line
	6050 2350 6050 550 
Wire Notes Line
	6050 550  8250 550 
Wire Notes Line
	8500 2450 11050 2450
Wire Notes Line
	11050 2450 11050 4200
Wire Notes Line
	11050 4200 8500 4200
Wire Notes Line
	8500 4200 8500 2450
Wire Notes Line
	3550 550  550  550 
Wire Notes Line
	550  550  550  4350
Wire Notes Line
	550  4350 3550 4350
Wire Notes Line
	3550 550  3550 4350
Wire Wire Line
	3150 7100 3000 7100
Wire Wire Line
	3000 6800 3150 6800
Wire Wire Line
	3000 6700 3150 6700
Wire Wire Line
	3150 6900 3000 6900
Wire Wire Line
	3000 7000 3150 7000
Wire Notes Line
	9900 4750 11100 4750
Wire Notes Line
	11100 4750 11100 6350
Wire Notes Line
	11100 6350 9900 6350
Wire Notes Line
	9900 6350 9900 4750
Wire Notes Line
	750  4450 2300 4450
Wire Notes Line
	2300 4450 2300 5650
Wire Notes Line
	2300 5650 750  5650
Wire Notes Line
	750  5650 750  4450
Wire Notes Line
	7150 4650 7150 5400
Wire Notes Line
	7150 5400 4000 5400
Wire Notes Line
	4000 5400 4000 4650
Wire Notes Line
	4000 4650 7150 4650
Wire Notes Line
	7150 5500 7150 6350
Wire Notes Line
	3900 6350 3900 5500
Wire Notes Line
	3900 5500 7150 5500
Wire Notes Line
	700  5950 3800 5950
Wire Notes Line
	3800 5950 3800 7550
Wire Notes Line
	3800 7550 700  7550
Wire Notes Line
	700  7550 700  5950
Wire Notes Line
	5350 2450 8250 2450
Wire Notes Line
	8250 2450 8250 4350
Wire Notes Line
	8250 4350 5350 4350
Wire Notes Line
	5350 4350 5350 2450
Wire Notes Line
	8100 5000 9400 5000
Wire Notes Line
	9400 5000 9400 5650
Wire Notes Line
	9400 5650 8100 5650
Wire Notes Line
	8100 5650 8100 5000
$Comp
L halfr_kicad_symbols:ARM_JTAG_SWD_CONN J2
U 1 1 60FE58D1
P 2650 6550
F 0 "J2" H 2625 6625 50  0000 C CNN
F 1 "ARM_JTAG_SWD_CONN" H 2625 6534 50  0000 C CNN
F 2 "halfr_kicad_footprints:ARM_JTAG_SWD_P1.27mm_10PIN" H 2650 6550 50  0001 C CNN
F 3 "" H 2650 6550 50  0001 C CNN
	1    2650 6550
	1    0    0    -1  
$EndComp
Wire Wire Line
	2250 7100 2100 7100
Wire Wire Line
	2250 6900 2100 6900
Wire Wire Line
	2250 6800 2100 6800
Wire Wire Line
	2100 6800 2100 6900
Connection ~ 2100 6900
Wire Wire Line
	2100 6900 2100 7000
Wire Wire Line
	1800 7000 2100 7000
Connection ~ 2100 7000
Wire Wire Line
	2100 7000 2100 7100
Wire Wire Line
	1600 6700 2250 6700
Text GLabel 3150 7000 2    50   Input ~ 0
TDI
Wire Wire Line
	2250 7000 2200 7000
Wire Wire Line
	2200 7000 2200 7250
Wire Wire Line
	2200 7250 2300 7250
Text GLabel 2300 7250 2    50   Input ~ 0
DEBUG_SPARE
Text GLabel 2750 1650 2    50   Input ~ 0
DEBUG_SPARE
Wire Wire Line
	2750 2350 2600 2350
$Comp
L Device:C C6
U 1 1 610B44BB
P 7700 1150
F 0 "C6" H 7600 1050 50  0000 C CNN
F 1 "0.1uF" H 7550 1250 50  0000 C CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 7738 1000 50  0001 C CNN
F 3 "~" H 7700 1150 50  0001 C CNN
	1    7700 1150
	-1   0    0    1   
$EndComp
Wire Wire Line
	7700 1300 7700 1400
Wire Wire Line
	7850 1400 7850 1650
Wire Wire Line
	8000 1300 8000 1400
Wire Wire Line
	7700 1400 7850 1400
Connection ~ 7850 1400
Wire Wire Line
	7700 1000 7700 900 
Connection ~ 7700 900 
Wire Wire Line
	7700 900  7850 900 
Wire Wire Line
	7850 900  7850 850 
Connection ~ 7850 900 
Wire Wire Line
	7850 900  8000 900 
Wire Wire Line
	7850 1400 8000 1400
$Comp
L Device:C C7
U 1 1 61111461
P 9500 3800
F 0 "C7" H 9300 3700 50  0000 L CNN
F 1 "0.1uF" H 9250 3900 50  0000 L CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 9538 3650 50  0001 C CNN
F 3 "~" H 9500 3800 50  0001 C CNN
	1    9500 3800
	-1   0    0    1   
$EndComp
$Comp
L halfr_kicad_symbols:BMA400 U2
U 1 1 60D4953B
P 10750 3350
F 0 "U2" H 10750 4117 50  0000 C CNN
F 1 "BMA400" H 10750 4026 50  0000 C CNN
F 2 "halfr_kicad_footprints:XDCR_BMA400" H 10750 3350 50  0001 L BNN
F 3 "" H 10750 3350 50  0001 L BNN
F 4 "Unavailable" H 10750 3350 50  0001 L BNN "AVAILABILITY"
F 5 "Accelerometer X, Y, Z Axis ±2g, 4g, 8g, 16g 12-LGA _2x2_" H 10750 3350 50  0001 L BNN "DESCRIPTION"
F 6 "Bosch Sensortec" H 10750 3350 50  0001 L BNN "MF"
F 7 "LGA-12 Bosch Tools" H 10750 3350 50  0001 L BNN "PACKAGE"
F 8 "None" H 10750 3350 50  0001 L BNN "PRICE"
F 9 "BMA400" H 10750 3350 50  0001 L BNN "MP"
	1    10750 3350
	1    0    0    -1  
$EndComp
$Comp
L halfr_kicad_symbols:BMA400_CONN J7
U 1 1 60DC0C59
P 10100 3350
F 0 "J7" H 10000 4100 50  0000 L CNN
F 1 "BMA400_CONN" H 9850 4000 50  0000 L CNN
F 2 "halfr_kicad_footprints:BMA400_CONN" H 10100 3350 50  0001 C CNN
F 3 "~" H 10100 3350 50  0001 C CNN
	1    10100 3350
	1    0    0    -1  
$EndComp
Wire Wire Line
	10350 2850 9900 2850
Wire Wire Line
	10350 2950 9900 2950
Wire Wire Line
	9900 2850 9750 2850
Connection ~ 9900 2850
Wire Wire Line
	9750 2950 9900 2950
Connection ~ 9900 2950
Wire Wire Line
	10350 3950 9900 3950
Connection ~ 9900 3950
Wire Wire Line
	9900 3950 9800 3950
Wire Wire Line
	10350 3850 9900 3850
Wire Wire Line
	9800 3850 9800 3950
Connection ~ 9900 3850
Wire Wire Line
	9900 3850 9800 3850
Connection ~ 9800 3950
Wire Wire Line
	9800 3950 9800 4000
Wire Wire Line
	9900 3750 9900 3700
Wire Wire Line
	9900 3700 9800 3700
Wire Wire Line
	9800 3700 9800 3650
Wire Wire Line
	9800 3650 9500 3650
Connection ~ 9900 3700
Wire Wire Line
	9900 3700 9900 3650
Connection ~ 9500 3650
Wire Wire Line
	9500 3650 9300 3650
Wire Wire Line
	10350 3650 9900 3650
Connection ~ 9900 3650
Wire Wire Line
	9900 3750 10350 3750
Connection ~ 9900 3750
Wire Wire Line
	9300 3950 9400 3950
$Comp
L power:GND #PWR0109
U 1 1 60E8637F
P 9400 4000
F 0 "#PWR0109" H 9400 3750 50  0001 C CNN
F 1 "GND" H 9405 3827 50  0000 C CNN
F 2 "" H 9400 4000 50  0001 C CNN
F 3 "" H 9400 4000 50  0001 C CNN
	1    9400 4000
	1    0    0    -1  
$EndComp
Wire Wire Line
	9400 4000 9400 3950
Connection ~ 9400 3950
Wire Wire Line
	9400 3950 9500 3950
Wire Wire Line
	10350 3300 9900 3300
Connection ~ 9900 3300
Wire Wire Line
	9900 3400 10350 3400
Connection ~ 9900 3400
Wire Wire Line
	10350 3200 9900 3200
Connection ~ 9900 3200
Wire Wire Line
	9900 3100 10350 3100
Connection ~ 9900 3100
Connection ~ 9300 3650
NoConn ~ 1400 1300
Text GLabel 2750 3750 2    50   Input ~ 0
LED
Wire Wire Line
	2750 3750 2600 3750
Text GLabel 2750 2900 2    50   Input ~ 0
LED
Wire Wire Line
	2750 2900 2600 2900
Text GLabel 1250 2050 0    50   Input ~ 0
LED
Wire Wire Line
	1250 2050 1400 2050
Text GLabel 1250 1200 0    50   Input ~ 0
LED
Wire Wire Line
	1250 1200 1400 1200
Wire Wire Line
	1800 4800 1950 4800
Text GLabel 1250 1750 0    50   Input ~ 0
VDDH
$Comp
L Device:R R4
U 1 1 60D51E6A
P 4950 6700
F 0 "R4" V 5157 6700 50  0000 C CNN
F 1 "R" V 5066 6700 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 4880 6700 50  0001 C CNN
F 3 "~" H 4950 6700 50  0001 C CNN
	1    4950 6700
	0    -1   -1   0   
$EndComp
$Comp
L Device:R R5
U 1 1 60D52238
P 5450 6700
F 0 "R5" V 5657 6700 50  0000 C CNN
F 1 "R" V 5566 6700 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 5380 6700 50  0001 C CNN
F 3 "~" H 5450 6700 50  0001 C CNN
	1    5450 6700
	0    -1   -1   0   
$EndComp
$Comp
L power:GND #PWR0128
U 1 1 60D5CF46
P 4800 6700
F 0 "#PWR0128" H 4800 6450 50  0001 C CNN
F 1 "GND" V 4805 6572 50  0000 R CNN
F 2 "" H 4800 6700 50  0001 C CNN
F 3 "" H 4800 6700 50  0001 C CNN
	1    4800 6700
	0    1    1    0   
$EndComp
Text GLabel 5600 6700 2    50   Input ~ 0
VDDH
Text GLabel 5200 6750 3    50   Input ~ 0
BATT_LEVEL
Wire Wire Line
	5100 6700 5200 6700
Wire Wire Line
	5200 6750 5200 6700
Connection ~ 5200 6700
Wire Wire Line
	5200 6700 5300 6700
Text GLabel 1250 3950 0    50   Input ~ 0
BATT_LEVEL
Wire Wire Line
	1400 3000 1250 3000
Wire Wire Line
	2750 2150 2600 2150
$Comp
L power:VCC #PWR0129
U 1 1 60D858A9
P 4650 4950
F 0 "#PWR0129" H 4650 4800 50  0001 C CNN
F 1 "VCC" V 4665 5078 50  0000 L CNN
F 2 "" H 4650 4950 50  0001 C CNN
F 3 "" H 4650 4950 50  0001 C CNN
	1    4650 4950
	0    1    1    0   
$EndComp
Wire Wire Line
	1400 900  1250 900 
$EndSCHEMATC
