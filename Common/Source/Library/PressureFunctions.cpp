/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id$
*/
#include "options.h"
#include "externs.h"
#include "McReady.h"

static constexpr double k1 = 0.190263;
static constexpr double inv_k1 = 1.0 / k1;
static constexpr double k2 = 8.417286e-5;
static constexpr double inv_k2 = 1.0 / k2;

//
// 6 march 2014 by Bruno and Paolo
// This is to correct sinkrate adjusted for air density
//
double AirDensitySinkRate(double ias, double qnhaltitude) {

    double sinktas = GlidePolar::SinkRate(ias)*AirDensityRatio(QNHAltitudeToQNEAltitude(qnhaltitude));

    // this can actually happen with a bad polar file loaded!
    BUGSTOP_LKASSERT(sinktas<=0);
    if (sinktas>0) sinktas=0;
    return sinktas;
}


//
// Corrected 2026-12 : physical load-factor transform.
//   At load n, same CL occurs at ias/sqrt(n). The evaluated polar is scaled
//   by n * sqrt(n):
//       w_n(ias) = n * sqrt(n) * w_1g(ias/sqrt(n))
//   AirDensityRatio is applied ONCE to the total : the whole value is
//   consistently in the true (TAS-vertical) domain, including the gload part.
//
double AirDensitySinkRate(double ias, double qnhaltitude, double gload) {

  // sanitize load factor (also protects sqrt)
  // Note: fabs() treats inverted and upright flight the same magnitude-wise.
  // Physically incorrect (inverted polar differs from upright), but acceptable
  // because: (1) no inverted polar available, (2) inverted flight is rare/brief,
  // (3) magnitude scaling is a reasonable approximation for vario calculations.
  const double n = max(0.1, fabs(gload));
  const double sqn = sqrt(n);

  // equivalent 1-g airspeed : same CL point on the polar
  double ias_equiv = ias / sqn;

  // do not extrapolate the polar below min-sink :
  // the fitted quadratic is unreliable there. (Trade-off : mildly
  // conservative for extreme n at very low ias.)
  // should use stall speed (if provided) instead of min-sink for more accurate
  // low-speed
  ias_equiv = max(GlidePolar::Vminsink(), ias_equiv);

  // polar evaluated in its native IAS domain, then ONE density
  // transposition to the true domain for the complete value.
  double sink = GlidePolar::SinkRate(ias_equiv) * n * sqn
              * AirDensityRatio(QNHAltitudeToQNEAltitude(qnhaltitude));

  // legacy guard against bad polar files (LP-49 style corruption)
  BUGSTOP_LKASSERT(sink <= 0);
  return min(0.0, sink);
}


double AltitudeToStaticPressure(double ref, double alt) {
  // example, alt= 100, ref=1014
  // ps = 100203 Pa
  assert(isfinite(alt)); // bug with Android ndk r21 ( release only )
  double ps = 100.0*pow((pow(ref,k1)-k2*alt), inv_k1);
  return isfinite(ps) ? ps : 0.0;
}

double QNHAltitudeToStaticPressure(double alt) {
  return AltitudeToStaticPressure(QNH, alt);
}

double QNEAltitudeToStaticPressure(double alt) {
  return AltitudeToStaticPressure(PRESSURE_STANDARD, alt);
}

double StaticPressureToAltitude(double ref, double ps) {
  // example, ref=1014, ps=100203
  // alt= 100

  double alt = (pow(ref,k1) - pow(ps/100.0, k1))* inv_k2;
  assert(isfinite(alt)); // bug with Android ndk r21 ( release only )
  return alt;
}

double StaticPressureToQNHAltitude(double ps) {
  return StaticPressureToAltitude(QNH, ps);
}

double StaticPressureToQNEAltitude(double ps) {
  return StaticPressureToAltitude(PRESSURE_STANDARD, ps);
}

// Converts altitude with QNH=1013.25 reference to QNH adjusted altitude
double QNEAltitudeToQNHAltitude(double alt) {
  return StaticPressureToQNHAltitude(QNEAltitudeToStaticPressure(alt));
}

double QNHAltitudeToQNEAltitude(double alt) {
  return StaticPressureToQNEAltitude(QNHAltitudeToStaticPressure(alt));
}


