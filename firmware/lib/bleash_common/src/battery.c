#include <zephyr/kernel.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/logging/log.h>
#include <bleash/battery.h>

LOG_MODULE_REGISTER(bleash_batt, CONFIG_BLEASH_LOG_LEVEL);

/* Typical PMEG2010 drop at the low average current of the board. */
#define DIODE_DROP_MV 100

static const struct adc_dt_spec vdd = ADC_DT_SPEC_GET_BY_IDX(DT_PATH(zephyr_user), 0);

int bleash_battery_init(void)
{
	if (!adc_is_ready_dt(&vdd)) {
		return -ENODEV;
	}
	return adc_channel_setup_dt(&vdd);
}

int bleash_battery_vdd_mv(void)
{
	int16_t buf;
	struct adc_sequence seq = {
		.buffer = &buf,
		.buffer_size = sizeof(buf),
	};
	int err = adc_sequence_init_dt(&vdd, &seq);

	if (err) {
		return err;
	}
	err = adc_read_dt(&vdd, &seq);
	if (err) {
		return err;
	}

	int32_t mv = buf;

	err = adc_raw_to_millivolts_dt(&vdd, &mv);
	return err ? err : (int)mv;
}

int bleash_battery_vbat_mv(void)
{
	int mv = bleash_battery_vdd_mv();

	return (mv < 0) ? mv : mv + DIODE_DROP_MV;
}

/* CR2450 under light load: voltage -> percent (approximate). */
static const struct {
	uint16_t mv;
	uint8_t pct;
} curve[] = {
	{3000, 100}, {2900, 80}, {2800, 60}, {2700, 40},
	{2600, 20}, {2500, 10}, {2400, 5}, {2200, 0},
};

uint8_t bleash_battery_percent(int vbat_mv)
{
	if (vbat_mv >= curve[0].mv) {
		return 100;
	}
	for (size_t i = 1; i < ARRAY_SIZE(curve); i++) {
		if (vbat_mv >= curve[i].mv) {
			int dv = curve[i - 1].mv - curve[i].mv;
			int dp = curve[i - 1].pct - curve[i].pct;

			return curve[i].pct + (vbat_mv - curve[i].mv) * dp / dv;
		}
	}
	return 0;
}
