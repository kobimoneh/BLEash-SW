/*
 * BLEash - RSSI filter with hysteresis.
 * Pure C, no Zephyr dependency, so it can be unit tested on the host.
 */
#ifndef BLEASH_RSSI_FILTER_H_
#define BLEASH_RSSI_FILTER_H_

#include <stdbool.h>
#include <stdint.h>

struct rssi_filter {
	int32_t acc;          /* filtered value in 1/16 dBm */
	bool primed;          /* false until the first sample */
	int8_t alert_dbm;     /* go "far" when filtered RSSI < alert_dbm */
	int8_t clear_dbm;     /* go "near" when filtered RSSI > clear_dbm */
	uint8_t shift;        /* EMA weight = 1 / 2^shift */
	bool far;             /* current decision */
};

void rssi_filter_init(struct rssi_filter *f, int8_t alert_dbm, int8_t clear_dbm, uint8_t shift);
void rssi_filter_reset(struct rssi_filter *f);

/* Add one sample. Returns the current decision: true = Tag is too far. */
bool rssi_filter_add(struct rssi_filter *f, int8_t rssi_dbm);

/* Filtered RSSI in dBm (rounded). */
int8_t rssi_filter_value(const struct rssi_filter *f);

#endif
