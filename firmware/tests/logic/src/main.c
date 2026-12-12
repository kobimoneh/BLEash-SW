/* Unit tests for the Buzzer alert state machine and RSSI filter. */
#include <zephyr/ztest.h>
#include <bleash/alert_sm.h>
#include <bleash/rssi_filter.h>

static const struct alert_sm_cfg cfg = {
	.pairing_timeout_ms = 60000,
	.search_timeout_ms = 30000,
	.silence_ms = 300000,
	.found_ms = 3000,
};

static struct alert_sm sm;

static void tick(uint32_t ms)
{
	for (uint32_t t = 0; t < ms; t += 250) {
		alert_sm_event(&sm, AE_TICK, 250);
	}
}

static void *setup(void)
{
	return NULL;
}

static void before(void *f)
{
	alert_sm_init(&sm, &cfg);
}

ZTEST_SUITE(alert_sm, NULL, setup, before, NULL, NULL);

ZTEST(alert_sm, test_boot_unbonded_pairs)
{
	alert_sm_event(&sm, AE_BOOT_UNBONDED, 0);
	zassert_equal(sm.state, AS_PAIRING);
	alert_sm_event(&sm, AE_CONNECTED, 0);
	zassert_equal(sm.state, AS_PAIRING, "connect alone must not leave pairing");
	alert_sm_event(&sm, AE_BONDED, 0);
	zassert_equal(sm.state, AS_WATCHING);
}

ZTEST(alert_sm, test_pairing_timeout_powers_off)
{
	alert_sm_event(&sm, AE_BOOT_UNBONDED, 0);
	tick(59000);
	zassert_equal(sm.state, AS_PAIRING);
	tick(1000);
	zassert_equal(sm.state, AS_OFF);
}

ZTEST(alert_sm, test_search_then_watch)
{
	alert_sm_event(&sm, AE_BOOT_BONDED, 0);
	zassert_equal(sm.state, AS_SEARCHING);
	alert_sm_event(&sm, AE_CONNECTED, 0);
	zassert_equal(sm.state, AS_WATCHING);
}

ZTEST(alert_sm, test_search_timeout_alerts)
{
	alert_sm_event(&sm, AE_BOOT_BONDED, 0);
	tick(30000);
	zassert_equal(sm.state, AS_ALERT);
}

ZTEST(alert_sm, test_link_loss_alert_and_found)
{
	alert_sm_event(&sm, AE_BOOT_BONDED, 0);
	alert_sm_event(&sm, AE_CONNECTED, 0);
	alert_sm_event(&sm, AE_DISCONNECTED, 0);
	zassert_equal(sm.state, AS_ALERT);
	alert_sm_event(&sm, AE_CONNECTED, 0);
	zassert_equal(sm.state, AS_FOUND);
	tick(3000);
	zassert_equal(sm.state, AS_WATCHING);
}

ZTEST(alert_sm, test_far_alert_and_near)
{
	alert_sm_event(&sm, AE_BOOT_BONDED, 0);
	alert_sm_event(&sm, AE_CONNECTED, 0);
	alert_sm_event(&sm, AE_FAR, 0);
	zassert_equal(sm.state, AS_ALERT);
	alert_sm_event(&sm, AE_NEAR, 0);
	zassert_equal(sm.state, AS_FOUND);
}

ZTEST(alert_sm, test_silence_and_realert)
{
	alert_sm_event(&sm, AE_BOOT_BONDED, 0);
	alert_sm_event(&sm, AE_CONNECTED, 0);
	alert_sm_event(&sm, AE_DISCONNECTED, 0);
	alert_sm_event(&sm, AE_BTN_SHORT, 0);
	zassert_equal(sm.state, AS_SILENCED);
	tick(300000);
	zassert_equal(sm.state, AS_ALERT);
}

ZTEST(alert_sm, test_found_drops_again)
{
	alert_sm_event(&sm, AE_BOOT_BONDED, 0);
	alert_sm_event(&sm, AE_CONNECTED, 0);
	alert_sm_event(&sm, AE_DISCONNECTED, 0);
	alert_sm_event(&sm, AE_CONNECTED, 0);
	zassert_equal(sm.state, AS_FOUND);
	alert_sm_event(&sm, AE_DISCONNECTED, 0);
	zassert_equal(sm.state, AS_ALERT);
}

ZTEST(alert_sm, test_buttons_global)
{
	alert_sm_event(&sm, AE_BOOT_BONDED, 0);
	alert_sm_event(&sm, AE_CONNECTED, 0);
	alert_sm_event(&sm, AE_BTN_VLONG, 0);
	zassert_equal(sm.state, AS_PAIRING);
	alert_sm_event(&sm, AE_BTN_LONG, 0);
	zassert_equal(sm.state, AS_OFF);
	alert_sm_event(&sm, AE_BOOT_BONDED, 0);
	alert_sm_event(&sm, AE_BTN_LONG, 0);
	zassert_equal(sm.state, AS_OFF);
}

ZTEST(alert_sm, test_short_press_in_watching_ignored)
{
	alert_sm_event(&sm, AE_BOOT_BONDED, 0);
	alert_sm_event(&sm, AE_CONNECTED, 0);
	alert_sm_event(&sm, AE_BTN_SHORT, 0);
	zassert_equal(sm.state, AS_WATCHING);
}

ZTEST_SUITE(rssi_filter, NULL, NULL, NULL, NULL, NULL);

ZTEST(rssi_filter, test_hysteresis)
{
	struct rssi_filter f;

	rssi_filter_init(&f, -85, -78, 3);
	zassert_false(rssi_filter_add(&f, -60));
	zassert_equal(rssi_filter_value(&f), -60);

	/* a single bad sample must not trigger */
	zassert_false(rssi_filter_add(&f, -100));

	/* sustained weak signal triggers */
	bool far = false;

	for (int i = 0; i < 40 && !far; i++) {
		far = rssi_filter_add(&f, -95);
	}
	zassert_true(far);

	/* between thresholds: stays far */
	for (int i = 0; i < 60; i++) {
		rssi_filter_add(&f, -80);
	}
	zassert_true(f.far);

	/* above clear threshold: near again */
	for (int i = 0; i < 60; i++) {
		rssi_filter_add(&f, -70);
	}
	zassert_false(f.far);
}

ZTEST(rssi_filter, test_ignores_unavailable)
{
	struct rssi_filter f;

	rssi_filter_init(&f, -85, -78, 3);
	rssi_filter_add(&f, -60);
	rssi_filter_add(&f, 127);
	zassert_equal(rssi_filter_value(&f), -60);
}
