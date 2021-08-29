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
L halfr_kicad_symbols:HJ-840 U3
U 1 1 60CA6116
P 2000 2250
F 0 "U3" H 2000 3450 50  0000 C CNN
F 1 "HJ-840" H 2000 3350 50  0000 C CNN
F 2 "halfr_kicad_footprints:HJ-840" H 2100 3600 50  0001 C CNN
F 3 "" H 2100 3600 50  0001 C CNN
	1    2000 2250
	1    0    0    -1  
$EndComp
$Comp
L Sensor_Pressure:BMP280 U2
U 1 1 60CA9489
P 7300 1350
F 0 "U2" H 7000 1000 50  0000 L CNN
F 1 "BMP280" H 6900 1100 50  0000 L CNN
F 2 "halfr_kicad_footprints:Bosch_LGA-8_2x2.5mm_P0.65mm_ClockwisePinNumbering_Large_pads" H 7300 650 50  0001 C CNN
F 3 "https://ae-bst.resource.bosch.com/media/_tech/media/datasheets/BST-BMP280-DS001.pdf" H 7300 1350 50  0001 C CNN
	1    7300 1350
	1    0    0    -1  
$EndComp
$Comp
L halfr_kicad_symbols:LS010B7DH04 U1
U 1 1 60CAB421
P 10800 1150
F 0 "U1" H 10750 1650 50  0000 L CNN
F 1 "LS010B7DH04" H 10550 1550 50  0000 L CNN
F 2 "halfr_kicad_footprints:AYF531035" H 10600 1150 50  0001 C CNN
F 3 "https://media.digikey.com/pdf/Data%20Sheets/Sharp%20PDFs/LS027B7DH01_Rev_Jun_2010.pdf" H 10600 1150 50  0001 C CNN
	1    10800 1150
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR06
U 1 1 60CADEA3
P 7300 1750
F 0 "#PWR06" H 7300 1500 50  0001 C CNN
F 1 "GND" H 7305 1577 50  0000 C CNN
F 2 "" H 7300 1750 50  0001 C CNN
F 3 "" H 7300 1750 50  0001 C CNN
	1    7300 1750
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR011
U 1 1 60CAE517
P 9650 2050
F 0 "#PWR011" H 9650 1800 50  0001 C CNN
F 1 "GND" H 9655 1877 50  0000 C CNN
F 2 "" H 9650 2050 50  0001 C CNN
F 3 "" H 9650 2050 50  0001 C CNN
	1    9650 2050
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR03
U 1 1 60CAEDE4
P 9650 1250
F 0 "#PWR03" H 9650 1000 50  0001 C CNN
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
Text GLabel 9200 1350 0    50   Input ~ 0
LCD_DISP
Wire Wire Line
	9650 1650 9650 1750
Connection ~ 9650 1750
Wire Wire Line
	9650 1750 9650 1850
Connection ~ 9650 1850
Text GLabel 6700 1450 0    50   Input ~ 0
BMP_CS
Text GLabel 6700 1350 0    50   Input ~ 0
BMP_SDO
Text GLabel 2750 1200 2    50   Input ~ 0
LCD_SCLK
Text GLabel 2750 2050 2    50   Input ~ 0
LCD_SDI
Text GLabel 2750 1100 2    50   Input ~ 0
LCD_CS
Text GLabel 2750 1850 2    50   Input ~ 0
LCD_DISP
Wire Wire Line
	2750 1850 2600 1850
Wire Wire Line
	2600 2050 2750 2050
Wire Wire Line
	2750 1950 2600 1950
Text GLabel 2750 2500 2    50   Input ~ 0
BMP_SDO
Wire Wire Line
	1400 2900 1250 2900
Wire Wire Line
	1250 2800 1400 2800
Wire Wire Line
	1400 3750 1250 3750
Wire Wire Line
	1250 3200 1400 3200
Wire Wire Line
	7400 950  7400 900 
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
	9200 1350 9400 1350
Wire Wire Line
	9400 1650 9400 1350
Connection ~ 9400 1350
Wire Wire Line
	9150 1650 9150 1450
Connection ~ 9150 1450
Wire Wire Line
	9650 1850 9650 2050
$Comp
L power:GND #PWR08
U 1 1 60CC1589
P 8900 2050
F 0 "#PWR08" H 8900 1800 50  0001 C CNN
F 1 "GND" H 8905 1877 50  0000 C CNN
F 2 "" H 8900 2050 50  0001 C CNN
F 3 "" H 8900 2050 50  0001 C CNN
	1    8900 2050
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR09
U 1 1 60CC1B6B
P 9150 2050
F 0 "#PWR09" H 9150 1800 50  0001 C CNN
F 1 "GND" H 9155 1877 50  0000 C CNN
F 2 "" H 9150 2050 50  0001 C CNN
F 3 "" H 9150 2050 50  0001 C CNN
	1    9150 2050
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR010
U 1 1 60CC1D24
P 9400 2050
F 0 "#PWR010" H 9400 1800 50  0001 C CNN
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
Wire Wire Line
	7300 950  7300 900 
Wire Wire Line
	7300 900  7400 900 
Connection ~ 7400 900 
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
P 4900 4050
F 0 "D1" H 4893 3795 50  0000 C CNN
F 1 "LED" H 4893 3886 50  0000 C CNN
F 2 "LED_SMD:LED_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 4900 4050 50  0001 C CNN
F 3 "~" H 4900 4050 50  0001 C CNN
	1    4900 4050
	-1   0    0    1   
$EndComp
Wire Wire Line
	1400 3450 1250 3450
Wire Wire Line
	9150 1450 9850 1450
$Comp
L Device:R R2
U 1 1 60D85108
P 4600 4050
F 0 "R2" V 4393 4050 50  0000 C CNN
F 1 "1K" V 4484 4050 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 4530 4050 50  0001 C CNN
F 3 "~" H 4600 4050 50  0001 C CNN
	1    4600 4050
	0    1    1    0   
$EndComp
$Comp
L power:GND #PWR020
U 1 1 60D85BD7
P 5050 4050
F 0 "#PWR020" H 5050 3800 50  0001 C CNN
F 1 "GND" V 5055 3922 50  0000 R CNN
F 2 "" H 5050 4050 50  0001 C CNN
F 3 "" H 5050 4050 50  0001 C CNN
	1    5050 4050
	0    -1   -1   0   
$EndComp
Text GLabel 4500 2350 2    50   Input ~ 0
SWDCLK
Text GLabel 4500 2250 2    50   Input ~ 0
SWDIO
Text GLabel 2750 2700 2    50   Input ~ 0
SWDCLK
Text GLabel 2750 2600 2    50   Input ~ 0
SWDIO
$Comp
L power:GND #PWR018
U 1 1 60D4B6E9
P 9450 4100
F 0 "#PWR018" H 9450 3850 50  0001 C CNN
F 1 "GND" H 9455 3927 50  0000 C CNN
F 2 "" H 9450 4100 50  0001 C CNN
F 3 "" H 9450 4100 50  0001 C CNN
	1    9450 4100
	1    0    0    -1  
