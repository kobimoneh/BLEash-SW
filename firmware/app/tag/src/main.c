/*
 * BLEash Tag firmware (README section 5.3).
 *
 * - No bond: connectable advertising for 60 s (pairing window), then System OFF.
 *   Re-insert the battery to try again.
 * - Bonded: advertise only to the bonded Buzzer (filter accept list).
 *   Fast advertising for 30 s after a link loss, then slow.
 * - Immediate Alert from the Buzzer makes the LED blink ("find my Tag").
 */
#include <zephyr/kernel.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gap.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/settings/settings.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/poweroff.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/logging/log.h>
#include <bleash/bleash_uuid.h>
#include <bleash/battery.h>
#include <bleash/led.h>
#include "tag.h"

LOG_MODULE_REGISTER(tag, LOG_LEVEL_INF);

#define FAST_ADV_MS     (30 * 1000)
#define BATTERY_PERIOD  K_MINUTES(10)

/* LED patterns */
static const struct led_pattern pat_pairing   = { LED_G, 0, 100, 400, 0 };
static const struct led_pattern pat_connected = { LED_G, 0, 20, 9980, 0 };
static const struct led_pattern pat_lost      = { LED_R, 0, 20, 4980, 0 };
static const struct led_pattern pat_find      = { LED_R, LED_G, 150, 150, 40 };
static const struct led_pattern pat_bonded    = { LED_G, 0, 500, 200, 2 };

static struct bt_conn *cur_conn;
static bool bonded;
static bool pairing_window;
static bool fast_adv;

static const struct bt_data ad[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA_BYTES(BT_DATA_UUID128_ALL, BLEASH_UUID_SVC_VAL),
	BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME, sizeof(CONFIG_BT_DEVICE_NAME) - 1),
};

static void bond_cb(const struct bt_bond_info *info, void *user_data)
{
	int *n = user_data;

	bt_le_filter_accept_list_add(&info->addr);
	(*n)++;
}

/* Rebuild the accept list from stored bonds. Returns the number of bonds. */
static int load_bonds(void)
{
	int n = 0;

	bt_le_filter_accept_list_clear();
	bt_foreach_bond(BT_ID_DEFAULT, bond_cb, &n);
	return n;
}

static void adv_start(void);
static void adv_slow_fn(struct k_work *w)
{
	fast_adv = false;
	if (!cur_conn) {
		bt_le_adv_stop();
		adv_start();
	}
}
static K_WORK_DELAYABLE_DEFINE(adv_slow_work, adv_slow_fn);

static void pairing_end_fn(struct k_work *w)
{
	pairing_window = false;
	if (!bonded && !cur_conn) {
		LOG_WRN("Pairing window over without a bond: System OFF");
		bt_le_adv_stop();
		bleash_led_set(NULL);
		k_sleep(K_MSEC(10));
		sys_poweroff();
	}
}
static K_WORK_DELAYABLE_DEFINE(pairing_end_work, pairing_end_fn);

static void adv_start(void)
{
	uint32_t opt = BT_LE_ADV_OPT_CONN;
	uint32_t imin = fast_adv ? BT_GAP_ADV_FAST_INT_MIN_1 : BT_GAP_MS_TO_ADV_INTERVAL(1000);
	uint32_t imax = fast_adv ? BT_GAP_ADV_FAST_INT_MAX_1 : BT_GAP_MS_TO_ADV_INTERVAL(1022);

	if (bonded) {
		opt |= BT_LE_ADV_OPT_FILTER_CONN;
	}

	struct bt_le_adv_param param = BT_LE_ADV_PARAM_INIT(opt, imin, imax, NULL);
	int err = bt_le_adv_start(&param, ad, ARRAY_SIZE(ad), NULL, 0);

	if (err && err != -EALREADY) {
		LOG_ERR("adv start failed (%d)", err);
	} else {
		LOG_INF("Advertising (%s%s)", fast_adv ? "fast" : "slow",
			bonded ? ", bonded only" : "");
	}
}

static void connected(struct bt_conn *conn, uint8_t err)
{
	if (err) {
		LOG_WRN("Connect failed (0x%02x)", err);
		return;
	}
	cur_conn = bt_conn_ref(conn);
	k_work_cancel_delayable(&adv_slow_work);
	LOG_INF("Connected");
	bleash_led_set(bonded ? &pat_connected : &pat_pairing);
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	LOG_INF("Disconnected (0x%02x)", reason);
	if (cur_conn) {
		bt_conn_unref(cur_conn);
		cur_conn = NULL;
	}
	if (bonded) {
		/* Link loss: show it if the Buzzer asked for an alert level > 0 */
		bleash_led_set(tag_gatt_link_loss_level() ? &pat_lost : NULL);
	} else {
		bleash_led_set(pairing_window ? &pat_pairing : NULL);
	}
}

