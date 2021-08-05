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
F 2 "halfr_kicad_footprints:Bosch_LGA-8_2x2.5mm_P0.65mm_ClockwisePinNumbering_Large_pads" H 7350 650 50  0001 C CNN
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
F 2 "halfr_kicad_footprints:AYF531035" H 10600 1150 50  0001 C CNN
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
Text GLabel 6750 1450 0    50   Input ~ 0
BMP_CS
Text GLabel 6750 1350 0    50   Input ~ 0
BMP_SDO
Text GLabel 2750 1100 2    50   Input ~ 0
LCD_SCLK
Text GLabel 2750 1950 2    50   Input ~ 0
LCD_SDI
Text GLabel 2750 1000 2    50   Input ~ 0
LCD_CS
Text GLabel 2750 1850 2    50   Input ~ 0
LCD_DISP
Wire Wire Line
	2750 1850 2600 1850
Wire Wire Line
	2600 2050 2750 2050
Wire Wire Line
	2750 1950 2600 1950
Text GLabel 1250 2700 0    50   Input ~ 0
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
L halfr_kicad_symbols:SW_Push_with_contact SW3
U 1 1 60D080BA
P 9350 5900
F 0 "SW3" H 9350 6185 50  0000 C CNN
F 1 "SW_Push" H 9350 6094 50  0000 C CNN
F 2 "halfr_kicad_footprints:MICRO_SWITCH" H 9350 6100 50  0001 C CNN
F 3 "~" H 9350 6100 50  0001 C CNN
	1    9350 5900
	-1   0    0    -1  
$EndComp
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
P 4600 4050
F 0 "D1" H 4593 3795 50  0000 C CNN
F 1 "LED" H 4593 3886 50  0000 C CNN
F 2 "LED_SMD:LED_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 4600 4050 50  0001 C CNN
F 3 "~" H 4600 4050 50  0001 C CNN
	1    4600 4050
	-1   0    0    1   
$EndComp
$Comp
L Connector_Generic:Conn_01x02 J3
U 1 1 60D2E81E
P 1150 5950
F 0 "J3" H 1230 5942 50  0000 L CNN
F 1 "Battery_coin_cell" H 1230 5851 50  0000 L CNN
F 2 "halfr_kicad_footprints:SMD_BATT_CONNS" H 1150 5950 50  0001 C CNN
F 3 "~" H 1150 5950 50  0001 C CNN
	1    1150 5950
	-1   0    0    -1  
$EndComp
$Comp
L power:GND #PWR0112
U 1 1 60D382B2
P 2450 6250
F 0 "#PWR0112" H 2450 6000 50  0001 C CNN
F 1 "GND" V 2455 6122 50  0000 R CNN
F 2 "" H 2450 6250 50  0001 C CNN
F 3 "" H 2450 6250 50  0001 C CNN
	1    2450 6250
	0    -1   1    0   
$EndComp
Wire Wire Line
	1400 3450 1250 3450
Wire Wire Line
	9150 1450 9850 1450
$Comp
L Device:R R2
U 1 1 60D85108
P 4300 4050
F 0 "R2" V 4093 4050 50  0000 C CNN
F 1 "1K" V 4184 4050 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 4230 4050 50  0001 C CNN
F 3 "~" H 4300 4050 50  0001 C CNN
	1    4300 4050
	0    1    1    0   
$EndComp
$Comp
L power:GND #PWR0113
U 1 1 60D85BD7
P 4750 4050
F 0 "#PWR0113" H 4750 3800 50  0001 C CNN
F 1 "GND" V 4755 3922 50  0000 R CNN
F 2 "" H 4750 4050 50  0001 C CNN
F 3 "" H 4750 4050 50  0001 C CNN
	1    4750 4050
	0    -1   -1   0   
$EndComp
Text GLabel 1550 5250 2    50   Input ~ 0
SWDCLK
Text GLabel 1550 5150 2    50   Input ~ 0
SWDIO
Text GLabel 2750 2700 2    50   Input ~ 0
SWDCLK
Text GLabel 2750 2600 2    50   Input ~ 0
SWDIO
Text GLabel 1900 6250 3    50   Input ~ 0
BATT_GND
Wire Wire Line
	1900 6100 1900 6250