$EndComp
Text GLabel 9750 3100 0    50   Input ~ 0
BMA_CS
Text GLabel 9750 2950 0    50   Input ~ 0
BMA_INT1
Text GLabel 9750 2850 0    50   Input ~ 0
BMA_INT2
$Comp
L Device:C C9
U 1 1 60D57552
P 9450 3800
F 0 "C9" H 9200 3850 50  0000 L CNN
F 1 "0.1uF" H 9150 3700 50  0000 L CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 9488 3650 50  0001 C CNN
F 3 "~" H 9450 3800 50  0001 C CNN
	1    9450 3800
	-1   0    0    -1  
$EndComp
Text GLabel 1250 2800 0    50   Input ~ 0
SENSOR_SCL
Text GLabel 4450 4050 0    50   Input ~ 0
LED
Text GLabel 2750 900  2    50   Input ~ 0
SW1
Text GLabel 1250 900  0    50   Input ~ 0
SW2
Text GLabel 1250 2900 0    50   Input ~ 0
SW3
Text GLabel 6750 3350 0    50   Input ~ 0
BUZZER_PIN
Wire Wire Line
	7250 3350 7200 3350
Wire Wire Line
	6900 3350 6750 3350
$Comp
L power:GND #PWR017
U 1 1 60E02D2C
P 7550 3550
F 0 "#PWR017" H 7550 3300 50  0001 C CNN
F 1 "GND" H 7555 3377 50  0000 C CNN
F 2 "" H 7550 3550 50  0001 C CNN
F 3 "" H 7550 3550 50  0001 C CNN
	1    7550 3550
	1    0    0    -1  
$EndComp
Text GLabel 2750 2350 2    50   Input ~ 0
BUZZER_PIN
Wire Wire Line
	9850 1550 9850 1450
Connection ~ 9850 1450
Wire Wire Line
	8900 1450 8900 1650
Connection ~ 8900 1450
Wire Wire Line
	8900 1450 9150 1450
$Comp
L power:VCC #PWR05
U 1 1 60D24026
P 8800 1450
F 0 "#PWR05" H 8800 1300 50  0001 C CNN
F 1 "VCC" V 8800 1650 50  0000 C CNN
F 2 "" H 8800 1450 50  0001 C CNN
F 3 "" H 8800 1450 50  0001 C CNN
	1    8800 1450
	0    -1   -1   0   
$EndComp
Wire Wire Line
	2750 2600 2600 2600
Wire Wire Line
	2600 2700 2750 2700
$Comp
L power:VCC #PWR015
U 1 1 60D4534E
P 1250 3550
F 0 "#PWR015" H 1250 3400 50  0001 C CNN
F 1 "VCC" V 1265 3677 50  0000 L CNN
F 2 "" H 1250 3550 50  0001 C CNN
F 3 "" H 1250 3550 50  0001 C CNN
	1    1250 3550
	0    -1   -1   0   
$EndComp
$Comp
L power:VCC #PWR016
U 1 1 60D4567E
P 1250 3650
F 0 "#PWR016" H 1250 3500 50  0001 C CNN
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
	1400 4050 1250 4050
$Comp
L power:GND #PWR01
U 1 1 60D61745
P 2750 800
F 0 "#PWR01" H 2750 550 50  0001 C CNN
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
NoConn ~ 2600 3650
NoConn ~ 2600 3850
NoConn ~ 1400 1950
NoConn ~ 1400 2350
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
	8350 2450 11150 2450
Wire Notes Line
	11150 2450 11150 4350
Wire Notes Line
	11150 4350 8350 4350
Wire Notes Line
	8350 4350 8350 2450
Wire Notes Line
	3550 550  550  550 
Wire Notes Line
	550  550  550  4350
Wire Notes Line
	550  4350 3550 4350
Wire Notes Line
	3550 550  3550 4350
Wire Notes Line
	6050 2450 8250 2450
Wire Notes Line
	8250 2450 8250 4350
Wire Notes Line
	8250 4350 6050 4350
Wire Notes Line
	6050 4350 6050 2450
Wire Notes Line
	3650 3650 5950 3650
Wire Notes Line
	5950 3650 5950 4350
Wire Notes Line
	5950 4350 3650 4350
Wire Notes Line
	3650 4350 3650 3650
Wire Wire Line
	2750 2350 2600 2350
$Comp
L Device:C C1
U 1 1 610B44BB
P 7650 1250
F 0 "C1" H 7550 1150 50  0000 C CNN
F 1 "0.1uF" H 7500 1350 50  0000 C CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 7688 1100 50  0001 C CNN
F 3 "~" H 7650 1250 50  0001 C CNN
	1    7650 1250
	-1   0    0    1   
$EndComp
$Comp
L halfr_kicad_symbols:BMA400 U4
U 1 1 60D4953B
P 10750 3350
F 0 "U4" H 10750 4117 50  0000 C CNN
F 1 "BMA400" H 10750 4026 50  0000 C CNN
F 2 "halfr_kicad_footprints:XDCR_BMA400_Large_pads" H 10750 3350 50  0001 L BNN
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
Wire Wire Line
	9800 3850 9800 3950
Connection ~ 9800 3950
Wire Wire Line
	9800 3950 9800 4050
Wire Wire Line
	9900 3750 9900 3650
Connection ~ 9900 3650
Wire Wire Line
	10350 3650 9900 3650
Wire Wire Line
	9900 3750 10350 3750
Wire Wire Line
	9450 4050 9450 3950
NoConn ~ 1400 1300
Wire Wire Line
	2750 3750 2600 3750
Text GLabel 1250 2050 0    50   Input ~ 0
LED
Wire Wire Line
	2750 2900 2600 2900
Wire Wire Line
	1250 2050 1400 2050
Wire Wire Line
	1250 1200 1400 1200
Text GLabel 2600 4050 2    50   Input ~ 0
BATT_LEVEL
Wire Wire Line
	1400 3000 1250 3000
Wire Wire Line
	2750 2150 2600 2150
Wire Wire Line
	1400 900  1250 900 
Wire Wire Line
	9650 950  10450 950 
Wire Wire Line
	9650 1850 10450 1850
Wire Wire Line
	9650 1050 10450 1050
Wire Wire Line
	9650 1150 10450 1150
Wire Wire Line
	9650 1250 10450 1250
Wire Wire Line
	9400 1350 10450 1350
Wire Wire Line
	9850 1450 10450 1450
Wire Wire Line
	9850 1550 10450 1550
Wire Wire Line
	9650 1650 10450 1650
Wire Wire Line
	9650 1750 10450 1750
Wire Wire Line
	9750 3400 10350 3400
Wire Wire Line
	9750 3100 10350 3100
Wire Wire Line
	9750 3200 10350 3200
Wire Wire Line
	9750 3300 10350 3300
Wire Wire Line
	9750 2950 10350 2950
Wire Wire Line
	9750 2850 10350 2850
Wire Wire Line
	9800 3950 10350 3950
Wire Wire Line
	9800 3850 10350 3850
