/* What each pin of the Pico 2 can do (RP2350 datasheet, function select). Used by pinout.c and by the Pins window of the desktop. */
static const signed char header[40] = { 0, 1, -1, 2, 3, 4, 5, -1, 6, 7, 8, 9, -1, 10, 11, 12, 13, -1, 14, 15, 16, 17, -1, 18, 19, 20, 21, -1, 22, -2, 26, 27, -3, 28, -4, -5, -6, -1, -7, -8 };	/* by the numbers printed on the board, 1 to 40 */
static const char power[] = "GND\0    RUN\0    AGND\0   ADC_VREF3V3\0    3V3_EN\0 VSYS\0   VBUS";
static void func(char *b, int p, int f)	/* the name of function f (1 SPI, 2 UART, 3 I2C, 4 PWM, 5 the program, 6.. PIO) of pin p; empty when it has none */
{
	static const char s[] = "RX\0 CSn\0SCK\0TX", u[] = "TX\0 RX\0 CTS\0RTS"; int k = p & 3; char *q = b; const char *e; *q = 0;
	#define SAY(x) for (e = x; *e; ) *q++ = *e++
	if (f == 1) { SAY("SPI"); *q++ = '0' + (p >> 3 & 1); *q++ = ' '; SAY(s + 4 * k); } else if (f == 2 || f == 11) { if (f == 11 && k < 2) return; SAY("UART"); *q++ = '0' + ((p + 4) >> 3 & 1); *q++ = ' '; SAY(u + 4 * (f == 11 ? k - 2 : k)); }
	else if (f == 3) { SAY("I2C"); *q++ = '0' + (k >> 1); *q++ = ' '; SAY(k & 1 ? "SCL" : "SDA"); } else if (f == 4) { SAY("PWM"); *q++ = '0' + (p >> 1 & 7); *q++ = ' '; *q++ = 'A' + (p & 1); }
	else if (f == 5) { SAY("GPIO"); } else if (f >= 6 && f <= 8) { SAY("PIO"); *q++ = '0' + f - 6; } else if (f == 0) { SAY("HSTX"); } else if (f == 9) { SAY("clock"); } else if (f == 10) { SAY("USB"); } else if (f == 12) { if (p < 26) return; SAY("ADC"); *q++ = '0' + p - 26; }
	*q = 0;
	#undef SAY
}
