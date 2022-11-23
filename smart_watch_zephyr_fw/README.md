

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