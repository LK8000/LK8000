/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 *
 * File:   ThermalTrend.h
 *
 * The climb to expect now, from the climbs so far, the recent ones counting most.
 * Display only: nothing here feeds MacCready, final glide or any other value.
 */

#ifndef _CALC_THERMALTREND_H_
#define _CALC_THERMALTREND_H_

#include <cstddef>
#include <deque>
#include <utility>
#include <vector>

struct NMEA_INFO;
struct DERIVED_INFO;

class ThermalTrend {
 public:
  struct Result {
    double climb = 0;   // m/s, 0 : not known yet
    int direction = 0;  // -1 weakening, 0 steady, 1 getting stronger
    int compare = 0;    // while circling : 1 present climb is worth it, -1 weaker than the trend, 0 unknown
  };

  void Reset();

  // a climb this much older counts half ; works at once, also on the climbs already flown
  void SetHalfLife(double seconds);

  /**
   * Call once per GPS fix.
   * @circling, @climb_start_* : present climb
   * @climb_end_* : read only at the fix where circling ends
   */
  Result Update(double time, double altitude, bool circling,
                double climb_start_time, double climb_start_altitude,
                double climb_end_time, double climb_end_altitude);

 private:
  struct Climb {
    double start_time;
    double start_altitude;
    double end_time;
    double end_altitude;

    double rate() const { return (end_altitude - start_altitude) / (end_time - start_time); }
  };

  void AddClimb(const Climb& climb);
  static bool SameThermal(const Climb& previous, double start_time);
  double Average(std::size_t count, double half) const;

  double half_life = 30 * 60;

  std::vector<Climb> climbs;
  std::deque<std::pair<double, double>> last_minute;  // time, altitude
  double last_time = -1;
  bool was_circling = false;
  int last_compare = 0;
};

void UpdateThermalTrend(NMEA_INFO* Basic, DERIVED_INFO* Calculated);
void ResetThermalTrend(DERIVED_INFO* Calculated);

#endif  // _CALC_THERMALTREND_H_