$Comp
L Connector_Generic:Conn_01x04 J1
U 1 1 610869F2
P 4300 2150
F 0 "J1" H 4380 2142 50  0000 L CNN
F 1 "DEBUG" H 4380 2051 50  0000 L CNN
F 2 "halfr_kicad_footprints:Harwin_M20-89004xx_1x04_P2.54mm_Horizontal_modified" H 4300 2150 50  0001 C CNN
F 3 "~" H 4300 2150 50  0001 C CNN
	1    4300 2150
	-1   0    0    -1  
$EndComp
$Comp
L Connector_Generic:Conn_01x01 J4
U 1 1 6110AF79
P 8000 3100
F 0 "J4" H 7950 3200 50  0000 L CNN
F 1 "BUZZER" H 7850 3000 50  0000 L CNN
F 2 "halfr_kicad_footprints:SPRING_FOOTPRINT_IMPROVED" H 8000 3100 50  0001 C CNN
F 3 "~" H 8000 3100 50  0001 C CNN
	1    8000 3100
	1    0    0    -1  
$EndComp
Wire Wire Line
	1400 1750 1250 1750
Wire Wire Line
	1400 1650 1250 1650
Wire Wire Line
	1250 2500 1400 2500
Text GLabel 1250 3000 0    50   Input ~ 0
XL2
Text GLabel 1250 2150 0    50   Input ~ 0
XL1
Wire Wire Line
	1400 2150 1250 2150
$Comp
L Device:Crystal Y1
U 1 1 61207109
P 4800 950
F 0 "Y1" H 4800 1218 50  0000 C CNN
F 1 "32.768kHz" H 4800 1127 50  0000 C CNN
F 2 "Crystal:Crystal_SMD_2012-2Pin_2.0x1.2mm_HandSoldering" H 4800 950 50  0001 C CNN
F 3 "~" H 4800 950 50  0001 C CNN
	1    4800 950 
	1    0    0    -1  
$EndComp
Text GLabel 5150 1000 2    50   Input ~ 0
XL2
$Comp
L Device:C C7
U 1 1 61207ED6
P 5100 1200
F 0 "C7" H 5215 1246 50  0000 L CNN
F 1 "12pF" H 5215 1155 50  0000 L CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 5138 1050 50  0001 C CNN
F 3 "~" H 5100 1200 50  0001 C CNN
	1    5100 1200
	1    0    0    -1  
$EndComp
$Comp
L Device:C C6
U 1 1 612082E7
P 4500 1200
F 0 "C6" H 4615 1246 50  0000 L CNN
F 1 "12pF" H 4615 1155 50  0000 L CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 4538 1050 50  0001 C CNN
F 3 "~" H 4500 1200 50  0001 C CNN
	1    4500 1200
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR013
U 1 1 61208992
P 4500 1350
F 0 "#PWR013" H 4500 1100 50  0001 C CNN
F 1 "GND" H 4505 1177 50  0000 C CNN
F 2 "" H 4500 1350 50  0001 C CNN
F 3 "" H 4500 1350 50  0001 C CNN
	1    4500 1350
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR014
U 1 1 6120925B
P 5100 1350
F 0 "#PWR014" H 5100 1100 50  0001 C CNN
F 1 "GND" H 5105 1177 50  0000 C CNN
F 2 "" H 5100 1350 50  0001 C CNN
F 3 "" H 5100 1350 50  0001 C CNN
	1    5100 1350
	1    0    0    -1  
$EndComp
Wire Wire Line
	5100 1000 5100 950 
Wire Wire Line
	4950 950  5100 950 
Wire Wire Line
	4500 1000 4500 950 
Wire Wire Line
	4500 950  4650 950 
Wire Wire Line
	5150 1000 5100 1000
Text GLabel 1250 1750 0    50   Input ~ 0
VBUS
Text GLabel 1250 3950 0    50   Input ~ 0
SW4
Text GLabel 9750 3300 0    50   Input ~ 0
SENSOR_SDA
Text GLabel 9750 3200 0    50   Input ~ 0
SENSOR_SCL
Text GLabel 6700 1250 0    50   Input ~ 0
SENSOR_SDA
Text GLabel 6700 1150 0    50   Input ~ 0
SENSOR_SCL
Wire Wire Line
	6900 1150 6700 1150
Wire Wire Line
	6700 1250 6900 1250
Wire Wire Line
	6900 1350 6700 1350
Wire Wire Line
	6700 1450 6900 1450
Wire Wire Line
	2600 3550 2750 3550
Wire Wire Line
	1400 2250 1250 2250
Text GLabel 2750 3350 2    50   Input ~ 0
BMP_CS
Text GLabel 1400 1000 0    50   Input ~ 0
SENSOR_SDA
$Comp
L Connector_Generic:Conn_01x02 J2
U 1 1 61190631
P 4200 3150
F 0 "J2" H 4280 3142 50  0000 L CNN
F 1 "Battery_lipo" H 4280 3051 50  0000 L CNN
F 2 "halfr_kicad_footprints:SIMPLE_BATT_CONN" H 4200 3150 50  0001 C CNN
F 3 "~" H 4200 3150 50  0001 C CNN
	1    4200 3150
	-1   0    0    -1  
$EndComp
Wire Wire Line
	4400 3250 4450 3250
Wire Wire Line
	2750 2250 2600 2250
Wire Notes Line
	550  4450 550  5050
Wire Notes Line
	550  5050 4550 5050
Wire Notes Line
	4550 5050 4550 4450
Wire Notes Line
	4550 4450 550  4450
Wire Wire Line
	1250 1400 1400 1400
Text GLabel 2750 2250 2    50   Input ~ 0
PMIC_CHG
Text GLabel 4650 3000 2    50   Input ~ 0
VBATT
Wire Wire Line
	9450 3650 9900 3650
Wire Wire Line
	1400 3100 1250 3100
$Comp
L power:VCC #PWR02
U 1 1 60D379B0
P 5650 2000
F 0 "#PWR02" H 5650 1850 50  0001 C CNN
F 1 "VCC" H 5665 2173 50  0000 C CNN
F 2 "" H 5650 2000 50  0001 C CNN
F 3 "" H 5650 2000 50  0001 C CNN
	1    5650 2000
	-1   0    0    -1  
$EndComp
Wire Wire Line
	5650 2000 5650 2050
Wire Wire Line
	4500 2150 5000 2150
Wire Wire Line
	5650 2400 5650 2350
$Comp
L power:GND #PWR04
U 1 1 60D380E3
P 5650 2400
F 0 "#PWR04" H 5650 2150 50  0001 C CNN
F 1 "GND" H 5655 2227 50  0000 C CNN
F 2 "" H 5650 2400 50  0001 C CNN
F 3 "" H 5650 2400 50  0001 C CNN
	1    5650 2400
	-1   0    0    -1  
$EndComp
Wire Wire Line
	5450 2350 5650 2350
Wire Wire Line
	5000 2150 5000 2350
Wire Wire Line
	5000 2350 5050 2350
Wire Wire Line
	5250 2050 4500 2050
Wire Wire Line
	5250 2050 5650 2050
