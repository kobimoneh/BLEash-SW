#include <bleash/alert_sm.h>
#include <stddef.h>

static const char *const state_names[AS_COUNT] = {
	"OFF", "PAIRING", "SEARCHING", "WATCHING", "ALERT", "SILENCED", "FOUND",
};

static const char *const event_names[AE_COUNT] = {
	"BOOT_BONDED", "BOOT_UNBONDED", "BONDED", "CONNECTED", "DISCONNECTED",
	"FAR", "NEAR", "BTN_SHORT", "BTN_LONG", "BTN_VLONG", "TICK",
};

const char *alert_state_name(enum alert_state s)
{
	return (s < AS_COUNT) ? state_names[s] : "?";
}

const char *alert_event_name(enum alert_event e)
{
	return (e < AE_COUNT) ? event_names[e] : "?";
}

void alert_sm_init(struct alert_sm *sm, const struct alert_sm_cfg *cfg)
{
	sm->state = AS_OFF;
	sm->cfg = *cfg;
	sm->in_state_ms = 0;
	sm->connected = false;
	sm->far = false;
}

static bool go(struct alert_sm *sm, enum alert_state next)
{
	if (next == sm->state) {
		return false;
	}
	sm->state = next;
	sm->in_state_ms = 0;
	return true;
}

/* Tag is "lost" if not connected or too far. */
static bool tag_ok(const struct alert_sm *sm)
{
	return sm->connected && !sm->far;
}

bool alert_sm_event(struct alert_sm *sm, enum alert_event ev, uint32_t arg)
{
	/* Track link facts first, independent of state. */
	switch (ev) {
	case AE_CONNECTED:
		sm->connected = true;
		sm->far = false;
		break;
	case AE_DISCONNECTED:
		sm->connected = false;
		break;
	case AE_FAR:
		sm->far = true;
		break;
	case AE_NEAR:
		sm->far = false;
		break;
	case AE_TICK:
		sm->in_state_ms += arg;
		break;
	default:
		break;
	}

	/* Events valid in every state. */
	if (ev == AE_BTN_LONG && sm->state != AS_PAIRING) {
		return go(sm, AS_OFF);
	}
	if (ev == AE_BTN_VLONG) {
		sm->connected = false;
		sm->far = false;
		return go(sm, AS_PAIRING);
	}

	switch (sm->state) {
	case AS_OFF:
		if (ev == AE_BOOT_BONDED) {
			return go(sm, AS_SEARCHING);
		}
		if (ev == AE_BOOT_UNBONDED) {
			return go(sm, AS_PAIRING);
		}
		break;

	case AS_PAIRING:
		if (ev == AE_BONDED) {
			return go(sm, sm->connected ? AS_WATCHING : AS_SEARCHING);
		}
		if (ev == AE_BTN_LONG ||
		    (ev == AE_TICK && sm->cfg.pairing_timeout_ms &&
		     sm->in_state_ms >= sm->cfg.pairing_timeout_ms)) {
			return go(sm, AS_OFF);
		}
		break;

	case AS_SEARCHING:
		if (ev == AE_CONNECTED) {
			return go(sm, AS_WATCHING);
		}
		if (ev == AE_TICK && sm->cfg.search_timeout_ms &&
		    sm->in_state_ms >= sm->cfg.search_timeout_ms) {
			return go(sm, AS_ALERT);
		}
		break;

	case AS_WATCHING:
		if (!tag_ok(sm)) {
			return go(sm, AS_ALERT);
		}
		break;

	case AS_ALERT:
		if (tag_ok(sm)) {
			return go(sm, AS_FOUND);
		}
		if (ev == AE_BTN_SHORT) {
			return go(sm, AS_SILENCED);
		}
		break;

	case AS_SILENCED:
		if (tag_ok(sm)) {
			return go(sm, AS_FOUND);
		}
		if (ev == AE_TICK && sm->cfg.silence_ms &&
		    sm->in_state_ms >= sm->cfg.silence_ms) {
			return go(sm, AS_ALERT);
		}
		break;

	case AS_FOUND:
		if (!tag_ok(sm)) {
			return go(sm, AS_ALERT);
		}
		if (ev == AE_TICK && sm->in_state_ms >= sm->cfg.found_ms) {
			return go(sm, AS_WATCHING);
		}
		break;

	default:
		break;
	}
	return false;
}
