/* BLEash LED blink pattern engine (led0 = green, led1 = red). */
#ifndef BLEASH_LED_H_
#define BLEASH_LED_H_

#include <stdbool.h>
#include <stdint.h>

#define LED_G  0x01
#define LED_R  0x02
#define LED_RG (LED_G | LED_R)

struct led_pattern {
	uint8_t on_mask;   /* LEDs lit during the on phase */
	uint8_t alt_mask;  /* LEDs lit during the off phase (0 = dark) */
	uint16_t on_ms;
	uint16_t off_ms;
	uint8_t repeat;    /* 0 = repeat forever */
};

int bleash_led_init(void);
/* Start a pattern. NULL turns the LEDs off. */
void bleash_led_set(const struct led_pattern *p);
/* Globally enable/disable the LEDs (e.g. Tag "stay dark" setting). */
void bleash_led_enable(bool enable);

#endif