double FindQNH(double alt_raw, double alt_known) {
  // find QNH so that the static pressure gives the specified altitude
  // (altitude can come from GPS or known airfield altitude or terrain
  // height on ground)

  // This function assumes the barometric altitude (alt_raw) is
  // already adjusted for QNH ---> the function returns the
  // QNH value to make the barometric altitude equal to the
  // alt_known value.

  // step 1, find static pressure from device assuming it's QNH adjusted
  double psraw = QNHAltitudeToStaticPressure(alt_raw);
  // step 2, calculate QNH so that reported alt will be known alt  
  return AltitudeToStaticPressure(psraw / 100., -alt_known) / 100.;

  // example, QNH=1014, ps=100203
  // alt= 100
  // alt_known = 120
  // qnh= 1016
}


// Standard atmosphere (ISA) air density in kg/m3 from QNE altitude (m).
// Returns 1.225 kg/m3 at sea level.
double AirDensity(double qne_altitude) {
  if (qne_altitude>44330){
      qne_altitude=44330;
  }
  if (qne_altitude<-200) { // min altitude
      TESTBENCH_DO_ONLY(10,StartupStore(_T(".... INVALID ALTITUDE in AirDensity: %f%s"),qne_altitude,NEWLINE));
      qne_altitude=-200;
  }

  double rho = pow((44330.8-qne_altitude)/42266.5,1.0/0.234969);
  BUGSTOP_LKASSERT(rho>0);
  if (rho <= 0) {
    // fallback to sea level standard air density if calculation fails
    rho = 1.225;
  }
  return rho;
}


// Returns TAS/IAS = sqrt(rho0/rho) at the given QNE altitude (m).
// Divide TAS by this number to get IAS, multiply IAS by it to get TAS.
double AirDensityRatio(double qne_altitude) {
  double rho = AirDensity(qne_altitude);
  double rho_rat = sqrt(1.225/rho);
  return rho_rat;
}

// Moist air density (kg/m3) from:
//   hr        = relative humidity as a FRACTION (0.0 .. 1.0), NOT a percentage
//   temp      = air temperature (degrees C)
//   abs_press = absolute (static) pressure (Pa)
// rho = (p - 0.378 * e) / (Rd * T), where e is the water vapour pressure
// computed with a Magnus-type approximation (230.617 ~ 0.378 * 610.8 Pa).
double AirDensity( double hr, double temp, double abs_press ) {
  return (1/(287.06*(temp+273.15)))*(abs_press - 230.617 * hr * exp((17.5043*temp)/(241.2+temp)));
}

// True Air Speed (m/s) from dynamic pressure, humidity, temperature and
// absolute pressure, using the incompressible Bernoulli equation:
//   TAS = sqrt(2 * delta_press / rho)
//   delta_press = differential (pitot - static) pressure (Pa)
//   hr          = relative humidity as a FRACTION (0.0 .. 1.0)
//   temp        = air temperature (degrees C)
//   abs_press   = absolute static pressure (Pa)
// Accurate to about 1% up to ~250 km/h; not valid at high speed.
double TrueAirSpeed( double delta_press, double hr, double temp, double abs_press ) {
  double rho = AirDensity(hr,temp,abs_press);
  return sqrt(2 * delta_press / rho);
}

// True Air Speed from Indicated Air Speed and QNE altitude (ISA atmosphere).
// TAS = IAS * sqrt(rho0 / rho), with rho0 = 1.225 kg/m3.
// ias and the returned TAS share the same unit.
double TrueAirSpeed(double ias, double qne_altitude) {
  double rho = AirDensity(qne_altitude);
  return ias * sqrt(1.225 / rho);
}

// Indicated Air Speed from True Air Speed and QNE altitude (ISA atmosphere).
// IAS = TAS / sqrt(rho0 / rho), with rho0 = 1.225 kg/m3.
// tas and the returned IAS share the same unit.
double IndicatedAirSpeed(double tas, double qne_altitude) {
  double rho = AirDensity(qne_altitude);
  return tas / sqrt(1.225 / rho);
}

#ifndef DOCTEST_CONFIG_DISABLE
#include <doctest/doctest.h>
#include <cmath>