Connection ~ 5250 2050
$Comp
L Device:Q_NMOS_GSD Q1
U 1 1 60D20D91
P 5250 2250
F 0 "Q1" V 5499 2250 50  0000 C CNN
F 1 "Si2302" V 5590 2250 50  0000 C CNN
F 2 "Package_TO_SOT_SMD:SOT-23" H 5450 2350 50  0001 C CNN
F 3 "~" H 5250 2250 50  0001 C CNN
	1    5250 2250
	0    -1   1    0   
$EndComp
$Comp
L halfr_kicad_symbols:NPM1100-CAAA-R IC2
U 1 1 6127F946
P 2200 5750
F 0 "IC2" H 2950 6015 50  0000 C CNN
F 1 "NPM1100-CAAA-R" H 2950 5924 50  0000 C CNN
F 2 "halfr_kicad_footprints:BGA25C40P5X5_208X208X52" H 3550 5850 50  0001 L CNN
F 3 "https://infocenter.nordicsemi.com/pdf/nPM1100_PS_v1.0.pdf" H 3550 5750 50  0001 L CNN
F 4 "NPM1100 POWER MANAGEMENT IC" H 3550 5650 50  0001 L CNN "Description"
F 5 "0.522" H 3550 5550 50  0001 L CNN "Height"
F 6 "Nordic Semiconductor" H 3550 5450 50  0001 L CNN "Manufacturer_Name"
F 7 "NPM1100-CAAA-R" H 3550 5350 50  0001 L CNN "Manufacturer_Part_Number"
F 8 "949-NPM1100-CAAA-R" H 3550 5250 50  0001 L CNN "Mouser Part Number"
F 9 "https://www.mouser.co.uk/ProductDetail/Nordic-Semiconductor/nPM1100-CAAA-R?qs=TuK3vfAjtkX6Y1svXvOxyA%3D%3D" H 3550 5150 50  0001 L CNN "Mouser Price/Stock"
F 10 "NPM1100-CAAA-R" H 3550 5050 50  0001 L CNN "Arrow Part Number"
F 11 "https://www.arrow.com/en/products/npm1100-caaa-r/nordic-semiconductor?region=nac" H 3550 4950 50  0001 L CNN "Arrow Price/Stock"
	1    2200 5750
	1    0    0    -1  
$EndComp
Text GLabel 1250 6300 0    50   Input ~ 0
VBUS
Wire Wire Line
	2150 6300 2150 6250
Wire Wire Line
	2150 6250 2200 6250
Wire Wire Line
	2200 6350 2150 6350
Wire Wire Line
	2150 6350 2150 6300
Connection ~ 2150 6300
NoConn ~ 2200 5850
Text GLabel 3800 6000 2    50   Input ~ 0
VBATT
$Comp
L power:GND #PWR031
U 1 1 6127FD72
P 3700 6850
F 0 "#PWR031" H 3700 6600 50  0001 C CNN
F 1 "GND" V 3705 6722 50  0000 R CNN
F 2 "" H 3700 6850 50  0001 C CNN
F 3 "" H 3700 6850 50  0001 C CNN
	1    3700 6850
	0    -1   -1   0   
$EndComp
$Comp
L power:GND #PWR029
U 1 1 61280413
P 3800 6250
F 0 "#PWR029" H 3800 6000 50  0001 C CNN
F 1 "GND" V 3805 6122 50  0000 R CNN
F 2 "" H 3800 6250 50  0001 C CNN
F 3 "" H 3800 6250 50  0001 C CNN
	1    3800 6250
	0    -1   -1   0   
$EndComp
Text GLabel 3700 6750 2    50   Input ~ 0
PMIC_CHG
Text GLabel 3700 6650 2    50   Input ~ 0
PMIC_ERR
$Comp
L power:GND #PWR024
U 1 1 612968BF
P 3800 5800
F 0 "#PWR024" H 3800 5550 50  0001 C CNN
F 1 "GND" V 3805 5672 50  0000 R CNN
F 2 "" H 3800 5800 50  0001 C CNN
F 3 "" H 3800 5800 50  0001 C CNN
	1    3800 5800
	0    -1   -1   0   
$EndComp
Wire Wire Line
	2200 6650 2150 6650
Wire Wire Line
	2150 6650 2150 6550
Wire Wire Line
	2150 6450 2200 6450
Wire Wire Line
	2200 6550 2150 6550
Connection ~ 2150 6550
Wire Wire Line
	2150 6550 2150 6450
$Comp
L power:GND #PWR032
U 1 1 612ADA1C
P 2200 6950
F 0 "#PWR032" H 2200 6700 50  0001 C CNN
F 1 "GND" V 2205 6822 50  0000 R CNN
F 2 "" H 2200 6950 50  0001 C CNN
F 3 "" H 2200 6950 50  0001 C CNN
	1    2200 6950
	0    1    1    0   
$EndComp
Wire Wire Line
	2200 6750 2150 6750
Wire Wire Line
	2150 6750 2150 6800
Wire Wire Line
	2150 6850 2200 6850
Text GLabel 1400 6800 0    50   Input ~ 0
PMIC_SYS_OUT
Connection ~ 2150 6800
Wire Wire Line
	2150 6800 2150 6850
Text GLabel 1250 3450 0    50   Input ~ 0
PMIC_SYS_OUT
NoConn ~ 2200 6050
$Comp
L power:GND #PWR028
U 1 1 612C6B86
P 2200 6150
F 0 "#PWR028" H 2200 5900 50  0001 C CNN
F 1 "GND" V 2205 6022 50  0000 R CNN
F 2 "" H 2200 6150 50  0001 C CNN
F 3 "" H 2200 6150 50  0001 C CNN
	1    2200 6150
	0    1    1    0   
$EndComp
Wire Wire Line
	3700 6150 3750 6150
Wire Wire Line
	3700 6350 3750 6350
Wire Wire Line
	3700 6250 3750 6250
Connection ~ 3750 6250
Wire Wire Line
	3750 6350 3750 6250
Wire Wire Line
	3750 6250 3800 6250
Wire Wire Line
	3750 6150 3750 6250
Wire Wire Line
	3700 5750 3750 5750
Wire Wire Line
	3750 5750 3750 5800
Wire Wire Line
	3750 5800 3800 5800
Wire Wire Line
	3700 5850 3750 5850
Wire Wire Line
	3750 5850 3750 5800
Connection ~ 3750 5800
Wire Wire Line
	3700 5950 3750 5950
Wire Wire Line
	3750 5950 3750 6000
Wire Wire Line
	3750 6000 3800 6000
Wire Wire Line
	3700 6050 3750 6050
Wire Wire Line
	3750 6050 3750 6000
Connection ~ 3750 6000
Text Notes 1050 5400 0    50   ~ 0
Config 1 in nPM1100_PS_v1.0.pdf
$Comp
L Device:R R3
U 1 1 613232B2
P 4300 6800
F 0 "R3" H 4370 6846 50  0000 L CNN
F 1 "4K7" H 4370 6755 50  0000 L CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 4230 6800 50  0001 C CNN
F 3 "~" H 4300 6800 50  0001 C CNN
	1    4300 6800
	1    0    0    -1  
$EndComp
$Comp
L Device:R R4
U 1 1 6132421E
P 4600 6800
F 0 "R4" H 4670 6846 50  0000 L CNN
F 1 "10K" H 4670 6755 50  0000 L CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 4530 6800 50  0001 C CNN
F 3 "~" H 4600 6800 50  0001 C CNN
	1    4600 6800
	1    0    0    -1  
