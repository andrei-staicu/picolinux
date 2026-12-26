#pragma once
/* The board: pins, analog inputs, light. Pins 0 to 22 and 26 to 28. */
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define INPUT_PULLDOWN 3
#ifdef __cplusplus
extern "C" {
#endif
void gpio_mode(int pin, int mode), gpio_write(int pin, int value), gpio_toggle(int pin); int gpio_read(int pin);
int adc_read(int channel);	/* 0 to 4095; channels 0 to 2 are pins 26 to 28, 4 is the temperature inside the chip */
void led(int on); unsigned int millis(void), micros(void); int usleep(unsigned int);
int pico(const char *request, char *reply, int room);	/* asks the radio side, for example "led 1" */
#define delay(ms) usleep((ms) * 1000)
#ifdef __cplusplus
}
#endif
