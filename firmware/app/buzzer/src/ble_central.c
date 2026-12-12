/*
 * BLEash Buzzer: BLE central.
 *
 * Pairing: scan for a Tag that advertises the BLEash service, accept only a
 * close one (RSSI > PAIR_MIN_RSSI, so you pair the Tag in your hand), connect,
 * pair (LE Secure Connections, Just Works) and bond.
 * Normal:  auto-connect to the bonded Tag through the filter accept list,
 * encrypt, then read RSSI once per second and run it through the filter.
 */
#include <zephyr/kernel.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/bluetooth/gap.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/logging/log.h>
#include <bleash/bleash_uuid.h>
#include <bleash/rssi_filter.h>
#include <string.h>
#include "buzzer.h"

LOG_MODULE_REGISTER(central, LOG_LEVEL_INF);

#define PAIR_MIN_RSSI     (-65)
/* RSSI thresholds (SW-5). TODO: calibrate with a range test. */
#define RSSI_ALERT_DBM    (-85)
#define RSSI_CLEAR_DBM    (-78)
#define RSSI_EMA_SHIFT    3     /* ~8 s time constant at 1 Hz */
#define RSSI_PERIOD       K_SECONDS(1)

/* Reconnect scan: 100 ms window every 1 s (10% duty), see README 5.1. */
#define RECONNECT_INTERVAL BT_GAP_MS_TO_SCAN_INTERVAL(1000)
#define RECONNECT_WINDOW   BT_GAP_MS_TO_SCAN_WINDOW(100)

static const struct bt_le_conn_param *conn_param =
	BT_LE_CONN_PARAM(BLEASH_CONN_INTERVAL, BLEASH_CONN_INTERVAL,
			 BLEASH_CONN_LATENCY, BLEASH_CONN_TIMEOUT);

static struct bt_conn *conn;
static bool pairing;
static bool linked;   /* encrypted link to the bonded Tag, reported to the SM */
static bool active;   /* false after central_stop() */
static struct rssi_filter rf;

/* Dedicated queue: HCI sync commands must not run on the system work queue. */
K_THREAD_STACK_DEFINE(rssi_stack, 1024);
static struct k_work_q rssi_q;

/* ---------------- helpers ---------------- */

static void bond_cb(const struct bt_bond_info *info, void *user_data)
{
	int *n = user_data;

	bt_le_filter_accept_list_add(&info->addr);
	(*n)++;
}

static int load_bonds(void)
{
	int n = 0;

	bt_le_filter_accept_list_clear();
	bt_foreach_bond(BT_ID_DEFAULT, bond_cb, &n);
	return n;
}

bool central_has_bond(void)
{
	int n = 0;

	bt_foreach_bond(BT_ID_DEFAULT, bond_cb, &n);
	return n > 0;
}

int8_t central_rssi(void)
{
	return rssi_filter_value(&rf);
}

static int read_rssi(struct bt_conn *c, int8_t *rssi)
{
	struct bt_hci_cp_read_rssi *cp;
	struct bt_hci_rp_read_rssi *rp;
	struct net_buf *buf, *rsp = NULL;
	uint16_t handle;
	int err;

	err = bt_hci_get_conn_handle(c, &handle);
	if (err) {
		return err;
	}
	buf = bt_hci_cmd_alloc(K_MSEC(100));
	if (!buf) {
		return -ENOBUFS;
	}
	cp = net_buf_add(buf, sizeof(*cp));
	cp->handle = sys_cpu_to_le16(handle);

	err = bt_hci_cmd_send_sync(BT_HCI_OP_READ_RSSI, buf, &rsp);
	if (err) {
		return err;
	}
	rp = (void *)rsp->data;
	*rssi = rp->rssi;
	net_buf_unref(rsp);
	return 0;
}

/* ---------------- RSSI polling ---------------- */

static void rssi_fn(struct k_work *w);
static K_WORK_DELAYABLE_DEFINE(rssi_work, rssi_fn);

static void rssi_fn(struct k_work *w)
{
	int8_t rssi;
	struct bt_conn *c = conn;

	if (!c || !linked) {
		return;
	}
	if (read_rssi(c, &rssi) == 0) {
		bool was_far = rf.far;
		bool far = rssi_filter_add(&rf, rssi);

		LOG_DBG("rssi %d filt %d", rssi, rssi_filter_value(&rf));
		if (far != was_far) {
			LOG_INF("Tag %s (filtered %d dBm)", far ? "FAR" : "NEAR",
				rssi_filter_value(&rf));
			app_post(far ? AE_FAR : AE_NEAR);
		}
	}
	k_work_reschedule_for_queue(&rssi_q, &rssi_work, RSSI_PERIOD);
}

/* ---------------- scanning / connecting ---------------- */

static bool ad_has_bleash_uuid(struct bt_data *data, void *user_data)
{
	bool *found = user_data;
	static const uint8_t uuid[] = { BLEASH_UUID_SVC_VAL };

	if (data->type == BT_DATA_UUID128_ALL || data->type == BT_DATA_UUID128_SOME) {
		for (int i = 0; i + 16 <= data->data_len; i += 16) {
			if (memcmp(&data->data[i], uuid, 16) == 0) {
				*found = true;
				return false;
			}
		}
	}
	return true;
}

static void device_found(const bt_addr_le_t *addr, int8_t rssi, uint8_t type,
			 struct net_buf_simple *ad)
{
	bool found = false;
	char str[BT_ADDR_LE_STR_LEN];

	if (!pairing || conn ||
	    (type != BT_GAP_ADV_TYPE_ADV_IND && type != BT_GAP_ADV_TYPE_EXT_ADV)) {
		return;
	}
	bt_data_parse(ad, ad_has_bleash_uuid, &found);
	if (!found || rssi < PAIR_MIN_RSSI) {
		return;
	}

