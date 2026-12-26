/*
 * TrafficSim.h
 *
 * Bench test only: synthetic FANET traffic around own position, to load
 * the traffic table, the Bluetooth link and the navigation app.
 * Built only with -DENABLE_TRAFFIC_SIM. Nothing is ever transmitted by radio.
 */

#ifndef TRAFFICSIM_H
#define TRAFFICSIM_H

#if defined(ENABLE_TRAFFIC_SIM)

#include <stdint.h>

#define TRAFFIC_SIM_MAX       40
#define TRAFFIC_SIM_TIMEOUT   (10 * 60 * 1000UL) /* ms */
#define TRAFFIC_SIM_ADDR      0xFDE000

#define TRAFFIC_SIM_EXTERNAL  (-1)

/*
 * range: metres, interval: seconds (0 = FANET rule), loss: percent
 * interval TRAFFIC_SIM_EXTERNAL: positions come from the host, see _put()
 */
void TrafficSim_set(int count, int range, int interval, int loss);
void TrafficSim_stop(void);
/* metres from own position, degrees, m/s; id 1-255, type as in $PFLAA */
void TrafficSim_put(int id, float east, float north, float up,
                    float course, float speed, float climb, int type);
int  TrafficSim_remaining(void); /* seconds */
void TrafficSim_loop(void);
bool TrafficSim_active(void);
int  TrafficSim_count(void);
int  TrafficSim_visible(void);

bool TrafficSim_BLE_connected(void); /* a client gets NMEA data */

extern uint32_t TrafficSim_BLE_dropped; /* bytes */
extern uint32_t TrafficSim_received;    /* positions from the host */

#endif /* ENABLE_TRAFFIC_SIM */
#endif /* TRAFFICSIM_H */
