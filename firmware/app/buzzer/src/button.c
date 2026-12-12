/*
 * BLEash Buzzer button (SW1, P1.08, active low).
 * Press length is decided on release:
 *   < 1 s  -> AE_BTN_SHORT
 *   3-8 s  -> AE_BTN_LONG   (power off)
 *   >= 8 s -> AE_BTN_VLONG  (pair a new Tag)
 * 1-3 s is ignored, so a press held by accident does nothing.
 */
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
#include <bleash/led.h>
#include "buzzer.h"

LOG_MODULE_REGISTER(button, LOG_LEVEL_INF);

#define DEBOUNCE_MS 30
#define SHORT_MAX_MS 1000
#define LONG_MIN_MS 3000
#define VLONG_MIN_MS 8000

static const struct gpio_dt_spec btn = GPIO_DT_SPEC_GET(DT_ALIAS(sw0), gpios);
static struct gpio_callback btn_cb;
static int64_t pressed_at;
static bool is_pressed;

/* LED feedback while held, so the user knows when to let go. */
static const struct led_pattern pat_hold_long = { LED_R, 0, 1000, 0, 1 };
static const struct led_pattern pat_hold_vlong = { LED_RG, 0, 1000, 0, 1 };

static void hold_fn(struct k_work *w);
static K_WORK_DELAYABLE_DEFINE(hold_work, hold_fn);

static void hold_fn(struct k_work *w)
{
	if (!is_pressed) {
		return;
	}
	int64_t held = k_uptime_get() - pressed_at;

	if (held >= VLONG_MIN_MS) {
		bleash_led_set(&pat_hold_vlong);
	} else {
		bleash_led_set(&pat_hold_long);
		k_work_reschedule(&hold_work, K_MSEC(VLONG_MIN_MS - held));
	}
}

static void debounce_fn(struct k_work *w)
{
	bool now = gpio_pin_get_dt(&btn) > 0;

	if (now == is_pressed) {
		return;
	}
	is_pressed = now;

	if (now) {
		pressed_at = k_uptime_get();
		k_work_reschedule(&hold_work, K_MSEC(LONG_MIN_MS));
		return;
	}

	k_work_cancel_delayable(&hold_work);
	int64_t held = k_uptime_get() - pressed_at;

	LOG_DBG("released after %lld ms", held);
	if (held < SHORT_MAX_MS) {
		app_post(AE_BTN_SHORT);
	} else if (held >= VLONG_MIN_MS) {
		app_post(AE_BTN_VLONG);
	} else if (held >= LONG_MIN_MS) {
		app_post(AE_BTN_LONG);
	}
}
static K_WORK_DELAYABLE_DEFINE(debounce_work, debounce_fn);

static void isr(const struct device *dev, struct gpio_callback *cb, uint32_t pins)
{
	k_work_reschedule(&debounce_work, K_MSEC(DEBOUNCE_MS));
}

int button_init(void)
{
	if (!gpio_is_ready_dt(&btn)) {
		return -ENODEV;
	}
	gpio_pin_configure_dt(&btn, GPIO_INPUT);
	gpio_init_callback(&btn_cb, isr, BIT(btn.pin));
	gpio_add_callback(btn.port, &btn_cb);

	/* If the button woke us from System OFF it may still be held. */
	is_pressed = gpio_pin_get_dt(&btn) > 0;
	pressed_at = k_uptime_get();
	return gpio_pin_interrupt_configure_dt(&btn, GPIO_INT_EDGE_BOTH);
}

int button_prepare_wakeup(void)
{
	/* Level interrupt sets the pin SENSE, which wakes the chip from System OFF. */
	return gpio_pin_interrupt_configure_dt(&btn, GPIO_INT_LEVEL_ACTIVE);
}