static void recycled(void)
{
	fast_adv = true;
	k_work_reschedule(&adv_slow_work, K_MSEC(FAST_ADV_MS));
	adv_start();
}

static void security_changed(struct bt_conn *conn, bt_security_t level, enum bt_security_err err)
{
	LOG_INF("Security level %d (err %d)", level, err);
}

BT_CONN_CB_DEFINE(conn_cbs) = {
	.connected = connected,
	.disconnected = disconnected,
	.recycled = recycled,
	.security_changed = security_changed,
};

static enum bt_security_err pairing_accept(struct bt_conn *conn,
					   const struct bt_conn_pairing_feat *const feat)
{
	if (bonded || !pairing_window) {
		LOG_WRN("Pairing rejected (already bonded or window closed)");
		return BT_SECURITY_ERR_PAIR_NOT_ALLOWED;
	}
	return BT_SECURITY_ERR_SUCCESS;
}

static const struct bt_conn_auth_cb auth_cb = {
	.pairing_accept = pairing_accept,
};

static void pairing_complete(struct bt_conn *conn, bool bond)
{
	LOG_INF("Pairing complete, bonded=%d", bond);
	if (bond) {
		bonded = load_bonds() > 0;
		pairing_window = false;
		k_work_cancel_delayable(&pairing_end_work);
		bleash_led_set(&pat_bonded);
	}
}

static void pairing_failed(struct bt_conn *conn, enum bt_security_err reason)
{
	LOG_WRN("Pairing failed (%d)", reason);
}

static struct bt_conn_auth_info_cb auth_info_cb = {
	.pairing_complete = pairing_complete,
	.pairing_failed = pairing_failed,
};

/* ---- called from gatt.c ---- */
void tag_find_me(uint8_t level)
{
	LOG_INF("Find me, level %u", level);
	bleash_led_set(level ? &pat_find : &pat_connected);
}

void tag_set_led_enabled(bool en)
{
	bleash_led_enable(en);
}

/* ---- battery ---- */
static void battery_fn(struct k_work *w);
static K_WORK_DELAYABLE_DEFINE(battery_work, battery_fn);

static void battery_fn(struct k_work *w)
{
	int mv = bleash_battery_vbat_mv();

	if (mv > 0) {
		uint8_t pct = bleash_battery_percent(mv);

		LOG_INF("Battery %d mV (%u%%)", mv, pct);
		tag_gatt_set_battery(pct);
	}
	k_work_reschedule(&battery_work, BATTERY_PERIOD);
}

/* ---- shell: commands used by the Programmer / factory test ---- */
static int cmd_unpair(const struct shell *sh, size_t argc, char **argv)
{
	bt_unpair(BT_ID_DEFAULT, BT_ADDR_LE_ANY);
	shell_print(sh, "Bonds cleared, rebooting into pairing");
	k_sleep(K_MSEC(100));
	sys_reboot(SYS_REBOOT_COLD);
	return 0;
}

static int cmd_info(const struct shell *sh, size_t argc, char **argv)
{
	shell_print(sh, "board=tag fw=%s bonded=%d connected=%d vbat=%d",
		    bleash_fw_version, bonded, cur_conn != NULL, bleash_battery_vbat_mv());
	return 0;
}

static int cmd_led(const struct shell *sh, size_t argc, char **argv)
{
	static struct led_pattern p = { 0, 0, 1000, 0, 1 };

	p.on_mask = (argv[1][0] == 'r') ? LED_R : (argv[1][0] == 'g') ? LED_G : 0;
	bleash_led_set(p.on_mask ? &p : NULL);
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(bleash_cmds,
	SHELL_CMD(info, NULL, "Board info", cmd_info),
	SHELL_CMD(unpair, NULL, "Forget the bonded Buzzer", cmd_unpair),
	SHELL_CMD_ARG(led, NULL, "led <r|g|off>: test LED for 1 s", cmd_led, 2, 0),
	SHELL_SUBCMD_SET_END);
SHELL_CMD_REGISTER(bleash, &bleash_cmds, "BLEash commands", NULL);

int main(void)
{
	int err;

	LOG_INF("BLEash Tag %s", bleash_fw_version);

	bleash_led_init();
	bleash_battery_init();

	err = bt_enable(NULL);
	if (err) {
		LOG_ERR("bt_enable failed (%d)", err);
		return 0;
	}
	settings_load();

	bt_conn_auth_cb_register(&auth_cb);
	bt_conn_auth_info_cb_register(&auth_info_cb);

	bonded = load_bonds() > 0;
	if (!bonded) {
		pairing_window = true;
		bleash_led_set(&pat_pairing);
		k_work_reschedule(&pairing_end_work, K_MSEC(BLEASH_PAIRING_WINDOW_MS));
	}

	fast_adv = true;
	k_work_reschedule(&adv_slow_work, K_MSEC(FAST_ADV_MS));
	adv_start();

	k_work_reschedule(&battery_work, K_SECONDS(2));
	return 0;
}
