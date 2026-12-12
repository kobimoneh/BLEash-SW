#ifndef TAG_H_
#define TAG_H_

#include <stdbool.h>
#include <stdint.h>

/* gatt.c */
void tag_gatt_set_battery(uint8_t percent);
uint8_t tag_gatt_link_loss_level(void);

/* main.c: called from GATT (Immediate Alert, LED setting) */
void tag_find_me(uint8_t level);
void tag_set_led_enabled(bool en);

#endif