Wire Wire Line
	1900 6250 2050 6250
Wire Wire Line
	1900 6000 1900 5850
$Comp
L Device:Q_NMOS_GSD Q1
U 1 1 60D20D91
P 2300 5050
F 0 "Q1" V 2549 5050 50  0000 C CNN
F 1 "Si2302" V 2640 5050 50  0000 C CNN
F 2 "Package_TO_SOT_SMD:SOT-23" H 2500 5150 50  0001 C CNN
F 3 "~" H 2300 5050 50  0001 C CNN
	1    2300 5050
	0    -1   1    0   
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
	2500 5150 2700 5150
$Comp
L power:VCC #PWR0115
U 1 1 60D379B0
P 2700 4800
F 0 "#PWR0115" H 2700 4650 50  0001 C CNN
F 1 "VCC" H 2715 4973 50  0000 C CNN
F 2 "" H 2700 4800 50  0001 C CNN
F 3 "" H 2700 4800 50  0001 C CNN
	1    2700 4800
	-1   0    0    -1  
$EndComp
$Comp
L power:GND #PWR0116
U 1 1 60D380E3
P 2700 5200
F 0 "#PWR0116" H 2700 4950 50  0001 C CNN
F 1 "GND" H 2705 5027 50  0000 C CNN
F 2 "" H 2700 5200 50  0001 C CNN
F 3 "" H 2700 5200 50  0001 C CNN
	1    2700 5200
	-1   0    0    -1  
$EndComp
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
Text GLabel 1250 2800 0    50   Input ~ 0
SENSOR_SCL
Text GLabel 2750 2250 2    50   Input ~ 0
BMA_CS
Text GLabel 4150 4050 0    50   Input ~ 0
LED
Wire Wire Line
	8000 900  8000 1000
Wire Wire Line
	7450 900  7700 900 
Text GLabel 7900 5250 0    50   Input ~ 0
SW1
Text GLabel 7900 5900 0    50   Input ~ 0
SW2
Text GLabel 9150 5900 0    50   Input ~ 0
SW3
$Comp
L power:GND #PWR0119
U 1 1 60DE228E
P 8300 5250
F 0 "#PWR0119" H 8300 5000 50  0001 C CNN
F 1 "GND" V 8305 5122 50  0000 R CNN
F 2 "" H 8300 5250 50  0001 C CNN
F 3 "" H 8300 5250 50  0001 C CNN
	1    8300 5250
	0    -1   -1   0   
$EndComp
$Comp
L power:GND #PWR0120
U 1 1 60DE28B8
P 8300 5900
F 0 "#PWR0120" H 8300 5650 50  0001 C CNN
F 1 "GND" V 8305 5772 50  0000 R CNN
F 2 "" H 8300 5900 50  0001 C CNN
F 3 "" H 8300 5900 50  0001 C CNN
	1    8300 5900
	0    -1   -1   0   
$EndComp
$Comp
L power:GND #PWR0121
U 1 1 60DE2CA2
P 9550 5900
F 0 "#PWR0121" H 9550 5650 50  0001 C CNN
F 1 "GND" V 9555 5772 50  0000 R CNN
F 2 "" H 9550 5900 50  0001 C CNN
F 3 "" H 9550 5900 50  0001 C CNN
	1    9550 5900
	0    -1   -1   0   
$EndComp
Text GLabel 2750 2350 2    50   Input ~ 0
SW1
Text GLabel 2750 1650 2    50   Input ~ 0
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
Text GLabel 2750 3450 2    50   Input ~ 0
BUZZER_PIN
Text Notes 5600 2750 0    50   ~ 0
Inductor is tall so needs a through hole mount style
Wire Wire Line
	9850 1550 9850 1450
Connection ~ 9850 1450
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
NoConn ~ 2600 3650
NoConn ~ 2600 3850
NoConn ~ 2600 3950
NoConn ~ 1400 1850
NoConn ~ 1400 1950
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
Wire Notes Line
	11100 6550 9900 6550
Wire Notes Line
	5350 2450 8250 2450
Wire Notes Line
	8250 2450 8250 4350
Wire Notes Line
	8250 4350 5350 4350
Wire Notes Line
	5350 4350 5350 2450
