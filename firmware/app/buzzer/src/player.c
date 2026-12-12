/*
 * BLEash Buzzer: sound and vibration sequences.
 *
 * BZ1 is driven in antiphase (BUZZ_A normal, BUZZ_B inverted) at 4 kHz.
 * The motor starts with a soft-start ramp to limit the CR2450 inrush (HW item 2),
 * and the motor and buzzer are never on at the same time (SW-8).
 */
#include <zephyr/kernel.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/logging/log.h>
#include "buzzer.h"

LOG_MODULE_REGISTER(player, LOG_LEVEL_INF);

#define USER DT_PATH(zephyr_user)

static const struct pwm_dt_spec buzz_a = PWM_DT_SPEC_GET_BY_NAME(USER, buzz_a);
static const struct pwm_dt_spec buzz_b = PWM_DT_SPEC_GET_BY_NAME(USER, buzz_b);
static const struct pwm_dt_spec motor = PWM_DT_SPEC_GET_BY_NAME(USER, motor);

#define RAMP_STEPS   8
#define RAMP_STEP_MS 5  /* 40 ms soft start */

static atomic_t mode;
static K_SEM_DEFINE(change, 0, 1);

void player_tone(bool on)
{
	if (on) {
		pwm_set_pulse_dt(&buzz_a, buzz_a.period / 2);
		pwm_set_pulse_dt(&buzz_b, buzz_b.period / 2);
	} else {
		/* Both sides low: no DC through the transducer. BUZZ_B is inverted,
		 * so "low" is a full-period pulse.
		 */
		pwm_set_pulse_dt(&buzz_a, 0);
		pwm_set_pulse_dt(&buzz_b, buzz_b.period);
	}
}

void player_motor(bool on)
{
	if (!on) {
		pwm_set_pulse_dt(&motor, 0);
		return;
	}
	player_tone(false);
	for (int i = 1; i <= RAMP_STEPS; i++) {
		pwm_set_pulse_dt(&motor, motor.period * i / RAMP_STEPS);
		k_msleep(RAMP_STEP_MS);
	}
}

static void all_off(void)
{
	player_tone(false);
	player_motor(false);
}

/* Sleep, but return true early if the mode changed. */
static bool wait(int ms)
{
	return k_sem_take(&change, K_MSEC(ms)) == 0;
}

static bool beep(int on_ms, int off_ms)
{
	player_tone(true);
	bool changed = wait(on_ms);

	player_tone(false);
	return changed || wait(off_ms);
}

static bool buzz(int on_ms, int off_ms)
{
	player_motor(true);
	bool changed = wait(on_ms);

	player_motor(false);
	return changed || wait(off_ms);
}

static void player_thread(void *a, void *b, void *c)
{
	for (;;) {
		enum player_mode m = atomic_get(&mode);

		switch (m) {
		case PLAY_ALERT:
			if (beep(200, 100) || beep(200, 100) || beep(200, 300) ||
			    buzz(500, 1000)) {
				break;
			}
			continue; /* repeat */
		case PLAY_FOUND:
			buzz(100, 100);
			buzz(100, 0);
			break;
		case PLAY_BONDED:
			beep(80, 60);
			beep(80, 60);
			beep(200, 0);
			break;
		case PLAY_CLICK:
			beep(15, 0);
			break;
		default:
			break;
		}

		all_off();
		/* One-shot sequences fall back to NONE unless a new mode was set. */
		atomic_cas(&mode, m, PLAY_NONE);
		if (atomic_get(&mode) == PLAY_NONE) {
			k_sem_take(&change, K_FOREVER);
		}
	}
}

K_THREAD_DEFINE(player_tid, 1024, player_thread, NULL, NULL, NULL, 5, 0, 0);

int player_init(void)
{
	if (!pwm_is_ready_dt(&buzz_a) || !pwm_is_ready_dt(&motor)) {
		return -ENODEV;
	}
	all_off();
	return 0;
}

void player_set(enum player_mode m)
{
	atomic_set(&mode, m);
	k_sem_give(&change);
}
