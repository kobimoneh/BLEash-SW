#ifndef BUZZER_APP_H_
#define BUZZER_APP_H_

#include <stdbool.h>
#include <stdint.h>
#include <zephyr/bluetooth/conn.h>
#include <bleash/alert_sm.h>

/* main.c: post an event to the state machine (any context) */
void app_post(enum alert_event ev);

/* ble_central.c */
int central_init(void);
void central_start_pairing(void);  /* forget bond, scan for a new Tag */
void central_start_reconnect(void);/* connect to the bonded Tag */
void central_stop(void);
bool central_has_bond(void);
int8_t central_rssi(void);         /* last filtered RSSI */

/* button.c */
int button_init(void);
int button_prepare_wakeup(void);

/* player.c: buzzer + motor sequences (never both at once) */
enum player_mode {
	PLAY_NONE,
	PLAY_ALERT,   /* repeating: 3 beeps, then vibration */
	PLAY_FOUND,   /* once: 2 short vibrations */
	PLAY_BONDED,  /* once: rising beeps */
	PLAY_CLICK,   /* once: short tick (button feedback) */
};
int player_init(void);
void player_set(enum player_mode m);
/* test helpers for the shell */
void player_tone(bool on);
void player_motor(bool on);

#endif
