/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 *
 * File:   ThermalTrend.cpp
 */

#include "externs.h"
#include "ThermalTrend.h"
#include <algorithm>
#include <cmath>

namespace {

// Chosen by comparing predictions with the next climb on recorded paraglider flights.
constexpr double min_climb_time = 45;       // s
constexpr double min_climb_gain = 20;       // m
constexpr double same_thermal_gap = 60;     // s, a shorter break is still the same thermal
constexpr double half_life_fast = 10 * 60;  // s, for the arrow
constexpr double half_life_slow = 40 * 60;  // s, for the arrow
constexpr double arrow_limit = 0.15;        // fast against slow
constexpr double gap_start = 15 * 60;       // s without a climb before the trend goes down
constexpr double gap_loss = 0.10 / (5 * 60);  // 10 % every 5 minutes
constexpr double gap_min_factor = 0.5;
constexpr double compare_time = 60;         // s, average used for the colour
constexpr double compare_margin = 0.2;      // m/s, keep the colour inside this

double GapFactor(double gap) {
  return std::clamp(1. - (gap - gap_start) * gap_loss, gap_min_factor, 1.);
}

}  // namespace

void ThermalTrend::Reset() {
  const double keep = half_life;
  *this = {};
  half_life = keep;
}

void ThermalTrend::SetHalfLife(double seconds) {
  half_life = std::max(seconds, 60.);
}

bool ThermalTrend::SameThermal(const Climb& previous, double start_time) {
  return (start_time - previous.end_time) < same_thermal_gap;
}

void ThermalTrend::AddClimb(const Climb& climb) {
  // written this way round to refuse NaN too
  if (!(climb.end_time - climb.start_time > 0)) {
    return;
  }
  const double gain = climb.end_altitude - climb.start_altitude;

  if (!climbs.empty() && SameThermal(climbs.back(), climb.start_time)) {
    if (gain > 0) {
      climbs.back().end_time = climb.end_time;
      climbs.back().end_altitude = climb.end_altitude;
    }
    return;
  }

  if (climb.end_time - climb.start_time >= min_climb_time && gain >= min_climb_gain) {
    climbs.push_back(climb);
  }
}

double ThermalTrend::Average(size_t count, double half) const {
  double sum = 0;
  double weights = 0;
  for (size_t i = 0; i < count; ++i) {
    const double weight = std::exp2((climbs[i].end_time - climbs[count - 1].end_time) / half);
    sum += weight * climbs[i].rate();
    weights += weight;
  }
  return sum / weights;
}

ThermalTrend::Result ThermalTrend::Update(double time, double altitude, bool circling,
                                          double climb_start_time, double climb_start_altitude,
                                          double climb_end_time, double climb_end_altitude) {
  if (time < last_time) {
    Reset();  // replay started again
  }
  last_time = time;

  last_minute.emplace_back(time, altitude);
  while (time - last_minute.front().first > compare_time) {
    last_minute.pop_front();
  }

  if (was_circling && !circling) {
    AddClimb({climb_start_time, climb_start_altitude, climb_end_time, climb_end_altitude});
  }
  if (!circling || !was_circling) {
    last_compare = 0;
  }
  was_circling = circling;

  // While circling the trend is made of the thermals before this one only,
  // otherwise the present climb would be compared with itself.
  size_t count = climbs.size();
  if (circling && count > 0 && SameThermal(climbs.back(), climb_start_time)) {
    --count;
  }
  if (count < 2) {
    return {};
  }

  const double gap = (circling ? climb_start_time : time) - climbs[count - 1].end_time;
  const double factor = GapFactor(gap);

  Result result;
  result.climb = Average(count, half_life) * factor;

  if (count >= 3) {
    const double ratio = Average(count, half_life_fast) * factor / Average(count, half_life_slow);
    result.direction = (ratio > 1 + arrow_limit) - (ratio < 1 - arrow_limit);
  }

  if (circling && (time - climb_start_time) >= compare_time) {
    const double elapsed = time - last_minute.front().first;
    if (elapsed > compare_time / 2) {
      const double now = (altitude - last_minute.front().second) / elapsed;
      const double diff = now - result.climb;
      if (last_compare == 0 || std::abs(diff) > compare_margin) {
        last_compare = diff >= 0 ? 1 : -1;
      }
    }
  }
  result.compare = last_compare;
  return result;
}

namespace {
ThermalTrend thermal_trend;  // calculation thread only
}

void UpdateThermalTrend(NMEA_INFO* Basic, DERIVED_INFO* Calculated) {
  thermal_trend.SetHalfLife(ThermalTrendTime * 60.);
  const auto result = thermal_trend.Update(
      Basic->Time, Calculated->NavAltitude + Calculated->EnergyHeight, Calculated->Circling,
      Calculated->ClimbStartTime, Calculated->ClimbStartAlt,
      Calculated->CruiseStartTime, Calculated->CruiseStartAlt + Calculated->EnergyHeight);

  Calculated->ThermalTrend = result.climb;
  Calculated->ThermalTrendDirection = result.direction;
  Calculated->ThermalTrendCompare = result.compare;
}

void ResetThermalTrend(DERIVED_INFO* Calculated) {
  thermal_trend.Reset();
  Calculated->ThermalTrend = 0;
  Calculated->ThermalTrendDirection = 0;
  Calculated->ThermalTrendCompare = 0;
}