$EndComp
Wire Wire Line
	3700 6550 4300 6550
Wire Wire Line
	4300 6550 4300 6650
Wire Wire Line
	3700 6450 4600 6450
Wire Wire Line
	4600 6450 4600 6650
$Comp
L power:GND #PWR033
U 1 1 61338713
P 4300 6950
F 0 "#PWR033" H 4300 6700 50  0001 C CNN
F 1 "GND" H 4305 6777 50  0000 C CNN
F 2 "" H 4300 6950 50  0001 C CNN
F 3 "" H 4300 6950 50  0001 C CNN
	1    4300 6950
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR034
U 1 1 61338E03
P 4600 6950
F 0 "#PWR034" H 4600 6700 50  0001 C CNN
F 1 "GND" H 4605 6777 50  0000 C CNN
F 2 "" H 4600 6950 50  0001 C CNN
F 3 "" H 4600 6950 50  0001 C CNN
	1    4600 6950
	1    0    0    -1  
$EndComp
Text GLabel 2750 1300 2    50   Input ~ 0
PMIC_ERR
$Comp
L Device:C C14
U 1 1 6134C6BA
P 1600 7000
F 0 "C14" H 1486 6954 50  0000 R CNN
F 1 "22uF" H 1486 7045 50  0000 R CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 1638 6850 50  0001 C CNN
F 3 "~" H 1600 7000 50  0001 C CNN
	1    1600 7000
	1    0    0    1   
$EndComp
Wire Wire Line
	1400 6800 1600 6800
Wire Wire Line
	1600 6850 1600 6800
Connection ~ 1600 6800
Wire Wire Line
	1600 6800 2150 6800
$Comp
L power:GND #PWR035
U 1 1 6135FDDF
P 1600 7150
F 0 "#PWR035" H 1600 6900 50  0001 C CNN
F 1 "GND" H 1605 6977 50  0000 C CNN
F 2 "" H 1600 7150 50  0001 C CNN
F 3 "" H 1600 7150 50  0001 C CNN
	1    1600 7150
	1    0    0    -1  
$EndComp
Text GLabel 2100 6550 0    50   Input ~ 0
PMIC_BUCK
Wire Wire Line
	2100 6550 2150 6550
Text GLabel 2200 5950 0    50   Input ~ 0
PMIC_BUCK
$Comp
L Device:C C13
U 1 1 6136A2F0
P 1400 6500
F 0 "C13" H 1286 6454 50  0000 R CNN
F 1 "2.2uF" H 1286 6545 50  0000 R CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 1438 6350 50  0001 C CNN
F 3 "~" H 1400 6500 50  0001 C CNN
	1    1400 6500
	1    0    0    1   
$EndComp
$Comp
L power:GND #PWR030
U 1 1 613A9FD0
P 1400 6650
F 0 "#PWR030" H 1400 6400 50  0001 C CNN
F 1 "GND" V 1405 6522 50  0000 R CNN
F 2 "" H 1400 6650 50  0001 C CNN
F 3 "" H 1400 6650 50  0001 C CNN
	1    1400 6650
	0    1    1    0   
$EndComp
Wire Wire Line
	1250 6300 1400 6300
Wire Wire Line
	1400 6350 1400 6300
Connection ~ 1400 6300
Wire Wire Line
	1400 6300 2150 6300
Text GLabel 1250 1850 0    50   Input ~ 0
BMA_SDO
Text GLabel 7550 800  0    50   Input ~ 0
BMP_VCC
$Comp
L Device:C C2
U 1 1 613CAC8E
P 7950 1250
F 0 "C2" H 7850 1150 50  0000 C CNN
F 1 "0.1uF" H 7800 1350 50  0000 C CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 7988 1100 50  0001 C CNN
F 3 "~" H 7950 1250 50  0001 C CNN
	1    7950 1250
	-1   0    0    1   
$EndComp
Wire Wire Line
	7950 900  7950 1100
Wire Wire Line
	7400 900  7650 900 
Wire Wire Line
	7650 1100 7650 900 
Connection ~ 7650 900 
Wire Wire Line
	7650 900  7950 900 
Wire Wire Line
	7550 800  7650 800 
Wire Wire Line
	7650 800  7650 900 
Wire Wire Line
	7300 1650 7300 1700
Wire Wire Line
	7300 1700 7400 1700
Wire Wire Line
	7950 1700 7950 1400
Connection ~ 7300 1700
Wire Wire Line
	7300 1700 7300 1750
Wire Wire Line
	7650 1400 7650 1700
Connection ~ 7650 1700
Wire Wire Line
	7650 1700 7950 1700
Wire Wire Line
	7400 1650 7400 1700
Connection ~ 7400 1700
Wire Wire Line
	7400 1700 7650 1700
$Comp
L Device:C C8
U 1 1 61419738
P 9150 3800
F 0 "C8" H 8900 3850 50  0000 L CNN
F 1 "0.1uF" H 8850 3700 50  0000 L CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 9188 3650 50  0001 C CNN
F 3 "~" H 9150 3800 50  0001 C CNN
	1    9150 3800
	1    0    0    -1  
$EndComp
Wire Wire Line
	9450 3650 9150 3650
Connection ~ 9450 3650
Wire Wire Line
	9150 3650 9000 3650
Connection ~ 9150 3650
Wire Wire Line
	9150 3950 9150 4050
Connection ~ 9450 4050
Wire Wire Line
	9450 4050 9800 4050
Text GLabel 9000 3650 0    50   Input ~ 0
BMA_VCC
Text GLabel 1250 3100 0    50   Input ~ 0
BMA_VCC
Text GLabel 2750 3450 2    50   Input ~ 0
BMP_VCC
Text GLabel 1450 4600 0    50   Input ~ 0
SW1
Text GLabel 1450 4900 0    50   Input ~ 0
SW2
Text GLabel 3150 4900 0    50   Input ~ 0
SW3
Text GLabel 3150 4600 0    50   Input ~ 0
SW4
$Comp
L halfr_kicad_symbols:LIS2MDLTR IC1
U 1 1 61473966
P 9450 5050
F 0 "IC1" H 9450 5550 50  0000 C CNN
F 1 "LIS2MDLTR" H 9450 5450 50  0000 C CNN
F 2 "halfr_kicad_footprints:XDCR_BMA400_Large_pads" H 11000 5150 50  0001 L CNN
F 3 "http://www.st.com/content/ccc/resource/technical/document/datasheet/group3/29/13/d1/e0/9a/4d/4f/30/DM00395193/files/DM00395193.pdf/jcr:content/translations/en.DM00395193.pdf" H 11000 5050 50  0001 L CNN
F 4 "Board Mount Hall Effect / Magnetic Sensors" H 11000 4950 50  0001 L CNN "Description"
F 5 "" H 11000 4850 50  0001 L CNN "Height"
F 6 "511-LIS2MDLTR" H 11000 4750 50  0001 L CNN "Mouser Part Number"
F 7 "https://www.mouser.co.uk/ProductDetail/STMicroelectronics/LIS2MDLTR?qs=5aG0NVq1C4wS0n6b5NiBNQ%3D%3D" H 11000 4650 50  0001 L CNN "Mouser Price/Stock"
F 8 "STMicroelectronics" H 11000 4550 50  0001 L CNN "Manufacturer_Name"
F 9 "LIS2MDLTR" H 11000 4450 50  0001 L CNN "Manufacturer_Part_Number"
	1    9450 5050
	1    0    0    -1  
