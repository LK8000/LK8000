/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 *
 * File:   PolygonTransform.h
 * Author: Bruno de Lacheisserie
 */
#pragma once

#include "MathFunctions.h"
#include "ScreenGeometry.h"

#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <numbers>
#include <ranges>
#include <span>
#include <type_traits>

/**
 * Any type with assignable x and y members (POINT, RasterPoint, ...).
 */
template <typename P>
concept PointLike = requires(P& p) {
  p.x = 0;
  p.y = 0;
  static_cast<int>(p.x);
  static_cast<int>(p.y);
};

/**
 * Any range whose elements are mutable PointLike objects
 * (C array, std::vector, std::span, ...).
 */
template <typename R>
concept PointRange =
    std::ranges::input_range<R> &&
    std::is_lvalue_reference_v<std::ranges::range_reference_t<R>> &&
    PointLike<std::remove_reference_t<std::ranges::range_reference_t<R>>>;

/**
 * Coordinate type of a point-like type (cv/ref qualifiers removed).
 */
template <typename P>
using point_scalar_t = std::remove_cvref_t<decltype(std::declval<P&>().x)>;

/**
 * A point-like type whose coordinates are exactly of type T.
 * Used to forbid silent precision loss, e.g. applying an integer transform
 * to floating-point points.
 */
template <typename P, typename T>
concept PointOf = PointLike<P> && std::same_as<point_scalar_t<P>, T>;

namespace detail {

// Fixed-point scale used by the integer path (1 << 10 = 1024).
constexpr int SCALE_SHIFT = 10;
constexpr int SCALE = 1 << SCALE_SHIFT;
// Added to the (scaled) origin so that the final right shift rounds to
// nearest instead of flooring.
constexpr int HALF = SCALE / 2;

constexpr unsigned TABLE_MASK = std::size(ISINETABLE) - 1;
constexpr unsigned QUARTER_TURN = std::size(ISINETABLE) / 4;

static_assert((std::size(ISINETABLE) & (std::size(ISINETABLE) - 1)) == 0,
              "ISINETABLE must be a power of 2");
// SCALE must match the scale of IBLSCALE(ISINETABLE[i]). If the symbol is
// reachable from this header, enable the check:
// static_assert(SCALE == ScreenScale::radix);

/**
 * Static-polymorphism helper: selects how a rotation is computed and applied
 * according to the coordinate type, at compile time.
 *
 * Each specialisation provides:
 *   - Coeffs                : the precomputed rotation state
 *   - Make(x, y, angle)     : builds Coeffs (origin = (x, y), angle in degrees)
 *   - Transform(c, point)   : returns the transformed copy of a point
 *
 * The transformation is: rotate the point (given relative to the origin)
 * around (0, 0), then translate it to the origin.
 */
template <typename T>
struct RotationPolicy {
  static_assert(sizeof(T) == 0,
                "PolygonTransform: unsupported coordinate type "
                "(use a floating-point or signed integer type)");
};

/**
 * Floating-point policy.
 * Coefficients are normalised (no division in the hot loop, no rounding
 * offset), so the compiler is free to use FMA and to vectorise.
 * Uses exact sin/cos instead of the quantised lookup table.
 */
template <std::floating_point T>
struct RotationPolicy<T> {
  struct Coeffs {
    T cos_a, sin_a;        // cosine / sine of the angle
    T origin_x, origin_y;  // translation applied after the rotation
  };

  static Coeffs Make(T x, T y, double angle) noexcept {
    // NOTE: the sign convention must match ISINETABLE / DEG_TO_INT.
    // If the float and integer paths differ, flip the sign of `rad`.
    const double rad = angle * (std::numbers::pi / 180.0);
    return {static_cast<T>(std::cos(rad)), static_cast<T>(std::sin(rad)), x, y};
  }