Wire Notes Line
	3900 3650 5200 3650
Wire Notes Line
	5200 3650 5200 4300
Wire Notes Line
	5200 4300 3900 4300
Wire Notes Line
	3900 4300 3900 3650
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
Wire Wire Line
	9900 3750 10350 3750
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
Connection ~ 9300 3650
NoConn ~ 1400 1300
Wire Wire Line
	2750 3750 2600 3750
Text GLabel 2750 2500 2    50   Input ~ 0
LED
Wire Wire Line
	2750 2900 2600 2900
Wire Wire Line
	1250 2050 1400 2050
Wire Wire Line
	1250 1200 1400 1200
$Comp
L Device:R R4
U 1 1 60D51E6A
P 3400 5850
F 0 "R4" V 3500 5850 50  0000 C CNN
F 1 "R" V 3400 5800 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 3330 5850 50  0001 C CNN
F 3 "~" H 3400 5850 50  0001 C CNN
	1    3400 5850
	0    1    -1   0   
$EndComp
$Comp
L Device:R R5
U 1 1 60D52238
P 2900 5850
F 0 "R5" V 3000 5850 50  0000 C CNN
F 1 "R" V 2900 5800 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 2830 5850 50  0001 C CNN
F 3 "~" H 2900 5850 50  0001 C CNN
	1    2900 5850
	0    1    -1   0   
$EndComp
$Comp
L power:GND #PWR0128
U 1 1 60D5CF46
P 3650 5950
F 0 "#PWR0128" H 3650 5700 50  0001 C CNN
F 1 "GND" V 3655 5822 50  0000 R CNN
F 2 "" H 3650 5950 50  0001 C CNN
F 3 "" H 3650 5950 50  0001 C CNN
	1    3650 5950
	-1   0    0    -1  
$EndComp
Text GLabel 3150 5900 3    50   Input ~ 0
BATT_LEVEL
Wire Wire Line
	3250 5850 3150 5850
Wire Wire Line
	3150 5900 3150 5850
Connection ~ 3150 5850
Wire Wire Line
	3150 5850 3050 5850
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
Text Notes -1050 1800 0    50   ~ 0
Check lcd orientation
$Comp
L Connector_Generic:Conn_01x02 J2
U 1 1 610869F2
P 1350 4850
F 0 "J2" H 1430 4842 50  0000 L CNN
F 1 "DEBUG_POWER" H 1430 4751 50  0000 L CNN
F 2 "halfr_kicad_footprints:PIN_HEADER_SMD_1x02_P2.54mm_Horizontal" H 1350 4850 50  0001 C CNN
F 3 "~" H 1350 4850 50  0001 C CNN
	1    1350 4850
	-1   0    0    -1  
$EndComp
$Comp
L Connector_Generic:Conn_01x02 J4
U 1 1 61087071
P 1350 5150
F 0 "J4" H 1430 5142 50  0000 L CNN
F 1 "DEBUG_DATA" H 1430 5051 50  0000 L CNN
F 2 "halfr_kicad_footprints:PIN_HEADER_SMD_1x02_P2.54mm_Horizontal" H 1350 5150 50  0001 C CNN
F 3 "~" H 1350 5150 50  0001 C CNN
	1    1350 5150
	-1   0    0    -1  
$EndComp
Wire Wire Line
	2700 4800 2700 4850
Wire Wire Line
	2700 5200 2700 5150
Wire Wire Line
	1550 4950 2050 4950
$Comp
L Connector_Generic:Conn_01x01 J1
U 1 1 6110A58D
P 7300 3100
F 0 "J1" H 7380 3142 50  0000 L CNN
F 1 "BACKPLATE" H 7380 3051 50  0000 L CNN
F 2 "halfr_kicad_footprints:SPRING_FOOTPRINT" H 7300 3100 50  0001 C CNN
F 3 "~" H 7300 3100 50  0001 C CNN
	1    7300 3100
	1    0    0    -1  