$EndComp
Wire Notes Line
	550  5150 5150 5150
Wire Notes Line
	5150 5150 5150 7700
Wire Notes Line
	5150 7700 550  7700
Wire Notes Line
	550  7700 550  5150
NoConn ~ 10150 5200
NoConn ~ 10150 5300
NoConn ~ 8800 4900
Wire Wire Line
	10150 5000 10250 5000
Wire Wire Line
	10250 5000 10250 5050
Wire Wire Line
	10250 5100 10150 5100
Wire Wire Line
	10250 5050 10350 5050
Connection ~ 10250 5050
Wire Wire Line
	10250 5050 10250 5100
$Comp
L power:GND #PWR023
U 1 1 614CF87C
P 8800 5300
F 0 "#PWR023" H 8800 5050 50  0001 C CNN
F 1 "GND" H 8805 5127 50  0000 C CNN
F 2 "" H 8800 5300 50  0001 C CNN
F 3 "" H 8800 5300 50  0001 C CNN
	1    8800 5300
	1    0    0    -1  
$EndComp
Text GLabel 10700 5050 2    50   Input ~ 0
MAG_VCC
$Comp
L power:GND #PWR021
U 1 1 614D09B2
P 10150 4900
F 0 "#PWR021" H 10150 4650 50  0001 C CNN
F 1 "GND" V 10155 4772 50  0000 R CNN
F 2 "" H 10150 4900 50  0001 C CNN
F 3 "" H 10150 4900 50  0001 C CNN
	1    10150 4900
	0    -1   -1   0   
$EndComp
Text GLabel 8800 5100 0    50   Input ~ 0
SENSOR_SDA
Text GLabel 8800 4800 0    50   Input ~ 0
SENSOR_SCL
Text GLabel 8800 5000 0    50   Input ~ 0
MAG_CS
Text GLabel 10150 4800 2    50   Input ~ 0
MAG_INT
$Comp
L Device:C C10
U 1 1 614D2B43
P 8500 5400
F 0 "C10" H 8386 5354 50  0000 R CNN
F 1 "220nF" H 8386 5445 50  0000 R CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 8538 5250 50  0001 C CNN
F 3 "~" H 8500 5400 50  0001 C CNN
	1    8500 5400
	1    0    0    1   
$EndComp
Wire Wire Line
	8800 5200 8500 5200
Wire Wire Line
	8500 5200 8500 5250
$Comp
L power:GND #PWR025
U 1 1 614DE476
P 8500 5550
F 0 "#PWR025" H 8500 5300 50  0001 C CNN
F 1 "GND" H 8505 5377 50  0000 C CNN
F 2 "" H 8500 5550 50  0001 C CNN
F 3 "" H 8500 5550 50  0001 C CNN
	1    8500 5550
	1    0    0    -1  
$EndComp
$Comp
L Device:C C11
U 1 1 614F4BDB
P 10350 5500
F 0 "C11" H 10236 5454 50  0000 R CNN
F 1 "0.1uF" H 10236 5545 50  0000 R CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 10388 5350 50  0001 C CNN
F 3 "~" H 10350 5500 50  0001 C CNN
	1    10350 5500
	1    0    0    1   
$EndComp
$Comp
L Device:C C12
U 1 1 614F5825
P 10600 5500
F 0 "C12" H 10485 5454 50  0000 R CNN
F 1 "10uF" H 10485 5545 50  0000 R CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 10638 5350 50  0001 C CNN
F 3 "~" H 10600 5500 50  0001 C CNN
	1    10600 5500
	-1   0    0    1   
$EndComp
$Comp
L power:GND #PWR026
U 1 1 614F5C3E
P 10350 5650
F 0 "#PWR026" H 10350 5400 50  0001 C CNN
F 1 "GND" H 10355 5477 50  0000 C CNN
F 2 "" H 10350 5650 50  0001 C CNN
F 3 "" H 10350 5650 50  0001 C CNN
	1    10350 5650
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR027
U 1 1 614F60CB
P 10600 5650
F 0 "#PWR027" H 10600 5400 50  0001 C CNN
F 1 "GND" H 10605 5477 50  0000 C CNN
F 2 "" H 10600 5650 50  0001 C CNN
F 3 "" H 10600 5650 50  0001 C CNN
	1    10600 5650
	1    0    0    -1  
$EndComp
Wire Wire Line
	10350 5350 10350 5050
Connection ~ 10350 5050
Wire Wire Line
	10350 5050 10600 5050
Wire Wire Line
	10600 5350 10600 5050
Text GLabel 2750 1650 2    50   Input ~ 0
MAG_VCC
Text GLabel 2750 1950 2    50   Input ~ 0
MAG_INT
Text GLabel 2750 1750 2    50   Input ~ 0
MAG_CS
Wire Notes Line
	8100 4450 8100 6000
Wire Notes Line
	8100 6000 11150 6000
Wire Notes Line
	11150 6000 11150 4450
Wire Notes Line
	8100 4450 11150 4450
Connection ~ 10600 5050
Wire Wire Line
	10600 5050 10700 5050
$Comp
L Device:R R1
U 1 1 60DF1A6E
P 7050 3350
F 0 "R1" V 6843 3350 50  0000 C CNN
F 1 "1K" V 6934 3350 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 6980 3350 50  0001 C CNN
F 3 "~" H 7050 3350 50  0001 C CNN
	1    7050 3350
	0    -1   -1   0   
$EndComp
Connection ~ 6700 3100
$Comp
L Connector_Generic:Conn_01x01 J3
U 1 1 6110A58D
P 6450 3100
F 0 "J3" H 6400 3000 50  0000 L CNN
F 1 "BACKPLATE" H 6250 3200 50  0000 L CNN
F 2 "halfr_kicad_footprints:SPRING_FOOTPRINT_IMPROVED" H 6450 3100 50  0001 C CNN
F 3 "~" H 6450 3100 50  0001 C CNN
	1    6450 3100
	-1   0    0    1   
$EndComp
$Comp
L power:VCC #PWR012
U 1 1 60DF4BD0
P 6700 3050
F 0 "#PWR012" H 6700 2900 50  0001 C CNN
F 1 "VCC" H 6715 3223 50  0000 C CNN
F 2 "" H 6700 3050 50  0001 C CNN
F 3 "" H 6700 3050 50  0001 C CNN
	1    6700 3050
	1    0    0    -1  
$EndComp
Wire Wire Line
	6650 3100 6700 3100