TEST_CASE("pressure") {

  auto Approx = [](double value) {
    return doctest::Approx(value).epsilon(0.01);
  };

  double old_QNH = std::exchange(QNH, 1013.25);

  SUBCASE("pressure to QNE") {
    CHECK(Approx(   0.0) == StaticPressureToQNEAltitude(101325.));
    CHECK(Approx( 540.1) == StaticPressureToQNEAltitude( 95000.));
    CHECK(Approx( 988.1) == StaticPressureToQNEAltitude( 90000.));
    CHECK(Approx(1948.2) == StaticPressureToQNEAltitude( 80000.));
    CHECK(Approx(3010.9) == StaticPressureToQNEAltitude( 70000.));
  }

  SUBCASE("QNE to pressure") {
    CHECK(Approx(101325.00) == QNEAltitudeToStaticPressure(   0.));
    CHECK(Approx( 90970.09) == QNEAltitudeToStaticPressure( 900.));
    CHECK(Approx( 81489.22) == QNEAltitudeToStaticPressure(1800.));
    CHECK(Approx( 70108.54) == QNEAltitudeToStaticPressure(3000.));
  }

  QNH = 996.;

  SUBCASE("pressure to QNH") {
    CHECK(Approx(-144.829) == StaticPressureToQNHAltitude(101325.));
    CHECK(Approx(   0.000) == StaticPressureToQNHAltitude( 99600.));
    CHECK(Approx( 844.860) == StaticPressureToQNHAltitude( 90000.));
    CHECK(Approx(1804.302) == StaticPressureToQNHAltitude( 80000.));
    CHECK(Approx(2867.575) == StaticPressureToQNHAltitude( 70000.));
  }

  SUBCASE("QNH to pressure") {
    CHECK(Approx(99600.00) == QNHAltitudeToStaticPressure(   0.));
    CHECK(Approx(88464.50) == QNHAltitudeToStaticPressure(1000.));
    CHECK(Approx(78574.00) == QNHAltitudeToStaticPressure(2000.));
    CHECK(Approx(68828.00) == QNHAltitudeToStaticPressure(3000.));
  }

  QNH = 1013.25;

  SUBCASE("QNE to QNH") {
    CHECK(doctest::Approx(1000.) == QNEAltitudeToQNHAltitude(1000.));
    CHECK(doctest::Approx(2000.) == QNEAltitudeToQNHAltitude(2000.));
    CHECK(doctest::Approx(3000.) == QNEAltitudeToQNHAltitude(3000.));
  }

  SUBCASE("QNH to QNE") {
    CHECK(doctest::Approx(1000.) == QNHAltitudeToQNEAltitude(1000.));
    CHECK(doctest::Approx(2000.) == QNHAltitudeToQNEAltitude(2000.));
    CHECK(doctest::Approx(3000.) == QNHAltitudeToQNEAltitude(3000.));
  }

  SUBCASE("FindQNH") {
    CHECK(doctest::Approx(1013.25) == FindQNH(0., 0.));
    CHECK(doctest::Approx(1013.25) == FindQNH(100., 100.));
    CHECK(doctest::Approx(1015.65) == FindQNH(100., 120.));
    CHECK(doctest::Approx(1010.85) == FindQNH(120., 100.));
  }


  QNH = old_QNH;
}

using doctest::Approx;

TEST_CASE("AirDensity (QNE altitude) matches ISA") {
  SUBCASE("sea level is 1.225 kg/m3") {
    CHECK(AirDensity(0.0) == Approx(1.225).epsilon(1e-4));
  }
  SUBCASE("5000 m is about 0.7364 kg/m3") {
    CHECK(AirDensity(5000.0) == Approx(0.7364).epsilon(2e-3));
  }
  SUBCASE("10000 m is about 0.4135 kg/m3") {
    CHECK(AirDensity(10000.0) == Approx(0.4135).epsilon(5e-3));
  }
  SUBCASE("density decreases with altitude") {
    CHECK(AirDensity(0.0) > AirDensity(1000.0));
    CHECK(AirDensity(1000.0) > AirDensity(5000.0));
    CHECK(AirDensity(5000.0) > AirDensity(10000.0));
  }
  SUBCASE("density is always positive") {
    CHECK(AirDensity(44330.0) > 0.0);
    CHECK(AirDensity(100000.0) > 0.0);
    CHECK(AirDensity(-1000.0) > 0.0);
  }
}

