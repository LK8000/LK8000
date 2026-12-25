/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 * 
 * File:   PGCircleTaskPt.cpp
 * Author: Bruno de Lacheisserie
 * 
 * Created on 6 octobre 2012, 12:27
 */

#include "PGTaskPt.h"
#include "PGCircleTaskPt.h"
#include "Library/newuoa.h"

namespace {

class OptimizedDistance final {
public:

    OptimizedDistance(const ProjPt& prev, const ProjPt& cur, const ProjPt& next, const double radius) 
            : m_prev(prev), m_cur(cur), m_next(next), m_radius(radius) { }

    double operator()(int n, double *theta) const {
        ProjPt optPoint(m_cur.x + m_radius * cos(*theta), m_cur.y + m_radius * sin(*theta));

        ProjPt a = m_prev - optPoint;
        ProjPt b = m_next - optPoint;

        return Length(a) + Length(b);
    }
private:
    const ProjPt& m_prev;
    const ProjPt& m_cur;
    const ProjPt& m_next;
    const double m_radius;
};

} // namespace

PGCircleTaskPt::PGCircleTaskPt(ProjPt&& point, double Radius)
    : PGTaskPt(std::forward<ProjPt>(point)), m_Radius(Radius) { }

void PGCircleTaskPt::Optimize(const ProjPt& prev, const ProjPt& next) {
    if(m_Radius == 0.0){
        return;
    }

    if (IsNull(m_Optimized)) {
        // first run : init m_Optimized with center ...
        m_Optimized = m_Center;
    }
    const auto& a = prev;
    const auto& b = IsNull(next) ? m_Center : next;

    if (!CrossPoint(a, b, m_Optimized)) {
        OptimizedDistance Fmin(a, m_Center, b, m_Radius);
        double x0 = 0;
        double d1 = min_newuoa(1, &x0, Fmin, PI, 0.01 / m_Radius);
        if (Distance(prev, m_Center) < m_Radius) {
            double x1 = x0 + PI;
            double d2 = min_newuoa(1, &x1, Fmin, PI, 0.01 / m_Radius);
            if (d2 < d1) {
                x0 = x1;
            }
        }

        m_Optimized = {
            m_Center.x + m_Radius * cos(x0), 
            m_Center.y + m_Radius * sin(x0)
        };
    }
}

bool PGCircleTaskPt::CrossPoint(const ProjPt& prev, const ProjPt& next, ProjPt& optimized) {
    ProjPt A = prev - m_Center;
    ProjPt B = next - m_Center;
    if(A == B) {
        // Next and prev is same point -> ignore next...
        B = ProjPt(0, 0);
    }
    ProjPt A2(A.x * A.x, A.y * A.y);
    ProjPt B2(B.x * B.x, B.y * B.y);
    ProjPt::scalar_type R2 = (m_Radius * m_Radius);

    bool PrevOutside = (A2.x + A2.y) > R2;
    bool NextOutside = (B2.x + B2.y) > R2;

    if (!PrevOutside && !NextOutside) {
        return false; // no cross point
    }

    ProjPt AB = B - A;

    ProjPt::scalar_type a = (AB.x * AB.x) + (AB.y * AB.y);
    ProjPt::scalar_type b = 2 * ((AB.x * A.x) + (AB.y * A.y));
    ProjPt::scalar_type c = A2.x + A2.y - R2;

    double bb4ac = (b * b) -(4 * a * c);
    if (bb4ac < 0) {
        return false;
    }

    bool bCrossPoint = false;
    double k = 0;
    if (bb4ac == 0) {
        LKASSERT(a);
        // one point
        k = -b / (2 * a);
        bCrossPoint = true;
    }

    if (bb4ac > 0) {
        LKASSERT(a);
        bCrossPoint = true;
        // Two point, 
        if (!PrevOutside || m_Exit) {
            k = (-b + sqrt(bb4ac)) / (2 * a); // output : prev inside, or start cylinder
        } else {
            k = (-b - sqrt(bb4ac)) / (2 * a); // input : prev outside, first border of the cylinder
        }
    }

    if (bCrossPoint) {
        ProjPt O = prev + ((next - prev) * k);
        if (DotProduct((next - prev), O - prev) > 0 &&
                DotProduct((prev - next), O - next) > 0) {
            optimized = O;
            return true;
        }
    }

    // no point
    return false;
}

#ifndef DOCTEST_CONFIG_DISABLE
#include <doctest/doctest.h>

TEST_CASE("Optimised point of a cylinder crossed by the route") {
    auto optimize = [](const ProjPt& prev, const ProjPt& next) {
        PGCircleTaskPt cylinder(ProjPt(10000., 10000.), 400.);
        cylinder.Optimize(prev, next);
        return cylinder.getOptimized();
    };

    SUBCASE("from outside : where the route enters") {
        const ProjPt p = optimize({9000., 10000.}, {20000., 10000.});
        CHECK(p.x == doctest::Approx(9600.));
        CHECK(p.y == doctest::Approx(10000.));
    }
    SUBCASE("from inside : where the route leaves") {
        const ProjPt p = optimize({9900., 10000.}, {20000., 10000.});
        CHECK(p.x == doctest::Approx(10400.));
        CHECK(p.y == doctest::Approx(10000.));
    }
    SUBCASE("no jump when the route starts to cross the cylinder") {
        const ProjPt before = optimize({9000., 9599.}, {11000., 9599.}); // passes 1 m outside
        const ProjPt after = optimize({9000., 9601.}, {11000., 9601.});  // passes 1 m inside
        CHECK(Distance(before, after) < 50.);
    }
}
#endif