$Comp
L Device:L L1
U 1 1 60DEB8F6
P 7300 3100
F 0 "L1" V 7450 3050 50  0000 C CNN
F 1 "L" V 7450 3150 50  0000 C CNN
F 2 "halfr_kicad_footprints:CASIO_W217H_INDUCTOR_V2" H 7300 3100 50  0001 C CNN
F 3 "~" H 7300 3100 50  0001 C CNN
	1    7300 3100
	0    -1   -1   0   
$EndComp
$Comp
L Device:Q_NPN_BEC Q2
U 1 1 60DF2762
P 7450 3350
F 0 "Q2" H 7641 3396 50  0000 L CNN
F 1 "BC846" H 7641 3305 50  0000 L CNN
F 2 "Package_TO_SOT_SMD:SOT-23" H 7650 3450 50  0001 C CNN
F 3 "~" H 7450 3350 50  0001 C CNN
	1    7450 3350
	1    0    0    -1  
$EndComp
Wire Wire Line
	7450 3100 7550 3100
Wire Wire Line
	7550 3150 7550 3100
Connection ~ 7550 3100
Wire Wire Line
	7550 3100 7800 3100
$Comp
L power:GND #PWR0101
U 1 1 6178DF67
P 2200 5750
F 0 "#PWR0101" H 2200 5500 50  0001 C CNN
F 1 "GND" V 2205 5622 50  0000 R CNN
F 2 "" H 2200 5750 50  0001 C CNN
F 3 "" H 2200 5750 50  0001 C CNN
	1    2200 5750
	0    1    1    0   
$EndComp
$Comp
L power:GND #PWR0102
U 1 1 6178E901
P 1250 4050
F 0 "#PWR0102" H 1250 3800 50  0001 C CNN
F 1 "GND" V 1255 3922 50  0000 R CNN
F 2 "" H 1250 4050 50  0001 C CNN
F 3 "" H 1250 4050 50  0001 C CNN
	1    1250 4050
	0    1    1    0   
$EndComp
Connection ~ 4500 1000
Wire Wire Line
	4500 1000 4500 1050
Connection ~ 5100 1000
Wire Wire Line
	5100 1000 5100 1050
Wire Wire Line
	4500 1000 4450 1000
Text GLabel 4450 1000 0    50   Input ~ 0
XL1
Wire Notes Line
	5950 550  3650 550 
Wire Notes Line
	3650 550  3650 1650
Wire Notes Line
	3650 1650 5950 1650
Wire Notes Line
	5950 1650 5950 550 
Wire Notes Line
	3650 1750 5950 1750
Wire Notes Line
	5950 1750 5950 2750
Wire Notes Line
	5950 2750 3650 2750
Wire Notes Line
	3650 2750 3650 1750
Wire Notes Line
	3650 2850 5950 2850
Wire Notes Line
	5950 2850 5950 3550
Wire Notes Line
	5950 3550 3650 3550
Wire Notes Line
	3650 3550 3650 2850
$Comp
L power:GND #PWR0103
U 1 1 61889EC2
P 4450 3250
F 0 "#PWR0103" H 4450 3000 50  0001 C CNN
F 1 "GND" V 4455 3122 50  0000 R CNN
F 2 "" H 4450 3250 50  0001 C CNN
F 3 "" H 4450 3250 50  0001 C CNN
	1    4450 3250
	0    -1   -1   0   
$EndComp
Wire Wire Line
	9150 4050 9450 4050
Wire Wire Line
	9450 4100 9450 4050
$Comp
L halfr_kicad_symbols:USB3190-GF-C_REVA2 J9
U 1 1 619CA426
P 7350 5100
F 0 "J9" H 7580 5146 50  0000 L CNN
F 1 "USB3190-GF-C_REVA2" H 6750 5600 50  0000 L CNN
F 2 "halfr_kicad_footprints:GCT_USB3190-GF-C_REVA2" H 7350 5100 50  0001 L BNN
F 3 "" H 7350 5100 50  0001 L BNN
F 4 "GCT" H 7350 5100 50  0001 L BNN "MANUFACTURER"
F 5 "Manufacturer Recommendations" H 7350 5100 50  0001 L BNN "STANDARD"
F 6 "A2" H 7350 5100 50  0001 L BNN "PARTREV"
F 7 "3.95 mm" H 7350 5100 50  0001 L BNN "MAXIMUM_PACKAGE_HEIGHT"
	1    7350 5100
	1    0    0    -1  
$EndComp
Text GLabel 6950 4800 0    50   Input ~ 0
VBUS
Text GLabel 6950 4900 0    50   Input ~ 0
USB_D-
Text GLabel 6950 5000 0    50   Input ~ 0
USB_D+
$Comp
L power:GND #PWR0104
U 1 1 619F84E0
P 6950 5200
F 0 "#PWR0104" H 6950 4950 50  0001 C CNN
F 1 "GND" V 6955 5072 50  0000 R CNN
F 2 "" H 6950 5200 50  0001 C CNN
F 3 "" H 6950 5200 50  0001 C CNN
	1    6950 5200
	0    1    1    0   
$EndComp
NoConn ~ 6950 5100
Text GLabel 1250 2500 0    50   Input ~ 0
USB_D-
Text GLabel 1250 1650 0    50   Input ~ 0
USB_D+
Text Label 3850 6550 0    50   ~ 0
PMIC_ICHG
Text Label 3900 6450 0    50   ~ 0
PMIC_NTC
Text Label 8500 5250 2    50   ~ 0
MAG_C1
Text Label 7550 3100 0    50   ~ 0
BUZZER
Text Label 6700 3100 0    50   ~ 0
BACKPLATE
Wire Wire Line
	6700 3100 6700 3050
Wire Wire Line
	6700 3100 7150 3100
Wire Notes Line
	6300 4450 8000 4450
Wire Notes Line
	8000 4450 8000 5650
Wire Notes Line
	6300 5650 6300 4450
Wire Notes Line
	6300 5650 8000 5650
$Comp
L Device:R R5
U 1 1 6127BC6E
P 4950 3150
F 0 "R5" V 4743 3150 50  0000 C CNN
F 1 "R" V 4834 3150 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 4880 3150 50  0001 C CNN
F 3 "~" H 4950 3150 50  0001 C CNN
	1    4950 3150
	0    -1   -1   0   
$EndComp
$Comp
L Device:R R6
U 1 1 6127C123
P 5400 3150
F 0 "R6" V 5193 3150 50  0000 C CNN
F 1 "R" V 5284 3150 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 5330 3150 50  0001 C CNN
F 3 "~" H 5400 3150 50  0001 C CNN
	1    5400 3150
	0    -1   -1   0   
$EndComp
$Comp
L power:GND #PWR0105
U 1 1 612890BE
P 5550 3150
F 0 "#PWR0105" H 5550 2900 50  0001 C CNN
F 1 "GND" V 5555 3022 50  0000 R CNN
F 2 "" H 5550 3150 50  0001 C CNN
F 3 "" H 5550 3150 50  0001 C CNN
	1    5550 3150
	0    -1   -1   0   
$EndComp
Wire Wire Line
	4650 3000 4600 3000
Wire Wire Line
	4600 3000 4600 3150
Wire Wire Line
	4400 3150 4600 3150
Wire Wire Line
	4600 3150 4800 3150
