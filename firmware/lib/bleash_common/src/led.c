#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
#include <bleash/led.h>

LOG_MODULE_REGISTER(bleash_led, CONFIG_BLEASH_LOG_LEVEL);

static const struct gpio_dt_spec led_g = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);
static const struct gpio_dt_spec led_r = GPIO_DT_SPEC_GET(DT_ALIAS(led1), gpios);

static const struct led_pattern *cur;
static bool phase_on;
static uint8_t count;
static bool enabled = true;

static void apply(uint8_t mask)
{
	if (!enabled) {
		mask = 0;
	}
	gpio_pin_set_dt(&led_g, (mask & LED_G) ? 1 : 0);
	gpio_pin_set_dt(&led_r, (mask & LED_R) ? 1 : 0);
}

static void step(struct k_work *w);
static K_WORK_DELAYABLE_DEFINE(led_work, step);

static void step(struct k_work *w)
{
	const struct led_pattern *p = cur;

	if (p == NULL) {
		apply(0);
		return;
	}

	phase_on = !phase_on;
	if (phase_on) {
		if (p->repeat && count >= p->repeat) {
			cur = NULL;
			apply(0);
			return;
		}
		count++;
		apply(p->on_mask);
		k_work_reschedule(&led_work, K_MSEC(p->on_ms));
	} else {
		apply(p->alt_mask);
		k_work_reschedule(&led_work, K_MSEC(p->off_ms));
	}
}

int bleash_led_init(void)
{
	if (!gpio_is_ready_dt(&led_g) || !gpio_is_ready_dt(&led_r)) {
		return -ENODEV;
	}
	gpio_pin_configure_dt(&led_g, GPIO_OUTPUT_INACTIVE);
	gpio_pin_configure_dt(&led_r, GPIO_OUTPUT_INACTIVE);
	return 0;
}

void bleash_led_set(const struct led_pattern *p)
{
	cur = p;
	phase_on = false;
	count = 0;
	k_work_reschedule(&led_work, K_NO_WAIT);
}

void bleash_led_enable(bool enable)
{
	enabled = enable;
	if (!enable) {
		apply(0);
	}
}
