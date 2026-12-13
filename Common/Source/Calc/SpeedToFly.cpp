/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id$
 */

#include "externs.h"
#include "McReady.h"
#include "Math/SelfTimingKalmanFilter1d.hpp"

#ifdef DEBUG_STF
  #define LogD(...) DebugLog(_T("[STF] ") __VA_ARGS__)
#else
  #define LogD(...)  // Does nothing
#endif

namespace {

double GetHeadWind(const NMEA_INFO* Basic, const DERIVED_INFO* Calculated) {
  if (Calculated->HeadWind != -999) {
    return Calculated->HeadWind;
  }
  return 0.;
}

class stf_filter final {
 public:
  stf_filter() = default;

  double update(double v_raw, double var_measure = 0.64) {
    if (active_mode != AircraftCategory) {
      set_mode(AircraftCategory);
    }

    auto t_us = MonotonicClockUS();
    // ---------- anti-overshoot ----------
    double delta = v_raw - filter.GetXAbs();
    double dt = static_cast<double>(t_us - filter.GetLastUpdateUS()) / 1e6;
    double limit = max_slope * dt;
    if (std::abs(delta) > limit) {
      v_raw = filter.GetXAbs() + std::copysign(limit, delta);
    }

    // ---------- Kalman update ----------
    filter.Update(t_us, v_raw, var_measure);

    return filter.GetXAbs();
  }

 private:
  void set_mode(AircraftCategory_t mode) {
    if (mode == AircraftCategory_t::umParaglider) {
      var_meas = 3.0;   // process noise
      max_slope = 4.0;  // m/s²
    }
    else {
      var_meas = 0.4;   // process noise
      max_slope = 1.0;  // m/s²
    }
    active_mode = mode;
    filter.SetAccelerationVariance(var_meas);
    filter.Reset();
  }

  AircraftCategory_t active_mode = AircraftCategory_t::umUnknown;
  double var_meas;
  double max_slope;
  SelfTimingKalmanFilter1d filter = {1};
};

}  // namespace

/**
 * @brief Sollfahrt / Dolphin Speed for the current aircraft and conditions.
 *
 * This function computes the optimal cruising speed and the speed for best
 * efficiency based on the current MacCready setting, wind conditions, and
 * aircraft polar.
 *
 * @param Basic NMEA information.
 * @param Calculated Derived information to store results.
 */
void SpeedToFly(const NMEA_INFO* Basic, DERIVED_INFO* Calculated) {
  // Netto vario (TRUE domain) -- guaranteed by NettoVario() for the
  // locally-computed branches; for the device branch this depends on the device
  // (TODO: cross-check netto vs Vario - sink, polar must be consistent).
  const double Netto = Calculated->NettoVario;

  // HeadWind = TAS - GroundSpeed (TRUE domain)
  const double HeadWind = GetHeadWind(Basic, Calculated);

  const double qnh_altitude = GetCurrentAltitude(*Basic);

  // TAS/IAS density ratio (> 1 in altitude). Needed to keep every limits in the
  // same domain as the STF result (TAS).
  const double r = AirDensityRatio(QNHAltitudeToQNEAltitude(qnh_altitude));

  // paragliders should never fly slower than bestL/D speed (trim speed),
  // for other aircraft categories, use sink speed as the floor.
  const double vmin_ias = (AircraftCategory == AircraftCategory_t::umParaglider)
                              ? GlidePolar::Vbestld()
                              : GlidePolar::Vminsink();

  // vmin must respect both the load-adjusted minimum speed and the density ratio.
  const double gload = std::max(0.1, fabs(Calculated->Gload));
  const double vmin = vmin_ias * r * sqrt(gload);

  const double vmax = std::max(vmin, SAFTEYSPEED * r);

  auto limit = [&](double v) {
    return std::clamp(v, vmin, vmax);
  };

  // Vme: TAS for best efficiency (no MC), in the current wind and netto
  // airmass. This differs from VOpt, which applies wind only on final glide.
  const double Vme_raw = GlidePolar::STF(0, Netto, HeadWind, qnh_altitude);

  // TAS for best efficiency
  static stf_filter vme_filter;
  Calculated->Vme = limit(vme_filter.update(limit(Vme_raw)));

  // TAS for best glide ratio at current MacCready setting.
  auto VOptHeadWind = [&]() {
    if (AircraftCategory == AircraftCategory_t::umParaglider && HeadWind > 0) {
      // For paragliders, headwind heavily penalizes glide performance.
      // The priority is "staying airborne" before optimizing average speed,
      // so head wind is always used, only tail wind is ignored.
      return HeadWind;
    }
    if (Calculated->FinalGlide && ValidTaskPoint(ActiveTaskPoint)) {
      // MacCready theory: wind only counts on final glide.
      // TODO: config parameter to "always use wind".
      return HeadWind;
    }
    return 0.0;
  };

  double VOptnew =
      GlidePolar::STF(MACCREADY, Netto, VOptHeadWind(), qnh_altitude);

  static stf_filter vopt_filter;
  Calculated->VOpt = limit(vopt_filter.update(limit(VOptnew)));

  LogD(
      _T("MC: %2.2f, Netto: %2.1f, Gload: %2.1f, HeadWind: %2.1f, Vme: ")
      _T("%3.1f, VOpt: %3.1f"),
      MACCREADY, Netto, gload, Units::ToHorizontalSpeed(HeadWind),
      Units::ToHorizontalSpeed(Calculated->Vme),
      Units::ToHorizontalSpeed(Calculated->VOpt));
}