$EndComp
$Comp
L Connector_Generic:Conn_01x01 J5
U 1 1 6110AF79
P 7300 3500
F 0 "J5" H 7380 3542 50  0000 L CNN
F 1 "BUZZER" H 7380 3451 50  0000 L CNN
F 2 "halfr_kicad_footprints:SPRING_FOOTPRINT" H 7300 3500 50  0001 C CNN
F 3 "~" H 7300 3500 50  0001 C CNN
	1    7300 3500
	1    0    0    -1  
$EndComp
Wire Wire Line
	6850 3500 7100 3500
$Comp
L halfr_kicad_symbols:SW_Push_with_contact SW2
U 1 1 60D07C25
P 8100 5900
F 0 "SW2" H 8100 6185 50  0000 C CNN
F 1 "SW_Push" H 8100 6094 50  0000 C CNN
F 2 "halfr_kicad_footprints:MICRO_SWITCH" H 8100 6100 50  0001 C CNN
F 3 "~" H 8100 6100 50  0001 C CNN
	1    8100 5900
	-1   0    0    -1  
$EndComp
$Comp
L power:GND #PWR0110
U 1 1 6114CB75
P 9000 6000
F 0 "#PWR0110" H 9000 5750 50  0001 C CNN
F 1 "GND" V 9005 5872 50  0000 R CNN
F 2 "" H 9000 6000 50  0001 C CNN
F 3 "" H 9000 6000 50  0001 C CNN
	1    9000 6000
	0    1    1    0   
$EndComp
Wire Wire Line
	1400 1750 1250 1750
$Comp
L Device:R R9
U 1 1 61171A8C
P 9150 6000
F 0 "R9" V 9050 6000 50  0000 C CNN
F 1 "100K" V 9150 6000 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 9080 6000 50  0001 C CNN
F 3 "~" H 9150 6000 50  0001 C CNN
	1    9150 6000
	0    -1   -1   0   
$EndComp
Text Notes -1050 1950 0    50   ~ 0
Add labels for everything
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
P 4550 950
F 0 "Y1" H 4550 1218 50  0000 C CNN
F 1 "32.768kHz" H 4550 1127 50  0000 C CNN
F 2 "Crystal:Crystal_SMD_2012-2Pin_2.0x1.2mm_HandSoldering" H 4550 950 50  0001 C CNN
F 3 "~" H 4550 950 50  0001 C CNN
	1    4550 950 
	1    0    0    -1  
$EndComp
Text GLabel 4200 850  0    50   Input ~ 0
XL1
Text GLabel 4900 850  2    50   Input ~ 0
XL2
$Comp
L Device:C C9
U 1 1 61207ED6
P 4850 1200
F 0 "C9" H 4965 1246 50  0000 L CNN
F 1 "12pF" H 4965 1155 50  0000 L CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 4888 1050 50  0001 C CNN
F 3 "~" H 4850 1200 50  0001 C CNN
	1    4850 1200
	1    0    0    -1  
$EndComp
$Comp
L Device:C C8
U 1 1 612082E7
P 4250 1200
F 0 "C8" H 4365 1246 50  0000 L CNN
F 1 "12pF" H 4365 1155 50  0000 L CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 4288 1050 50  0001 C CNN
F 3 "~" H 4250 1200 50  0001 C CNN
	1    4250 1200
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR0129
U 1 1 61208992
P 4250 1350
F 0 "#PWR0129" H 4250 1100 50  0001 C CNN
F 1 "GND" H 4255 1177 50  0000 C CNN
F 2 "" H 4250 1350 50  0001 C CNN
F 3 "" H 4250 1350 50  0001 C CNN
	1    4250 1350
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR0130
U 1 1 6120925B
P 4850 1350
F 0 "#PWR0130" H 4850 1100 50  0001 C CNN
F 1 "GND" H 4855 1177 50  0000 C CNN
F 2 "" H 4850 1350 50  0001 C CNN
F 3 "" H 4850 1350 50  0001 C CNN
	1    4850 1350
	1    0    0    -1  
$EndComp
Wire Wire Line
	4850 850  4850 950 
Wire Wire Line
	4700 950  4850 950 
Connection ~ 4850 950 
Wire Wire Line
	4850 950  4850 1050
Wire Wire Line
	4250 850  4250 950 
Wire Wire Line
	4250 950  4400 950 
Connection ~ 4250 950 
Wire Wire Line
	4250 950  4250 1050
