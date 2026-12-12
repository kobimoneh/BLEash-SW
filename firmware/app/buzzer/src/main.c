/*
 * BLEash Buzzer firmware (README section 5.2).
 * All events go through one queue into the alert state machine (lib/alert_sm),
 * and the outputs (LED, buzzer, motor, BLE role) follow the state.
 */
#include <zephyr/kernel.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/settings/settings.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/poweroff.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/logging/log.h>
#include <bleash/alert_sm.h>
#include <bleash/battery.h>
#include <bleash/bleash_uuid.h>
#include <bleash/led.h>
#include "buzzer.h"

LOG_MODULE_REGISTER(app, LOG_LEVEL_INF);

#define TICK_MS          250
#define BATTERY_PERIOD   K_MINUTES(10)
#define BATT_LOW_MV      2400  /* TBD: SW-7 */
#define BATT_CRITICAL_MV 2200

static const struct alert_sm_cfg sm_cfg = {
	.pairing_timeout_ms = BLEASH_PAIRING_WINDOW_MS,
	.search_timeout_ms = 30 * 1000,
	.silence_ms = 5 * 60 * 1000, /* TBD */
	.found_ms = 3 * 1000,
};

/* LED patterns per state */
static const struct led_pattern pat_pairing   = { LED_G, LED_R, 200, 200, 0 };
static const struct led_pattern pat_searching = { LED_G, 0, 100, 900, 0 };
static const struct led_pattern pat_watching  = { LED_G, 0, 30, 4970, 0 };
static const struct led_pattern pat_watch_low = { LED_R, 0, 30, 4970, 0 };
static const struct led_pattern pat_alert     = { LED_R, 0, 100, 100, 0 };
static const struct led_pattern pat_silenced  = { LED_R, 0, 50, 1950, 0 };
static const struct led_pattern pat_found     = { LED_G, 0, 150, 150, 3 };
static const struct led_pattern pat_off       = { LED_R, 0, 500, 0, 1 };

K_MSGQ_DEFINE(evq, sizeof(uint8_t), 16, 1);

static struct alert_sm sm;
static bool battery_low;

void app_post(enum alert_event ev)
{
	uint8_t e = ev;

	if (k_msgq_put(&evq, &e, K_NO_WAIT)) {
		LOG_WRN("event queue full, dropped %s", alert_event_name(ev));
	}
}

static void power_off(void)
{
	LOG_INF("Power off");
	central_stop();
	player_set(PLAY_NONE);
	bleash_led_set(&pat_off);
	k_msleep(600);
	bleash_led_set(NULL);
	bt_disable();
	button_prepare_wakeup();
	sys_poweroff();
}

static void enter_state(enum alert_state s)
{
	LOG_INF("State -> %s", alert_state_name(s));

	switch (s) {
	case AS_OFF:
		power_off();
		break;
	case AS_PAIRING:
		player_set(PLAY_CLICK);
		bleash_led_set(&pat_pairing);
		central_start_pairing();
		break;
	case AS_SEARCHING:
		player_set(PLAY_NONE);
		bleash_led_set(&pat_searching);
		central_start_reconnect();
		break;
	case AS_WATCHING:
		player_set(PLAY_NONE);
		bleash_led_set(battery_low ? &pat_watch_low : &pat_watching);
		break;
	case AS_ALERT:
		player_set(PLAY_ALERT);
		bleash_led_set(&pat_alert);
		break;
	case AS_SILENCED:
		player_set(PLAY_NONE);
		bleash_led_set(&pat_silenced);
		break;
	case AS_FOUND:
		player_set(PLAY_FOUND);
		bleash_led_set(&pat_found);
		break;
	default:
		break;
	}
}

/* ---- battery ---- */
static void battery_fn(struct k_work *w);
static K_WORK_DELAYABLE_DEFINE(battery_work, battery_fn);

static void battery_fn(struct k_work *w)
{
	int mv = bleash_battery_vbat_mv();

	if (mv > 0) {
		LOG_INF("Battery %d mV (%u%%)", mv, bleash_battery_percent(mv));
		battery_low = mv < BATT_LOW_MV;
		if (mv < BATT_CRITICAL_MV) {
			LOG_WRN("Battery critical");
			app_post(AE_BTN_LONG); /* same path as a user power-off */
		}
	}
	k_work_reschedule(&battery_work, BATTERY_PERIOD);
}

/* ---- shell (Programmer UART): factory test and debug ---- */
static int cmd_info(const struct shell *sh, size_t argc, char **argv)
{
	shell_print(sh, "board=buzzer fw=%s state=%s bonded=%d rssi=%d vbat=%d",
		    bleash_fw_version, alert_state_name(sm.state), central_has_bond(),
		    central_rssi(), bleash_battery_vbat_mv());
	return 0;
}

static int cmd_tone(const struct shell *sh, size_t argc, char **argv)
{
	player_tone(true);
	k_msleep(500);
	player_tone(false);
	return 0;
}

static int cmd_motor(const struct shell *sh, size_t argc, char **argv)
{
	player_motor(true);
	k_msleep(500);
	player_motor(false);
	return 0;
}

static int cmd_led(const struct shell *sh, size_t argc, char **argv)
{
	static struct led_pattern p = { 0, 0, 1000, 0, 1 };

	p.on_mask = (argv[1][0] == 'r') ? LED_R : (argv[1][0] == 'g') ? LED_G : 0;
	bleash_led_set(p.on_mask ? &p : NULL);
	return 0;
}

static int cmd_pair(const struct shell *sh, size_t argc, char **argv)
{
	app_post(AE_BTN_VLONG);
	return 0;
}

static int cmd_btn(const struct shell *sh, size_t argc, char **argv)
{
	app_post(AE_BTN_SHORT);
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(bleash_cmds,
	SHELL_CMD(info, NULL, "Board info", cmd_info),
	SHELL_CMD(tone, NULL, "Buzzer on for 0.5 s", cmd_tone),
	SHELL_CMD(motor, NULL, "Motor on for 0.5 s", cmd_motor),
	SHELL_CMD_ARG(led, NULL, "led <r|g|off>: LED for 1 s", cmd_led, 2, 0),
	SHELL_CMD(pair, NULL, "Forget the Tag and pair a new one", cmd_pair),
	SHELL_CMD(press, NULL, "Simulate a short button press", cmd_btn),
	SHELL_SUBCMD_SET_END);
SHELL_CMD_REGISTER(bleash, &bleash_cmds, "BLEash commands", NULL);

int main(void)
{
	int err;

	LOG_INF("BLEash Buzzer %s", bleash_fw_version);

	bleash_led_init();
	bleash_battery_init();
	player_init();
	button_init();
	alert_sm_init(&sm, &sm_cfg);

	err = bt_enable(NULL);
	if (err) {
		LOG_ERR("bt_enable failed (%d)", err);
		return 0;
	}
	settings_load();
	central_init();

	app_post(central_has_bond() ? AE_BOOT_BONDED : AE_BOOT_UNBONDED);
	k_work_reschedule(&battery_work, K_SECONDS(2));

	int64_t last = k_uptime_get();

	for (;;) {
		uint8_t e;
		enum alert_event ev;
		uint32_t arg = 0;

		if (k_msgq_get(&evq, &e, K_MSEC(TICK_MS)) == 0) {
			ev = e;
		} else {
			ev = AE_TICK;
			arg = (uint32_t)k_uptime_delta(&last);
		}
		if (ev != AE_TICK) {
			LOG_DBG("event %s", alert_event_name(ev));
		}
		if (alert_sm_event(&sm, ev, arg)) {
			enter_state(sm.state);
		}
	}
	return 0;
}
