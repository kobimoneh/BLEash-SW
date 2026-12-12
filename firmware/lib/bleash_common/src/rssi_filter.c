#include <bleash/rssi_filter.h>

void rssi_filter_init(struct rssi_filter *f, int8_t alert_dbm, int8_t clear_dbm, uint8_t shift)
{
	f->alert_dbm = alert_dbm;
	f->clear_dbm = clear_dbm;
	f->shift = shift;
	rssi_filter_reset(f);
}

void rssi_filter_reset(struct rssi_filter *f)
{
	f->acc = 0;
	f->primed = false;
	f->far = false;
}

int8_t rssi_filter_value(const struct rssi_filter *f)
{
	int32_t v = f->acc;

	/* round to nearest dBm, symmetric for negative values */
	return (int8_t)((v >= 0) ? (v + 8) / 16 : -((-v + 8) / 16));
}

bool rssi_filter_add(struct rssi_filter *f, int8_t rssi_dbm)
{
	int32_t sample = (int32_t)rssi_dbm * 16;

	/* 127 means "RSSI not available" in HCI; ignore it */
	if (rssi_dbm == 127) {
		return f->far;
	}

	if (!f->primed) {
		f->acc = sample;
		f->primed = true;
	} else {
		f->acc += (sample - f->acc) / (1 << f->shift);
	}

	int8_t v = rssi_filter_value(f);

	if (!f->far && v < f->alert_dbm) {
		f->far = true;
	} else if (f->far && v > f->clear_dbm) {
		f->far = false;
	}
	return f->far;
}
