/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 *
 * File:   Polar.h
 * Author: Bruno de Lacheisserie
 */
#include "Polar.h"
#include "Quadratic.h"
#include "VectorVario.h"
#include "Defines.h"
#include "MessageLog.h"

extern double POLAR[3];
extern double WEIGHTS[3];

namespace GliderPolar {
namespace {

class ToQuadratic {
 public:
  explicit ToQuadratic(const Discret& discret) : discret(discret) {}

  // find the best STF polar for the given discretized polar points to minimize
  // the STF error.
  operator Quadratic() {
    if (discret.size() < 3) {
      throw std::runtime_error("Not enough points to generate quadratic polar");
    }
    const auto& first = discret.front();
    const auto& last = discret.back();

    const auto middle_range = std::ranges::subrange(std::next(discret.begin()),
                                                    std::prev(discret.end()));

    auto valid_middle =
        middle_range | std::views::transform([&](const Discret::Point& p) {
          // construct the quadratic polar for the current middle point
          return std::make_pair(p, GliderPolar::Quadratic(first, p, last));
        }) |
        std::views::filter([](const auto& c) {
          // keep only valid quadratic polars
          return c.second.IsValid();
        }) |
        std::views::common;  // make the view a common range to use end()

    // find the middle point that minimizes the STF error
    const auto best_it =
        std::ranges::min_element(valid_middle, {}, [this](const auto& c) {
          return STFError(c.second);
        });

    if (best_it != valid_middle.end()) {
      return (*best_it).second;
    }

    throw std::runtime_error("No valid middle point found for quadratic polar");
  }

 private:
  // Calculate the squared error between the discret polar STF and the STF
  // predicted by the quadratic polar.
  double STFError(const Quadratic& quadratic) {
    struct MCWeight {
      double mc;
      double weight;
    };

    // Test cases for different MC values and their corresponding weights,
    // weight is used to prioritize most used MC values in the error
    // calculation.

    // clang-format off
    constexpr MCWeight tests[] = {
        {0.0, 5.0},
        {0.5, 5.0},
        {1.0, 4.0},
        {2.0, 3.0},
        {3.0, 2.0},
        {4.0, 1.0}
    };
    // clang-format on

    double err = 0.0;
    for (auto t : tests) {
      const double v_a = discret.STF(t.mc);
      const double v_b = quadratic.STF(t.mc);

      const double dv = v_a - v_b;

      err += t.weight * dv * dv;
    }
    return err;
  }

 private:
  const Discret& discret;
};

}  // namespace


bool Update(const Quadratic& polar, double DryWeight,
                         double BallastWeight) {
  if (!polar.IsValid()) {
    // Invalid polar coefficients
    return false;
  }

  if (!(DryWeight > WEIGHTS[WEIGHT_PILOT]) || !(BallastWeight >= 0.)) {
    // Invalid weight values
    return false;
  }

  std::ranges::copy(polar.GetCoefficients(), POLAR);

  WEIGHTS[WEIGHT_PLANEDRY] = DryWeight - WEIGHTS[WEIGHT_PILOT];
  WEIGHTS[WEIGHT_WATER] = BallastWeight;

  // now scale off weight
  if ((WEIGHTS[WEIGHT_PILOT] + WEIGHTS[WEIGHT_PLANEDRY]) >= 0) {
    double scale = std::sqrt(WEIGHTS[WEIGHT_PILOT] + WEIGHTS[WEIGHT_PLANEDRY]);
    POLAR[0] = POLAR[0] * scale;
    POLAR[2] = POLAR[2] / scale;
  }

  return true;
}

bool Update(const Quadratic& polar) {
  return GliderPolar::Update(polar,
                             WEIGHTS[WEIGHT_PILOT] + WEIGHTS[WEIGHT_PLANEDRY],
                             WEIGHTS[WEIGHT_WATER]);
}

bool Update(double sproj, double ar, double auw,
                         const std::string_view& harness) {
  try {
    VectorVario polar(sproj, ar, auw, harness);
    return GliderPolar::Update(ToQuadratic{polar}, auw, 0.0);
  }
  catch (std::exception& e) {
    StartupStore(_T("GliderPolar: %s"), to_tstring(e.what()).c_str());
  }
  return false;
}

}  // namespace GliderPolar