TEST_CASE("TrueAirSpeed from IAS and QNE altitude") {
  SUBCASE("TAS equals IAS at sea level") {
    CHECK(TrueAirSpeed(100.0, 0.0) == Approx(100.0).epsilon(1e-4));
    CHECK(TrueAirSpeed(27.8, 0.0) == Approx(27.8).epsilon(1e-4));
  }
  SUBCASE("TAS/IAS is about 1.290 at 5000 m") {
    CHECK(TrueAirSpeed(100.0, 5000.0) == Approx(129.0).epsilon(2e-3));
  }
  SUBCASE("TAS/IAS is about 1.722 at 10000 m") {
    CHECK(TrueAirSpeed(100.0, 10000.0) == Approx(172.2).epsilon(5e-3));
  }
  SUBCASE("TAS grows with altitude for a constant IAS") {
    CHECK(TrueAirSpeed(100.0, 1000.0) > TrueAirSpeed(100.0, 0.0));
    CHECK(TrueAirSpeed(100.0, 3000.0) > TrueAirSpeed(100.0, 1000.0));
    CHECK(TrueAirSpeed(100.0, 8000.0) > TrueAirSpeed(100.0, 3000.0));
  }
  SUBCASE("TAS is linear in IAS") {
    CHECK(TrueAirSpeed(200.0, 3000.0) == Approx(2.0 * TrueAirSpeed(100.0, 3000.0)));
    CHECK(TrueAirSpeed(0.0, 3000.0) == Approx(0.0));
  }
  SUBCASE("TAS uses the ratio from AirDensityRatio") {
    CHECK(TrueAirSpeed(100.0, 4000.0) == Approx(100.0 * AirDensityRatio(4000.0)));
  }
}

TEST_CASE("IndicatedAirSpeed from TAS and QNE altitude") {
  SUBCASE("IAS equals TAS at sea level") {
    CHECK(IndicatedAirSpeed(100.0, 0.0) == Approx(100.0).epsilon(1e-4));
  }
  SUBCASE("IAS is about 77.5 when TAS is 100 at 5000 m") {
    CHECK(IndicatedAirSpeed(100.0, 5000.0) == Approx(77.5).epsilon(2e-3));
  }
  SUBCASE("IAS is about 58.1 when TAS is 100 at 10000 m") {
    CHECK(IndicatedAirSpeed(100.0, 10000.0) == Approx(58.1).epsilon(5e-3));
  }
  SUBCASE("IAS decreases with altitude for a constant TAS") {
    CHECK(IndicatedAirSpeed(100.0, 1000.0) < IndicatedAirSpeed(100.0, 0.0));
    CHECK(IndicatedAirSpeed(100.0, 5000.0) < IndicatedAirSpeed(100.0, 1000.0));
  }
  SUBCASE("IAS = TAS / AirDensityRatio") {
    CHECK(IndicatedAirSpeed(100.0, 4000.0) == Approx(100.0 / AirDensityRatio(4000.0)));
  }
}

TEST_CASE("IAS <-> TAS round trip") {
  const double altitudes[] = { -200.0, 0.0, 500.0, 1500.0, 3000.0, 5000.0, 8000.0, 12000.0 };
  const double speeds[]    = { 0.0, 10.0, 27.8, 100.0, 250.0 };

  for (double alt : altitudes) {
    for (double v : speeds) {
      CAPTURE(alt);
      CAPTURE(v);
      CHECK(IndicatedAirSpeed(TrueAirSpeed(v, alt), alt) == Approx(v));
      CHECK(TrueAirSpeed(IndicatedAirSpeed(v, alt), alt) == Approx(v));
    }
  }
}

TEST_CASE("Altitude clamping") {
  SUBCASE("below -200 m is clamped to -200 m") {
    CHECK(TrueAirSpeed(100.0, -5000.0) == Approx(TrueAirSpeed(100.0, -200.0)));
    CHECK(IndicatedAirSpeed(100.0, -5000.0) == Approx(IndicatedAirSpeed(100.0, -200.0)));
  }
  SUBCASE("above 44330 m is clamped to 44330 m") {
    CHECK(TrueAirSpeed(100.0, 60000.0) == Approx(TrueAirSpeed(100.0, 44330.0)));
    CHECK(IndicatedAirSpeed(100.0, 60000.0) == Approx(IndicatedAirSpeed(100.0, 44330.0)));
  }
  SUBCASE("results stay finite at the limits") {
    CHECK(std::isfinite(TrueAirSpeed(100.0, 44330.0)));
    CHECK(std::isfinite(TrueAirSpeed(100.0, -200.0)));
  }
}

#endif
