/*
 * TrafficSim.cpp
 *
 * Bench test only, see TrafficSim.h
 */

#if defined(ENABLE_TRAFFIC_SIM)

#include "system/SoC.h"
#include "TrafficHelper.h"
#include "TrafficSim.h"
#include "driver/GNSS.h"
#include "driver/RF.h"
#include "protocol/radio/Legacy.h"

uint32_t TrafficSim_BLE_dropped = 0;
uint32_t TrafficSim_received    = 0;

static int           sim_count = 0;
static int           sim_range = 5000;
static int           sim_intvl = 0;
static int           sim_loss  = 20;
static unsigned long sim_start = 0;
static unsigned long sim_tick  = 0;
static uint32_t      sim_sec   = 0;

bool TrafficSim_active() { return sim_count > 0; }
int  TrafficSim_count()  { return sim_count; }

/* aircraft that NMEA_Export() is sending out right now */
int TrafficSim_visible()
{
  int n = 0;

  for (int i=0; i < MAX_TRACKING_OBJECTS; i++) {
    if (Container[i].addr &&
        (now() - Container[i].timestamp) <= TRAFFIC_EXPORT_TTL(Container[i].protocol)) {
      n++;
    }
  }
  return n;
}

int TrafficSim_remaining()
{
  unsigned long t = millis() - sim_start;
  return sim_count > 0 && t < TRAFFIC_SIM_TIMEOUT ? (TRAFFIC_SIM_TIMEOUT - t) / 1000 : 0;
}

void TrafficSim_stop() { TrafficSim_set(0, sim_range, sim_intvl, sim_loss); }

void TrafficSim_set(int count, int range, int interval, int loss)
{
  /* host driven and already running: change the number, keep the traffic */
  bool keep = interval == TRAFFIC_SIM_EXTERNAL && sim_intvl == interval &&
              sim_count > 0 && count > 0;

  sim_range = constrain(range, 300, 50000);
  sim_intvl = constrain(interval, TRAFFIC_SIM_EXTERNAL, 60);
  sim_loss  = constrain(loss, 0, 90);
  sim_count = constrain(count, 0, TRAFFIC_SIM_MAX);
  sim_start = sim_tick = millis();
  sim_sec   = 0;
  if (!keep) {
    TrafficSim_BLE_dropped = 0;
    TrafficSim_received    = 0;
  }

  for (int i=0; i < MAX_TRACKING_OBJECTS; i++) {
    if ((Container[i].addr & 0xFFFF00) == TRAFFIC_SIM_ADDR &&
        (!keep || (int) (Container[i].addr & 0xFF) > sim_count)) {
      Container[i] = EmptyFO;
    }
  }
}

/* put one aircraft into the traffic table, as if just received */
static void sim_add(int id, float east, float north, float up,
                    float course, float speed, float climb, int type)
{
  fo = EmptyFO;
  fo.protocol      = RF_PROTOCOL_FANET;
  fo.addr_type     = ADDR_TYPE_FANET;
  fo.addr          = TRAFFIC_SIM_ADDR + id;
  fo.timestamp     = ThisAircraft.timestamp;
  fo.aircraft_type = type;
  fo.latitude      = ThisAircraft.latitude  + north / 111320.0;
  fo.longitude     = ThisAircraft.longitude +
                     east / (111320.0 * cosf(radians(ThisAircraft.latitude)));
  fo.altitude      = ThisAircraft.altitude + up;
  fo.course        = course;
  fo.speed         = speed / _GPS_MPS_PER_KNOT;
  fo.vs            = climb * _GPS_FEET_PER_METER * 60;

  Traffic_Update(&fo);
  Traffic_Add(&fo);
}

static void sim_emit(int i, float t)
{
  /* spread over all directions, from 200 m up to sim_range */
  float bearing = radians((i * 137) % 360);
  float range   = 200.0 + ((sim_range - 200.0) * (i + 1)) / sim_count;
  float north   = range * cosf(bearing);
  float east    = range * sinf(bearing);
  float up      = ((i * 53) % 900) - 300;
  float course, speed, climb;

  if (i % 3) {                                   /* circling, 20 s a turn */
    float a = 2 * PI * t / 20 + i;
    float c = 2 * PI * t / 240 + i;
    north  += 32 * cosf(a);
    east   += 32 * sinf(a);
    up     += 100 * sinf(c);
    course  = fmodf(degrees(a) + 90, 360);
    speed   = 10;
    climb   = 100 * cosf(c) * 2 * PI / 240;      /* up to 2.6 m/s */
  } else {                                       /* gliding to and fro */
    float  p = fmodf(t + i * 11, 200);
    bool  fwd = p < 100;
    north  += 11 * (fwd ? p : 200 - p) - 550;
    up     += 1.2 * (fwd ? 100 - p : p - 100);
    course  = fwd ? 0 : 180;
    speed   = 11;
    climb   = fwd ? -1.2 : 1.2;
  }

  sim_add(i + 1, east, north, up, course, speed, climb, AIRCRAFT_TYPE_PARAGLIDER);
}

void TrafficSim_put(int id, float east, float north, float up,
                    float course, float speed, float climb, int type)
{
  if (sim_count == 0 || sim_intvl != TRAFFIC_SIM_EXTERNAL ||
      id < 1 || id > sim_count) return;

  TrafficSim_received++;
  sim_add(id, east, north, up, course, speed, climb, constrain(type, 0, 15));
}

void TrafficSim_loop()
{
  if (sim_count == 0) return;

  if (millis() - sim_start > TRAFFIC_SIM_TIMEOUT) {
    TrafficSim_stop();
    return;
  }

  /* indoors: any origin will do, $PFLAA carries relative positions only */
  if (!isValidFix()) {
    ThisAircraft.latitude  = 46.0;
    ThisAircraft.longitude = 11.0;
    ThisAircraft.altitude  = 1500;
    ThisAircraft.course    = 0;
    ThisAircraft.speed     = 0;
  }

  if (sim_intvl == TRAFFIC_SIM_EXTERNAL) return;

  if (millis() - sim_tick < 1000) return;
  sim_tick += 1000;
  sim_sec++;

  /* FANET cadence: 5 s, plus 5 s every 10 neighbours */
  int interval = sim_intvl > 0 ? sim_intvl : 5 * (sim_count / 10 + 1);

  for (int i=0; i < sim_count; i++) {
    /* the first round has no losses, so that everybody shows up soon */
    if ((sim_sec + i * 7) % interval == 0 &&
        (sim_sec <= (uint32_t) interval || random(100) >= sim_loss)) {
      sim_emit(i, sim_sec);
    }
  }
}

#endif /* ENABLE_TRAFFIC_SIM */