Wire Wire Line
	4900 850  4850 850 
Wire Wire Line
	4250 850  4200 850 
Text GLabel 7750 6000 0    50   Input ~ 0
VBUS
Text GLabel 1900 5800 0    50   Input ~ 0
VBATT
Text Notes 1850 4700 2    50   ~ 0
Debug power in/detect
Text GLabel 4400 6600 0    50   Input ~ 0
VBUS
$Comp
L Device:Q_PMOS_GSD Q4
U 1 1 61076F28
P 5200 6600
F 0 "Q4" H 5405 6646 50  0000 L CNN
F 1 "Q_PMOS_GSD" H 5405 6555 50  0000 L CNN
F 2 "Package_TO_SOT_SMD:SOT-23" H 5400 6700 50  0001 C CNN
F 3 "~" H 5200 6600 50  0001 C CNN
	1    5200 6600
	1    0    0    -1  
$EndComp
Text GLabel 5300 6400 1    50   Input ~ 0
VBATT
$Comp
L Device:D_Schottky D2
U 1 1 61077B7D
P 4850 6850
F 0 "D2" V 4896 6770 50  0000 R CNN
F 1 "1N5819" V 4805 6770 50  0000 R CNN
F 2 "Diode_SMD:D_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 4850 6850 50  0001 C CNN
F 3 "~" H 4850 6850 50  0001 C CNN
	1    4850 6850
	0    -1   -1   0   
$EndComp
$Comp
L Device:R R1
U 1 1 61079966
P 4550 6850
F 0 "R1" H 4620 6896 50  0000 L CNN
F 1 "R" H 4620 6805 50  0000 L CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 4480 6850 50  0001 C CNN
F 3 "~" H 4550 6850 50  0001 C CNN
	1    4550 6850
	1    0    0    -1  
$EndComp
$Comp
L Device:C C10
U 1 1 6107A60A
P 5600 7200
F 0 "C10" H 5715 7246 50  0000 L CNN
F 1 "C" H 5715 7155 50  0000 L CNN
F 2 "Capacitor_SMD:C_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 5638 7050 50  0001 C CNN
F 3 "~" H 5600 7200 50  0001 C CNN
	1    5600 7200
	1    0    0    -1  
$EndComp
Wire Wire Line
	4400 6600 4550 6600
Wire Wire Line
	4850 6700 4850 6600
Connection ~ 4850 6600
Wire Wire Line
	4850 6600 5000 6600
Wire Wire Line
	4550 6700 4550 6600
Connection ~ 4550 6600
Wire Wire Line
	4550 6600 4850 6600
Wire Wire Line
	5300 6800 5300 7050
Wire Wire Line
	5300 7050 5600 7050
Wire Wire Line
	5300 7050 4850 7050
Wire Wire Line
	4850 7050 4850 7000
Connection ~ 5300 7050
$Comp
L power:GND #PWR0131
U 1 1 610A8F45
P 4550 7000
F 0 "#PWR0131" H 4550 6750 50  0001 C CNN
F 1 "GND" H 4555 6827 50  0000 C CNN
F 2 "" H 4550 7000 50  0001 C CNN
F 3 "" H 4550 7000 50  0001 C CNN
	1    4550 7000
	1    0    0    -1  
$EndComp
$Comp
L power:GND #PWR0132
U 1 1 610A96B3
P 5600 7350
F 0 "#PWR0132" H 5600 7100 50  0001 C CNN
F 1 "GND" H 5605 7177 50  0000 C CNN
F 2 "" H 5600 7350 50  0001 C CNN
F 3 "" H 5600 7350 50  0001 C CNN
	1    5600 7350
	1    0    0    -1  
$EndComp
Wire Wire Line
	5600 7050 6100 7050
Connection ~ 5600 7050
Text GLabel 6100 7050 2    50   Input ~ 0
VBUS_OR_VBATT
Text GLabel 1250 3450 0    50   Input ~ 0
VBUS_OR_VBATT
Text GLabel 1250 1750 0    50   Input ~ 0
VBUS
Wire Wire Line
	2300 4850 2700 4850
Wire Wire Line
	2300 4850 1550 4850
Connection ~ 2300 4850
Wire Wire Line
	2050 4950 2050 5150