Connection ~ 4600 3150
Wire Wire Line
	5100 3150 5150 3150
Text GLabel 5200 3000 2    50   Input ~ 0
BATT_LEVEL
Wire Wire Line
	5150 3150 5150 3000
Wire Wire Line
	5150 3000 5200 3000
Connection ~ 5150 3150
Wire Wire Line
	5150 3150 5250 3150
$Comp
L Device:R R7
U 1 1 612DA3D7
P 5450 4650
F 0 "R7" V 5550 4650 50  0000 C CNN
F 1 "10k" V 5450 4650 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 5380 4650 50  0001 C CNN
F 3 "~" H 5450 4650 50  0001 C CNN
	1    5450 4650
	0    1    -1   0   
$EndComp
$Comp
L power:GND #PWR0106
U 1 1 612DB3A8
P 5700 4800
F 0 "#PWR0106" H 5700 4550 50  0001 C CNN
F 1 "GND" V 5705 4672 50  0000 R CNN
F 2 "" H 5700 4800 50  0001 C CNN
F 3 "" H 5700 4800 50  0001 C CNN
	1    5700 4800
	0    -1   1    0   
$EndComp
$Comp
L power:VCC #PWR0107
U 1 1 612DB76F
P 5600 4650
F 0 "#PWR0107" H 5600 4500 50  0001 C CNN
F 1 "VCC" V 5615 4777 50  0000 L CNN
F 2 "" H 5600 4650 50  0001 C CNN
F 3 "" H 5600 4650 50  0001 C CNN
	1    5600 4650
	0    1    -1   0   
$EndComp
$Comp
L Jumper:Jumper_2_Open JP1
U 1 1 612DD548
P 5500 4800
F 0 "JP1" H 5500 4700 50  0000 C CNN
F 1 "Jumper_2_Open" H 5500 4600 50  0000 C CNN
F 2 "Jumper:SolderJumper-2_P1.3mm_Open_RoundedPad1.0x1.5mm" H 5500 4800 50  0001 C CNN
F 3 "~" H 5500 4800 50  0001 C CNN
	1    5500 4800
	1    0    0    -1  
$EndComp
Wire Wire Line
	5200 4800 5000 4800
Wire Wire Line
	5200 4800 5200 4650
Wire Wire Line
	5200 4650 5300 4650
Text GLabel 5000 4800 0    50   Input ~ 0
RESET
Text GLabel 1250 800  0    50   Input ~ 0
RESET
Wire Wire Line
	1250 800  1400 800 
Wire Wire Line
	5200 4800 5300 4800
Connection ~ 5200 4800
Wire Notes Line
	4650 4450 6200 4450
Wire Notes Line
	6200 4450 6200 5050
Wire Notes Line
	6200 5050 4650 5050
Wire Notes Line
	4650 5050 4650 4450
$Comp
L Switch:SW_Push SW1
U 1 1 614AB22D
P 1650 4600
F 0 "SW1" H 1800 4700 50  0000 C CNN
F 1 "SW_Push" H 1400 4700 50  0000 C CNN
F 2 "halfr_kicad_footprints:MICRO_SWITCH_BETTER" H 1650 4800 50  0001 C CNN
F 3 "~" H 1650 4800 50  0001 C CNN
	1    1650 4600
	1    0    0    -1  
$EndComp
$Comp
L Switch:SW_Push SW2
U 1 1 614AB6F7
P 1650 4900
F 0 "SW2" H 1800 5000 50  0000 C CNN
F 1 "SW_Push" H 1400 5000 50  0000 C CNN
F 2 "halfr_kicad_footprints:MICRO_SWITCH_BETTER" H 1650 5100 50  0001 C CNN
F 3 "~" H 1650 5100 50  0001 C CNN
	1    1650 4900
	1    0    0    -1  
$EndComp
$Comp
L Switch:SW_Push SW4
U 1 1 614ABB3A
P 3350 4600
F 0 "SW4" H 3500 4700 50  0000 C CNN
F 1 "SW_Push" H 3100 4700 50  0000 C CNN
F 2 "halfr_kicad_footprints:MICRO_SWITCH_BETTER" H 3350 4800 50  0001 C CNN
F 3 "~" H 3350 4800 50  0001 C CNN
	1    3350 4600
	1    0    0    -1  
$EndComp
$Comp
L Switch:SW_Push SW3
U 1 1 614AC1B2
P 3350 4900
F 0 "SW3" H 3500 5000 50  0000 C CNN
F 1 "SW_Push" H 3100 5000 50  0000 C CNN
F 2 "halfr_kicad_footprints:MICRO_SWITCH_BETTER" H 3350 5100 50  0001 C CNN
F 3 "~" H 3350 5100 50  0001 C CNN
	1    3350 4900
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR0108
U 1 1 614AC518
P 1850 4600
F 0 "#PWR0108" H 1850 4350 50  0001 C CNN
F 1 "GND" V 1855 4472 50  0000 R CNN
F 2 "" H 1850 4600 50  0001 C CNN
F 3 "" H 1850 4600 50  0001 C CNN
	1    1850 4600
	0    -1   -1   0   
$EndComp
$Comp
L power:GND #PWR0109
U 1 1 614AC99F
P 1850 4900
F 0 "#PWR0109" H 1850 4650 50  0001 C CNN
F 1 "GND" V 1855 4772 50  0000 R CNN
F 2 "" H 1850 4900 50  0001 C CNN
F 3 "" H 1850 4900 50  0001 C CNN
	1    1850 4900
	0    -1   -1   0   
$EndComp
$Comp
L power:GND #PWR0110
U 1 1 614ACC59
P 3550 4600
F 0 "#PWR0110" H 3550 4350 50  0001 C CNN
F 1 "GND" V 3555 4472 50  0000 R CNN
F 2 "" H 3550 4600 50  0001 C CNN
F 3 "" H 3550 4600 50  0001 C CNN
	1    3550 4600
	0    -1   -1   0   
$EndComp
$Comp
L power:GND #PWR0111
U 1 1 614AD084
P 3550 4900
F 0 "#PWR0111" H 3550 4650 50  0001 C CNN
F 1 "GND" V 3555 4772 50  0000 R CNN
F 2 "" H 3550 4900 50  0001 C CNN
F 3 "" H 3550 4900 50  0001 C CNN
	1    3550 4900
	0    -1   -1   0   
$EndComp
Text GLabel 9750 3400 0    50   Input ~ 0
BMA_SDO
Wire Wire Line
	1250 1850 1400 1850
Text GLabel 1250 1400 0    50   Input ~ 0
BMA_INT2
Text GLabel 1250 3200 0    50   Input ~ 0
BMA_INT1
Text GLabel 2600 3950 2    50   Input ~ 0
BMA_CS
$Comp
L power:GND #PWR0112
U 1 1 61629E59
P 6950 5400
F 0 "#PWR0112" H 6950 5150 50  0001 C CNN
F 1 "GND" V 6955 5272 50  0000 R CNN
F 2 "" H 6950 5400 50  0001 C CNN
F 3 "" H 6950 5400 50  0001 C CNN
	1    6950 5400
	0    1    1    0   
$EndComp
$EndSCHEMATC