#ifndef DOCTEST_CONFIG_DISABLE
#include <doctest/doctest.h>

namespace {

// flies climbs at a given rate, one fix per second
struct TestFlight {
  ThermalTrend trend;
  ThermalTrend::Result result;
  double time = 1000;
  double altitude = 1000;
  double start_time = -1, start_altitude = 0;
  double end_time = -1, end_altitude = 0;

  void Step(double rate, bool circling) {
    time += 1;
    altitude += rate;
    result = trend.Update(time, altitude, circling, start_time, start_altitude, end_time, end_altitude);
  }
  void Climb(double seconds, double rate) {
    start_time = time;
    start_altitude = altitude;
    for (int i = 0; i < seconds; ++i) Step(rate, true);
  }
  void Glide(double seconds) {
    end_time = time;
    end_altitude = altitude;
    for (int i = 0; i < seconds; ++i) Step(-1, false);
  }
};

}  // namespace

TEST_CASE("ThermalTrend") {
  TestFlight f;

  SUBCASE("shown from the second climb") {
    f.Climb(300, 2);
    f.Glide(600);
    CHECK_EQ(f.result.climb, 0);
    f.Climb(300, 2);
    CHECK_EQ(f.result.climb, 0);
    CHECK_EQ(f.result.compare, 0);
    f.Glide(1);
    CHECK_EQ(f.result.climb, doctest::Approx(2));
    CHECK_EQ(f.result.direction, 0);
  }

  SUBCASE("2.4 2.6 2.2 1.5 1.3, 15 minutes apart") {
    f.trend.SetHalfLife(15 * 60);
    for (double rate : {2.4, 2.6, 2.2, 1.5, 1.3}) {
      f.Climb(300, rate);
      f.Glide(600);
    }
    CHECK_EQ(f.result.climb, doctest::Approx(1.587).epsilon(0.001));
    CHECK_EQ(f.result.direction, -1);
    // a longer period is closer to the average of all (2.0), a shorter one to the last climb
    f.trend.SetHalfLife(60 * 60);
    f.Step(-1, false);
    CHECK_EQ(f.result.climb, doctest::Approx(1.884).epsilon(0.001));
    CHECK_EQ(f.result.direction, -1);  // the arrow does not use the period
    f.trend.SetHalfLife(5 * 60);
    f.Step(-1, false);
    CHECK_EQ(f.result.climb, doctest::Approx(1.337).epsilon(0.001));
  }

  SUBCASE("getting stronger") {
    for (double rate : {0.8, 1.0, 2.0, 2.5}) {
      f.Climb(300, rate);
      f.Glide(600);
    }
    CHECK_EQ(f.result.direction, 1);
  }

  SUBCASE("too short, too weak or sinking circles are ignored") {
    f.Climb(300, 2); f.Glide(300);
    f.Climb(300, 2); f.Glide(100);
    f.Climb(30, 5); f.Glide(100);
    f.Climb(100, 0.1); f.Glide(100);
    f.Climb(200, -3); f.Glide(100);
    CHECK_EQ(f.result.climb, doctest::Approx(2).epsilon(0.05));
  }

  SUBCASE("a short break is the same thermal") {
    f.Climb(300, 1); f.Glide(300);
    f.Climb(150, 2); f.Glide(30);
    f.Climb(150, 2);
    CHECK_EQ(f.result.climb, 0);  // still the second thermal, not finished
    f.Glide(1);
    CHECK_GT(f.result.climb, 1.2);
    // spiral down right after : the climb stays as it was
    const double before = f.result.climb;
    f.Glide(20);
    f.Climb(100, -5); f.Glide(1);
    CHECK_EQ(f.result.climb, doctest::Approx(before));
  }

  SUBCASE("a long time without a climb lowers the trend, to half at most") {
    f.Climb(300, 2); f.Glide(300);
    f.Climb(300, 2); f.Glide(900);
    CHECK_EQ(f.result.climb, doctest::Approx(2));
    for (int i = 0; i < 600; ++i) f.Step(0, false);
    CHECK_EQ(f.result.climb, doctest::Approx(1.6).epsilon(0.001));
    for (int i = 0; i < 7200; ++i) f.Step(0, false);
    CHECK_EQ(f.result.climb, doctest::Approx(1));
  }

  SUBCASE("colour while circling") {
    f.Climb(300, 2); f.Glide(300);
    f.Climb(300, 2); f.Glide(300);
    f.Climb(55, 3);
    CHECK_EQ(f.result.compare, 0);  // first minute
    for (int i = 0; i < 65; ++i) f.Step(3, true);
    CHECK_EQ(f.result.compare, 1);
    for (int i = 0; i < 70; ++i) f.Step(1.9, true);
    CHECK_EQ(f.result.compare, 1);  // within 0.2 m/s : unchanged
    for (int i = 0; i < 70; ++i) f.Step(1, true);
    CHECK_EQ(f.result.compare, -1);
    CHECK_EQ(f.result.climb, doctest::Approx(2));  // the present climb does not move it
    f.Glide(1);
    CHECK_EQ(f.result.compare, 0);
  }

  SUBCASE("back in time starts again") {
    f.Climb(300, 2); f.Glide(300);
    f.Climb(300, 2); f.Glide(300);
    CHECK_GT(f.result.climb, 0);
    f.time = 500;
    f.Step(0, false);
    CHECK_EQ(f.result.climb, 0);
  }
}
#endif