  template <typename P>
  static constexpr P Transform(const Coeffs& c, const P& p) noexcept {
    P r = p;  // copy keeps any extra members of P
    r.x = static_cast<T>(p.x * c.cos_a - p.y * c.sin_a + c.origin_x);
    r.y = static_cast<T>(p.y * c.cos_a + p.x * c.sin_a + c.origin_y);
    return r;
  }
};

/**
 * Integer policy (fixed point).
 * Uses ISINETABLE for deterministic results without any FPU dependency.
 *
 * The accumulator is `int` for types up to `int`, and 64-bit for wider
 * types. With a 32-bit accumulator, |coordinate| must stay below ~2^20
 * (products are scaled by 1024), which is far beyond any screen size.
 * Unsigned types are rejected: negative results would wrap silently.
 */
template <std::signed_integral T>
struct RotationPolicy<T> {
  using acc_t =
      std::conditional_t<(sizeof(T) > sizeof(int)), std::int64_t, int>;

  struct Coeffs {
    acc_t cos_a, sin_a;        // cosine / sine scaled by SCALE
    acc_t origin_x, origin_y;  // origin scaled by SCALE, including +HALF
  };

  static Coeffs Make(T x, T y, double angle) noexcept {
    const unsigned a = static_cast<unsigned>(DEG_TO_INT(angle));
    return {
      static_cast<acc_t>(IBLSCALE(ISINETABLE[(a + QUARTER_TURN) & TABLE_MASK])),
      // The mask also protects against out-of-range table indices.
      static_cast<acc_t>(IBLSCALE(ISINETABLE[a & TABLE_MASK])),
      static_cast<acc_t>(x) * SCALE + HALF,
      static_cast<acc_t>(y) * SCALE + HALF
    };
  }

  template <typename P>
  static constexpr P Transform(const Coeffs& c, const P& p) noexcept {
    P r = p;  // copy keeps any extra members of P
    const acc_t x = p.x;
    const acc_t y = p.y;
    // Arithmetic right shift == floor division: correct rounding for
    // negative values (guaranteed by C++20), unlike `/ SCALE` which
    // truncates towards zero.
    r.x = static_cast<T>((x * c.cos_a - y * c.sin_a + c.origin_x) >> SCALE_SHIFT);
    r.y = static_cast<T>((y * c.cos_a + x * c.sin_a + c.origin_y) >> SCALE_SHIFT);
    return r;
  }
};

}  // namespace detail

/**
 * Rotates points by an angle (in degrees) and translates them to an origin.
 *
 * Points are given RELATIVE to the origin: each point is rotated around
 * (0, 0), then offset by the origin. In other words, a polygon defined
 * around (0, 0) ends up rotated and centred on the origin.
 *
 * T is the coordinate type of the points to transform. The implementation
 * is chosen at compile time through detail::RotationPolicy: fixed point for
 * signed integer types, exact sin/cos for floating-point types. Points of
 * a different coordinate type are rejected at compile time.
 *
 * The angle must be finite.
 *
 * Usage:
 *   PolygonTransform t(origin, angle);          // T deduced from origin.x
 *   PolygonTransform<float> tf(10.f, 20.f, 45); // explicit type
 *   t.Apply(points);                            // vector, array, span, ...
 */
template <typename T, typename Policy = detail::RotationPolicy<T>>
class PolygonTransform {
  typename Policy::Coeffs coeffs;

 public:
  PolygonTransform() = delete;

  /** Transform with origin (x, y). */
  PolygonTransform(T x, T y, double angle) noexcept
      : coeffs(Policy::Make(x, y, angle)) {}

  /** Transform with a point-like origin (converted to T if needed). */
  template <PointLike P>
  PolygonTransform(const P& offset, double angle) noexcept
      : PolygonTransform(static_cast<T>(offset.x), static_cast<T>(offset.y), angle) {}

  /** Transforms every point of the range in place. */
  template <PointRange R>
    requires PointOf<std::remove_cvref_t<std::ranges::range_reference_t<R>>, T>
  void Apply(R&& poly) const noexcept {
    // Local copy: the compiler cannot assume that writing a point aliases
    // our members, so it keeps the coefficients in registers and can
    // vectorise the loop.
    const auto c = coeffs;
    for (auto& p : poly) {
      p = Policy::Transform(c, p);
    }
  }

  /** Transforms a raw array of points in place. */
  template <PointOf<T> P>
  void Apply(P* poly, size_t size) const noexcept {
    Apply(std::span<P>(poly, size));
  }
};

// Deduce T from the origin point's coordinate type.
template <PointLike P>
PolygonTransform(const P&, double) -> PolygonTransform<point_scalar_t<P>>;