	bt_addr_le_to_str(addr, str, sizeof(str));
	LOG_INF("Pairing with Tag %s (RSSI %d)", str, rssi);

	bt_le_scan_stop();
	if (bt_conn_le_create(addr, BT_CONN_LE_CREATE_CONN, conn_param, &conn)) {
		LOG_ERR("create conn failed");
		conn = NULL;
		central_start_pairing();
	}
}

static void start_pair_scan(void)
{
	struct bt_le_scan_param p = BT_LE_SCAN_PARAM_INIT(BT_LE_SCAN_TYPE_PASSIVE,
		BT_LE_SCAN_OPT_NONE, BT_GAP_SCAN_FAST_INTERVAL, BT_GAP_SCAN_FAST_WINDOW);
	int err = bt_le_scan_start(&p, device_found);

	if (err && err != -EALREADY) {
		LOG_ERR("scan start failed (%d)", err);
	}
}

static void start_auto_connect(void)
{
	struct bt_conn_le_create_param p = BT_CONN_LE_CREATE_PARAM_INIT(
		BT_CONN_LE_OPT_NONE, RECONNECT_INTERVAL, RECONNECT_WINDOW);
	int err = bt_conn_le_create_auto(&p, conn_param);

	if (err && err != -EALREADY) {
		LOG_ERR("auto connect failed (%d)", err);
	} else {
		LOG_INF("Waiting for bonded Tag");
	}
}

void central_start_pairing(void)
{
	active = true;
	pairing = true;
	bt_conn_create_auto_stop();
	if (conn) {
		bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
		return; /* recycled() restarts the scan */
	}
	bt_unpair(BT_ID_DEFAULT, BT_ADDR_LE_ANY);
	load_bonds();
	LOG_INF("Pairing: hold the Tag close to the Buzzer");
	start_pair_scan();
}

void central_start_reconnect(void)
{
	active = true;
	pairing = false;
	bt_le_scan_stop();
	if (load_bonds() > 0 && !conn) {
		start_auto_connect();
	}
}

void central_stop(void)
{
	active = false;
	bt_le_scan_stop();
	bt_conn_create_auto_stop();
	if (conn) {
		bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
	}
}

/* ---------------- connection callbacks ---------------- */

static void connected(struct bt_conn *c, uint8_t err)
{
	if (err) {
		LOG_WRN("Connection failed (0x%02x)", err);
		if (conn) {
			bt_conn_unref(conn);
			conn = NULL;
		}
		if (active) {
			pairing ? start_pair_scan() : start_auto_connect();
		}
		return;
	}
	if (!conn) {
		conn = bt_conn_ref(c); /* from create_auto */
	}
	LOG_INF("Connected, starting encryption");
	if (bt_conn_set_security(c, BT_SECURITY_L2)) {
		bt_conn_disconnect(c, BT_HCI_ERR_AUTH_FAIL);
	}
}

static void disconnected(struct bt_conn *c, uint8_t reason)
{
	LOG_INF("Disconnected (0x%02x)", reason);
	k_work_cancel_delayable(&rssi_work);
	if (conn) {
		bt_conn_unref(conn);
		conn = NULL;
	}
	if (linked) {
		linked = false;
		app_post(AE_DISCONNECTED);
	}
}

static void recycled(void)
{
	if (!active) {
		return;
	}
	if (pairing) {
		central_start_pairing();
	} else {
		start_auto_connect();
	}
}

static void security_changed(struct bt_conn *c, bt_security_t level, enum bt_security_err err)
{
	if (err || level < BT_SECURITY_L2) {
		LOG_WRN("Security failed (%d)", err);
		bt_conn_disconnect(c, BT_HCI_ERR_AUTH_FAIL);
		return;
	}
	if (pairing) {
		return; /* wait for pairing_complete */
	}
	LOG_INF("Link to Tag encrypted");
	linked = true;
	rssi_filter_reset(&rf);
	app_post(AE_CONNECTED);
	k_work_reschedule_for_queue(&rssi_q, &rssi_work, RSSI_PERIOD);
}

BT_CONN_CB_DEFINE(conn_cbs) = {
	.connected = connected,
	.disconnected = disconnected,
	.recycled = recycled,
	.security_changed = security_changed,
};

static void pairing_complete(struct bt_conn *c, bool bonded)
{
	LOG_INF("Pairing complete, bonded=%d", bonded);
	if (!bonded) {
		bt_conn_disconnect(c, BT_HCI_ERR_AUTH_FAIL);
		return;
	}
	pairing = false;
	load_bonds();
	linked = true;
	rssi_filter_reset(&rf);
	app_post(AE_CONNECTED);
	app_post(AE_BONDED);
	k_work_reschedule_for_queue(&rssi_q, &rssi_work, RSSI_PERIOD);
}

static void pairing_failed(struct bt_conn *c, enum bt_security_err reason)
{
	LOG_WRN("Pairing failed (%d)", reason);
}

static struct bt_conn_auth_info_cb auth_info_cb = {
	.pairing_complete = pairing_complete,
	.pairing_failed = pairing_failed,
};

int central_init(void)
{
	rssi_filter_init(&rf, RSSI_ALERT_DBM, RSSI_CLEAR_DBM, RSSI_EMA_SHIFT);
	k_work_queue_start(&rssi_q, rssi_stack, K_THREAD_STACK_SIZEOF(rssi_stack),
			   K_PRIO_PREEMPT(8), NULL);
	return bt_conn_auth_info_cb_register(&auth_info_cb);
}
