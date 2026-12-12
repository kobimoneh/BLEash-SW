/* BLEash battery measurement (CR2450 through D1). */
#ifndef BLEASH_BATTERY_H_
#define BLEASH_BATTERY_H_

#include <stdint.h>

int bleash_battery_init(void);
/* Measured VDD in mV, or negative errno. */
int bleash_battery_vdd_mv(void);
/* Estimated battery voltage (VDD + diode drop) in mV, or negative errno. */
int bleash_battery_vbat_mv(void);
/* State of charge 0..100 from a CR2450 discharge curve. */
uint8_t bleash_battery_percent(int vbat_mv);

#endif
