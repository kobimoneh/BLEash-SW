/* BLEash GATT UUIDs and shared BLE constants. */
#ifndef BLEASH_UUID_H_
#define BLEASH_UUID_H_

#include <zephyr/bluetooth/uuid.h>

/* Custom BLEash service: 6b1e0001-b1ea-5400-8000-00805f9b34fb (random base) */
#define BLEASH_UUID_BASE(n) BT_UUID_128_ENCODE(0x6b1e0000 + (n), 0xb1ea, 0x5400, 0x8000, 0x00805f9b34fbULL)

#define BLEASH_UUID_SVC_VAL     BLEASH_UUID_BASE(1)
#define BLEASH_UUID_VERSION_VAL BLEASH_UUID_BASE(2) /* read: firmware version string */
#define BLEASH_UUID_LED_VAL     BLEASH_UUID_BASE(3) /* read/write: uint8 LED enable */

#define BLEASH_UUID_SVC     BT_UUID_DECLARE_128(BLEASH_UUID_SVC_VAL)
#define BLEASH_UUID_VERSION BT_UUID_DECLARE_128(BLEASH_UUID_VERSION_VAL)
#define BLEASH_UUID_LED     BT_UUID_DECLARE_128(BLEASH_UUID_LED_VAL)

/* Connection parameters (README 5.1): 1 s interval, no latency, 4 s timeout. */
#define BLEASH_CONN_INTERVAL   800 /* x 1.25 ms */
#define BLEASH_CONN_LATENCY    0
#define BLEASH_CONN_TIMEOUT    400 /* x 10 ms */

/* Pairing window on the Tag after battery insert, and on the Buzzer. */
#define BLEASH_PAIRING_WINDOW_MS (60 * 1000)

extern const char bleash_fw_version[];

#endif
