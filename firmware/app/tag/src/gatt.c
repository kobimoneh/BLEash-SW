/*
 * BLEash Tag GATT services (Proximity profile + BLEash custom service).
 * Immediate Alert and Battery come from Zephyr (CONFIG_BT_IAS, CONFIG_BT_BAS).
 */
#include <zephyr/kernel.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/bluetooth/services/bas.h>
#include <zephyr/bluetooth/services/ias.h>
#include <bleash/bleash_uuid.h>
#include <string.h>
#include "tag.h"

/* ---- Link Loss Service (0x1803): alert level the Tag uses when the link drops ---- */
static uint8_t lls_level = 1; /* mild */

static ssize_t lls_read(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
			uint16_t len, uint16_t offset)
{
	return bt_gatt_attr_read(conn, attr, buf, len, offset, &lls_level, sizeof(lls_level));
}

static ssize_t lls_write(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			 const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	uint8_t v;

	if (offset != 0 || len != 1) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}
	v = *(const uint8_t *)buf;
	if (v > 2) {
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}
	lls_level = v;
	return len;
}

uint8_t tag_gatt_link_loss_level(void)
{
	return lls_level;
}

BT_GATT_SERVICE_DEFINE(lls_svc,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_LLS),
	BT_GATT_CHARACTERISTIC(BT_UUID_ALERT_LEVEL,
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
			       BT_GATT_PERM_READ_ENCRYPT | BT_GATT_PERM_WRITE_ENCRYPT,
			       lls_read, lls_write, NULL),
);

/* ---- Tx Power Service (0x1804) ---- */
static int8_t tx_power_dbm; /* controller default, 0 dBm */

static ssize_t tps_read(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
			uint16_t len, uint16_t offset)
{
	return bt_gatt_attr_read(conn, attr, buf, len, offset, &tx_power_dbm,
				 sizeof(tx_power_dbm));
}

BT_GATT_SERVICE_DEFINE(tps_svc,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_TPS),
	BT_GATT_CHARACTERISTIC(BT_UUID_TPS_TX_POWER_LEVEL, BT_GATT_CHRC_READ,
			       BT_GATT_PERM_READ, tps_read, NULL, NULL),
);

/* ---- BLEash custom service: firmware version, LED enable ---- */
static uint8_t led_enabled = 1;

static ssize_t ver_read(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
			uint16_t len, uint16_t offset)
{
	return bt_gatt_attr_read(conn, attr, buf, len, offset, bleash_fw_version,
				 strlen(bleash_fw_version));
}

static ssize_t led_read(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
			uint16_t len, uint16_t offset)
{
	return bt_gatt_attr_read(conn, attr, buf, len, offset, &led_enabled,
				 sizeof(led_enabled));
}

static ssize_t led_write(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			 const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	if (offset != 0 || len != 1) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}
	led_enabled = *(const uint8_t *)buf ? 1 : 0;
	tag_set_led_enabled(led_enabled);
	return len;
}

BT_GATT_SERVICE_DEFINE(bleash_svc,
	BT_GATT_PRIMARY_SERVICE(BLEASH_UUID_SVC),
	BT_GATT_CHARACTERISTIC(BLEASH_UUID_VERSION, BT_GATT_CHRC_READ,
			       BT_GATT_PERM_READ, ver_read, NULL, NULL),
	BT_GATT_CHARACTERISTIC(BLEASH_UUID_LED,
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
			       BT_GATT_PERM_READ_ENCRYPT | BT_GATT_PERM_WRITE_ENCRYPT,
			       led_read, led_write, NULL),
);

/* ---- Immediate Alert (Zephyr IAS server): "find my Tag" ---- */
static void ias_none(void) { tag_find_me(0); }
static void ias_mild(void) { tag_find_me(1); }
static void ias_high(void) { tag_find_me(2); }

BT_IAS_CB_DEFINE(tag_ias) = {
	.no_alert = ias_none,
	.mild_alert = ias_mild,
	.high_alert = ias_high,
};

void tag_gatt_set_battery(uint8_t percent)
{
	bt_bas_set_battery_level(percent);
}