Wire Wire Line
	2050 5150 2100 5150
$Comp
L Device:Q_NMOS_GSD Q2
U 1 1 60D04484
P 2250 6150
F 0 "Q2" V 2499 6150 50  0000 C CNN
F 1 "Si2302" V 2590 6150 50  0000 C CNN
F 2 "Package_TO_SOT_SMD:SOT-23" H 2450 6250 50  0001 C CNN
F 3 "~" H 2250 6150 50  0001 C CNN
	1    2250 6150
	0    -1   1    0   
$EndComp
Wire Wire Line
	1900 5850 2250 5850
$Comp
L Battery_Management:MCP73831-2-OT U5
U 1 1 6115740D
P 5250 5000
F 0 "U5" H 5300 5450 50  0000 C CNN
F 1 "MCP73831-2-OT" H 5800 5350 50  0000 C CNN
F 2 "Package_TO_SOT_SMD:SOT-23-5" H 5300 4750 50  0001 L CIN
F 3 "http://ww1.microchip.com/downloads/en/DeviceDoc/20001984g.pdf" H 5100 4950 50  0001 C CNN
	1    5250 5000
	-1   0    0    -1  
$EndComp
Text GLabel 4850 4900 0    50   Input ~ 0
VBATT
$Comp
L power:GND #PWR0133
U 1 1 6115836F
P 5250 5300
F 0 "#PWR0133" H 5250 5050 50  0001 C CNN
F 1 "GND" H 5255 5127 50  0000 C CNN
F 2 "" H 5250 5300 50  0001 C CNN
F 3 "" H 5250 5300 50  0001 C CNN
	1    5250 5300
	-1   0    0    -1  
$EndComp
Text GLabel 5250 4700 2    50   Input ~ 0
VBUS
$Comp
L Device:R R8
U 1 1 61160319
P 5800 5100
F 0 "R8" V 5593 5100 50  0000 C CNN
F 1 "R" V 5684 5100 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 5730 5100 50  0001 C CNN
F 3 "~" H 5800 5100 50  0001 C CNN
	1    5800 5100
	0    1    1    0   
$EndComp
$Comp
L power:GND #PWR0134
U 1 1 61160ADE
P 6000 5300
F 0 "#PWR0134" H 6000 5050 50  0001 C CNN
F 1 "GND" H 6005 5127 50  0000 C CNN
F 2 "" H 6000 5300 50  0001 C CNN
F 3 "" H 6000 5300 50  0001 C CNN
	1    6000 5300
	-1   0    0    -1  
$EndComp
Wire Wire Line
	5950 5100 6000 5100
Wire Wire Line
	6000 5100 6000 5300
Text GLabel 4600 5450 0    50   Input ~ 0
CHARGING_STAT
Wire Wire Line
	2250 5950 2250 5850
Connection ~ 2250 5850
Wire Wire Line
	2250 5850 2750 5850
Wire Wire Line
	3550 5850 3650 5850
Wire Wire Line
	3650 5850 3650 5950
Text GLabel 1250 3200 0    50   Input ~ 0
SW4
Text GLabel 1250 1650 0    50   Input ~ 0
USB_D+
Text GLabel 1250 2500 0    50   Input ~ 0
USB_D-
Text GLabel 9750 3200 0    50   Input ~ 0
SENSOR_SDA
Text GLabel 9750 3300 0    50   Input ~ 0
SENSOR_SCL
Text GLabel 6750 1250 0    50   Input ~ 0
SENSOR_SDA
Text GLabel 6750 1150 0    50   Input ~ 0
SENSOR_SCL
Wire Wire Line
	6950 1150 6750 1150
Wire Wire Line
	6750 1250 6950 1250
Wire Wire Line
	6950 1350 6750 1350
Wire Wire Line
	6750 1450 6950 1450
$Comp
L Device:D_Schottky D3
U 1 1 611886B5
P 7900 6000
F 0 "D3" H 7950 5900 50  0000 R CNN
F 1 "1N5819" H 8050 5800 50  0000 R CNN
F 2 "Diode_SMD:D_0603_1608Metric_Pad1.05x0.95mm_HandSolder" H 7900 6000 50  0001 C CNN
F 3 "~" H 7900 6000 50  0001 C CNN
	1    7900 6000
	1    0    0    -1  
