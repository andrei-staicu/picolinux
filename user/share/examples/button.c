/* cc button.c -o button && ./button      A light on pin 15 follows a button between pin 14 and GND. */
#include <pico.h>
int main(void) { gpio_mode(14, INPUT_PULLUP); gpio_mode(15, OUTPUT); for (;;) { gpio_write(15, !gpio_read(14)); delay(10); } }
