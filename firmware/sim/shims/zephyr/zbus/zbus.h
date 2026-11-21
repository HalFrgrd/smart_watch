/* Host simulator shim for <zephyr/zbus/zbus.h> */
#ifndef SIM_ZEPHYR_ZBUS_H_
#define SIM_ZEPHYR_ZBUS_H_

struct zbus_channel {
	int dummy;
};

#define ZBUS_CHAN_DECLARE(...) struct _sim_zbus_chan_unused_ ## __LINE__ { int _x; }
#define ZBUS_OBS_DECLARE(...)  struct _sim_zbus_obs_unused_ ## __LINE__  { int _x; }

#endif /* SIM_ZEPHYR_ZBUS_H_ */