$EndComp
Wire Wire Line
	2600 3550 2750 3550
$Comp
L Device:R R6
U 1 1 611B4A7C
P 4650 5250
F 0 "R6" V 4443 5250 50  0000 C CNN
F 1 "R" V 4534 5250 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 4580 5250 50  0001 C CNN
F 3 "~" H 4650 5250 50  0001 C CNN
	1    4650 5250
	-1   0    0    1   
$EndComp
$Comp
L Device:R R7
U 1 1 611B54C2
P 4650 5650
F 0 "R7" V 4443 5650 50  0000 C CNN
F 1 "R" V 4534 5650 50  0000 C CNN
F 2 "Resistor_SMD:R_0603_1608Metric_Pad1.05x0.95mm_HandSolder" V 4580 5650 50  0001 C CNN
F 3 "~" H 4650 5650 50  0001 C CNN
	1    4650 5650
	-1   0    0    1   
$EndComp
$Comp
L power:GND #PWR0136
U 1 1 611B594E
P 4650 5800
F 0 "#PWR0136" H 4650 5550 50  0001 C CNN
F 1 "GND" H 4655 5627 50  0000 C CNN
F 2 "" H 4650 5800 50  0001 C CNN
F 3 "" H 4650 5800 50  0001 C CNN
	1    4650 5800
	-1   0    0    -1  
$EndComp
Wire Wire Line
	4850 5100 4650 5100
Wire Wire Line
	4600 5450 4650 5450
Wire Wire Line
	4650 5450 4650 5500
Wire Wire Line
	4650 5450 4650 5400
Connection ~ 4650 5450
Text GLabel 1250 2250 0    50   Input ~ 0
CHARGING_STAT
Wire Wire Line
	1400 2250 1250 2250
Text GLabel 2750 2150 2    50   Input ~ 0
BMA_INT1
Text GLabel 2750 1300 2    50   Input ~ 0
BMA_INT2
Text GLabel 1250 2900 0    50   Input ~ 0
BMP_CS
Text GLabel 1250 3750 0    50   Input ~ 0
SENSOR_SDA
$Comp
L Connector_Generic:Conn_01x02 J11
U 1 1 61190631
P 1150 6200
F 0 "J11" H 1230 6192 50  0000 L CNN
F 1 "Battery_lipo" H 1230 6101 50  0000 L CNN
F 2 "Connector_JST:JST_EH_B2B-EH-A_1x02_P2.50mm_Vertical" H 1150 6200 50  0001 C CNN
F 3 "~" H 1150 6200 50  0001 C CNN
	1    1150 6200
	-1   0    0    -1  
$EndComp
Wire Wire Line
	1900 5800 1900 5850
Connection ~ 1900 5850
Wire Wire Line
	1350 6200 1550 6200
Wire Wire Line
	1550 6200 1550 6000
Wire Wire Line
	1550 6000 1900 6000
Wire Wire Line
	1550 5950 1550 6000
Connection ~ 1550 6000
Wire Wire Line
	1350 5950 1550 5950
Wire Wire Line
	1350 6050 1650 6050
Wire Wire Line
	1650 6050 1650 6100
Wire Wire Line
	1650 6100 1900 6100
Wire Wire Line
	1350 6300 1650 6300
Wire Wire Line
	1650 6300 1650 6100
Connection ~ 1650 6100
Wire Wire Line
	6750 3100 6900 3100
Connection ~ 6900 3100
Wire Wire Line
	6900 3100 7100 3100
Wire Wire Line
	2750 2250 2600 2250
$Comp
L power:GND #PWR0137
U 1 1 6124AAB8
P 9750 3400
F 0 "#PWR0137" H 9750 3150 50  0001 C CNN
F 1 "GND" V 9755 3272 50  0000 R CNN
F 2 "" H 9750 3400 50  0001 C CNN
F 3 "" H 9750 3400 50  0001 C CNN
	1    9750 3400
	0    1    1    0   
$EndComp
Wire Notes Line
	550  4500 3550 4500
Wire Notes Line
	3550 4500 3550 5500
Wire Notes Line
	3550 5500 550  5500
