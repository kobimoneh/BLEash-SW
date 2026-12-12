/*
 * BLEash - Buzzer alert state machine (README section 5.2).
 * Pure C, no Zephyr dependency, so it can be unit tested on the host.
 * The application feeds events in and acts on state changes.
 */
#ifndef BLEASH_ALERT_SM_H_
#define BLEASH_ALERT_SM_H_

#include <stdbool.h>
#include <stdint.h>

enum alert_state {
	AS_OFF,        /* System OFF requested */
	AS_PAIRING,    /* looking for a new Tag to bond */
	AS_SEARCHING,  /* bonded, waiting for the first connection after boot */
	AS_WATCHING,   /* connected, Tag in range */
	AS_ALERT,      /* Tag lost or too far: sound + vibration */
	AS_SILENCED,   /* user silenced the alert, still looking */
	AS_FOUND,      /* Tag came back: short signal, then WATCHING */
	AS_COUNT
};

enum alert_event {
	AE_BOOT_BONDED,   /* boot with a stored bond */
	AE_BOOT_UNBONDED, /* boot without a bond */
	AE_BONDED,        /* pairing finished */
	AE_CONNECTED,     /* link to the bonded Tag is up */
	AE_DISCONNECTED,  /* link lost */
	AE_FAR,           /* filtered RSSI says too far */
	AE_NEAR,          /* filtered RSSI says in range again */
	AE_BTN_SHORT,     /* short press */
	AE_BTN_LONG,      /* hold 3 s: power off */
	AE_BTN_VLONG,     /* hold 8 s: start pairing (forget old Tag) */
	AE_TICK,          /* time passed, arg = elapsed ms */
	AE_COUNT
};

struct alert_sm_cfg {
	uint32_t pairing_timeout_ms;   /* PAIRING -> OFF */
	uint32_t search_timeout_ms;    /* SEARCHING -> ALERT */
	uint32_t silence_ms;           /* SILENCED -> ALERT again (0 = never) */
	uint32_t found_ms;             /* FOUND -> WATCHING */
};

struct alert_sm {
	enum alert_state state;
	struct alert_sm_cfg cfg;
	uint32_t in_state_ms;  /* time spent in the current state */
	bool connected;
	bool far;
};

void alert_sm_init(struct alert_sm *sm, const struct alert_sm_cfg *cfg);

/* Feed one event. Returns true when the state changed. */
bool alert_sm_event(struct alert_sm *sm, enum alert_event ev, uint32_t arg);

const char *alert_state_name(enum alert_state s);
const char *alert_event_name(enum alert_event e);

#endif