Wire Notes Line
	550  5500 550  4500
Wire Notes Line
	350  5650 3800 5650
Wire Notes Line
	3800 5650 3800 6750
Wire Notes Line
	3800 6750 350  6750
Wire Notes Line
	350  6750 350  5650
Wire Notes Line
	7300 4800 7300 6350
Wire Notes Line
	7300 6350 10200 6350
Wire Notes Line
	10200 6350 10200 4800
Wire Notes Line
	10200 4800 7300 4800
Wire Notes Line
	4050 6050 6800 6050
Wire Notes Line
	6800 6050 6800 7600
Wire Notes Line
	6800 7600 4050 7600
Wire Notes Line
	4050 7600 4050 6050
Wire Notes Line
	3900 6000 6550 6000
Wire Notes Line
	6550 6000 6550 4500
Wire Notes Line
	6550 4500 3900 4500
Wire Notes Line
	3900 4500 3900 6000
$Comp
L halfr_kicad_symbols:SW_Push_with_contact SW4
U 1 1 6108A579
P 9350 5250
F 0 "SW4" H 9350 5535 50  0000 C CNN
F 1 "SW_Push" H 9350 5444 50  0000 C CNN
F 2 "halfr_kicad_footprints:MICRO_SWITCH" H 9350 5450 50  0001 C CNN
F 3 "~" H 9350 5450 50  0001 C CNN
	1    9350 5250
	-1   0    0    -1  
$EndComp
$Comp
L halfr_kicad_symbols:SW_Push_with_contact SW1
U 1 1 60D07785
P 8100 5250
F 0 "SW1" H 8100 5535 50  0000 C CNN
F 1 "SW_Push" H 8100 5444 50  0000 C CNN
F 2 "halfr_kicad_footprints:MICRO_SWITCH" H 8100 5450 50  0001 C CNN
F 3 "~" H 8100 5450 50  0001 C CNN
	1    8100 5250
	-1   0    0    -1  
$EndComp
$Comp
L Jumper:SolderJumper_3_Bridged12 JP1
U 1 1 6108DA1C
P 7900 5500
F 0 "JP1" H 7900 5613 50  0000 C CNN
F 1 "USB_SWD" H 8300 5600 50  0000 C CNN
F 2 "Jumper:SolderJumper-3_P1.3mm_Bridged2Bar12_RoundedPad1.0x1.5mm" H 7900 5500 50  0001 C CNN
F 3 "~" H 7900 5500 50  0001 C CNN
	1    7900 5500
	-1   0    0    1   
$EndComp
Wire Wire Line
	8050 5350 7900 5350
Text GLabel 8950 5500 0    50   Input ~ 0
USB_D-
Text GLabel 8100 5500 2    50   Input ~ 0
SWDIO
$Comp
L Jumper:SolderJumper_3_Bridged12 JP2
U 1 1 61099173
P 9150 5500
F 0 "JP2" H 9150 5613 50  0000 C CNN
F 1 "USB_SWD_2" H 9450 5600 50  0000 C CNN
F 2 "Jumper:SolderJumper-3_P1.3mm_Bridged2Bar12_RoundedPad1.0x1.5mm" H 9150 5500 50  0001 C CNN
F 3 "~" H 9150 5500 50  0001 C CNN
	1    9150 5500
	-1   0    0    1   
$EndComp
Text GLabel 9350 5500 2    50   Input ~ 0
SWDCLK
Text GLabel 7700 5500 0    50   Input ~ 0
USB_D+
Text GLabel 9150 5250 0    50   Input ~ 0
SW4
$Comp
L power:GND #PWR0135
U 1 1 6109A2EB
P 9550 5250
F 0 "#PWR0135" H 9550 5000 50  0001 C CNN
F 1 "GND" V 9555 5122 50  0000 R CNN
F 2 "" H 9550 5250 50  0001 C CNN
F 3 "" H 9550 5250 50  0001 C CNN
	1    9550 5250
	0    -1   -1   0   
$EndComp
Wire Wire Line
	9300 5350 9150 5350
Text GLabel 1250 1400 0    50   Input ~ 0
CHARGING_STAT
Wire Wire Line
	1250 1400 1400 1400
$EndSCHEMATC
