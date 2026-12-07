/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id$
*/

#include "externs.h"
#include <iterator>
#include <algorithm>
#include <array>
#include <utility>
#include <vector>
#include "NavFunctions.h"
#include "Util/ScopeExit.hxx"
#include "utils/lookup_table.h"
#include "CalcTask.h"
#include "Waypointparser.h"

bool TaskModified = false;
bool TargetModified = false;
TCHAR LastTaskFileName[MAX_PATH]= TEXT("\0");

namespace {

constexpr sector_type_t default_start_sectors[] = {
  sector_type_t::CIRCLE,
  sector_type_t::LINE,
  sector_type_t::SECTOR,
};

constexpr sector_type_t gp_start_sectors[] = {
  sector_type_t::CIRCLE,
  sector_type_t::LINE,
  sector_type_t::SECTOR,
  sector_type_t::SGP_START,
};

constexpr sector_type_t aat_start_sectors[] = {
  sector_type_t::CIRCLE,
  sector_type_t::LINE,
};

constexpr sector_type_t default_finish_sectors[] = {
  sector_type_t::CIRCLE,
  sector_type_t::LINE,
  sector_type_t::SECTOR,
};

constexpr sector_type_t aat_finish_sectors[] = {
  sector_type_t::CIRCLE,
  sector_type_t::LINE,
};

constexpr sector_type_t default_task_sectors[] = {
  sector_type_t::CIRCLE,
  sector_type_t::SECTOR,
  sector_type_t::DAe,
  sector_type_t::LINE,
};

constexpr sector_type_t aat_task_sectors[] = {
  sector_type_t::CIRCLE,
  sector_type_t::SECTOR,
};

constexpr sector_type_t gp_task_sectors[] = {
  sector_type_t::CIRCLE,
  sector_type_t::SECTOR,
  sector_type_t::ESS_CIRCLE,
  sector_type_t::DAe,
};


constexpr auto sector_labels_table = lookup_table<sector_type_t, const TCHAR*(*)()>({
  { sector_type_t::CIRCLE, MsgToken<210> }, // _@M210_ = "Cylinder"
  { sector_type_t::SECTOR, MsgToken<590> }, // _@M590_ = "Sector"
//  { sector_type_t::FAI_SECTOR, MsgToken<274> }, // _@M274_ = "FAI Sector"
  { sector_type_t::DAe, [] { return LKGetText(_T("DAe 0.5/10")); } },
  { sector_type_t::LINE, MsgToken<393> }, // _@M393_ = "Line"
  { sector_type_t::ESS_CIRCLE , MsgToken<2189> }, // _@M2189_ = "Circle ESS"
  { sector_type_t::SGP_START , [] { return _T("SGP Start line"); } },
});

template<size_t size>
class task_sectors_adaptor final : public task_sectors {
  using type_array_t = sector_type_t[size];
public:
  explicit task_sectors_adaptor(const type_array_t& array) : type_array(array) {}

  const sector_type_t* begin() const override {
    return std::begin(type_array);
  }
  const sector_type_t* end() const override {
    return std::end(type_array);
  }

  unsigned index(sector_type_t type) const override {
    auto it = std::find(begin(), end(), type);
    if (it != end()) {
      return std::distance(begin(), it);
    }
    return 0;
  }

  sector_type_t type(unsigned idx) const override {
    auto item = std::next(begin(), idx < std::size(type_array) ? idx : 0);
    return *item;
  }

private:
  const type_array_t& type_array;
};

template<size_t size>
std::unique_ptr<task_sectors> make_task_sectors_adaptor(const sector_type_t (&array)[size]) {
  return std::make_unique<task_sectors_adaptor<size>>(array);
}

} // namespace

const TCHAR* get_sectors_label(sector_type_t type) {
  auto label = sector_labels_table.get(type, []() {
    return _T("");
  });
  return label();
}

std::unique_ptr<task_sectors> get_start_sectors(task_type_t type) {
  switch (type) {  
  default:
  case task_type_t::DEFAULT:
    return make_task_sectors_adaptor(default_start_sectors);
  case task_type_t::GP:
    return make_task_sectors_adaptor(gp_start_sectors);
  case task_type_t::AAT:
    return make_task_sectors_adaptor(aat_start_sectors);
  }
}

std::unique_ptr<task_sectors> get_finish_sectors(task_type_t type) {
  switch (type) {  
  default:
  case task_type_t::DEFAULT:
  case task_type_t::GP:
    return make_task_sectors_adaptor(default_finish_sectors);
  case task_type_t::AAT:
    return make_task_sectors_adaptor(aat_finish_sectors);
  }
}

std::unique_ptr<task_sectors> get_task_sectors(task_type_t type) {
  switch (type) {  
  default:
  case task_type_t::DEFAULT:
    return make_task_sectors_adaptor(default_task_sectors);
  case task_type_t::AAT:
    return make_task_sectors_adaptor(aat_task_sectors);
  case task_type_t::GP:
    return make_task_sectors_adaptor(gp_task_sectors);
  }
}

GeoPoint GetWayPointPosition(const WAYPOINT& p) {
	return { p.Latitude, p.Longitude };
}

GeoPoint GetWaypointPosition(size_t idx) {
    return GetWayPointPosition(WayPointList[idx]);
}

GeoPoint GetTurnpointPosition(size_t idx) {
    return GetWaypointPosition(Task[idx].Index);
}

GeoPoint GetTurnpointTarget(size_t idx) {
  if (UseAATTarget()) {
    return {
      Task[idx].AATTargetLat,
      Task[idx].AATTargetLon
    };
  }
  return GetTurnpointPosition(idx);
}

GeoPoint GetFinishTarget(const GeoPoint& position) {
  const int final_index = getFinalWaypoint();
  if (final_index < 1 || !ValidTaskPointFast(final_index)) {
    return position;
  }

  const GeoPoint center = GetTurnpointPosition(final_index);
  const double radius = std::max(0.0, FinishRadius);

  switch (FinishLine) {
    case sector_type_t::CIRCLE: {
      const double distance = center.Distance(position);
      if (distance <= radius) {
        // already inside the finish cylinder : remaining distance is zero
        return position;
      }
      // closest point of the circle border, on the line joining the center
      // to the reference position.
      return center.Direct(center.Bearing(position), radius);
    }
    case sector_type_t::LINE: {
      if (radius <= 0.0) {
        return center;
      }
      // The finish line is centered on the waypoint and perpendicular to the
      // inbound course (same layout as TaskRendererLine).
      const double line_axis = AngleLimit360(Task[final_index].InBound + 90.0);

      // local frame centered on the line : `along` is the coordinate along the
      // line axis, clamped to the line segment.
      double distance = 0.0;
      double bearing = 0.0;
      center.Reverse(position, bearing, distance);
      const double rel = (bearing - line_axis) * DEG_TO_RAD;
      const double along = std::clamp(distance * cos(rel), -radius, radius);

      if (along >= 0.0) {
        return center.Direct(line_axis, along);
      }
      return center.Direct(AngleLimit360(line_axis + 180.0), -along);
    }
    default:
      // sector finish (or unknown type) : keep the current behavior
      return center;
  }
}

void UpdateAATFinishTarget(bool force) {
  if (!UseAATTarget() || DoOptimizeRoute()) {
    return;
  }

  const int final_index = getFinalWaypoint();
  if (final_index < 1 || !ValidTaskPointFast(final_index)) {
    return;
  }

  // The AAT task distance and the AAT target drawing must use the finish
  // waypoint center (AAT rules). For a Race To Goal task, keep the finish zone
  // boundary point as the planned target.
  const GeoPoint target =
      (gTaskType == task_type_t::AAT)
          ? GetTurnpointPosition(final_index)
          : GetFinishTarget(GetTurnpointTarget(final_index - 1));

  const GeoPoint current{Task[final_index].AATTargetLat, Task[final_index].AATTargetLon};
  const double min_move = std::max(100.0, FinishRadius * 0.01);
  if (!force && current.Distance(target) < min_move) {
    return;  // avoid useless updates, keep target steady
  }

  Task[final_index].AATTargetLat = target.latitude;
  Task[final_index].AATTargetLon = target.longitude;
  UpdateTargetAltitude(Task[final_index]);
}

double GetTaskDistanceToGoToFinishCenter(const GeoPoint& position) {
  const int final_index = getFinalWaypoint();
  if (final_index < 1 || !ValidTaskPointFast(final_index)) {
    return 0.0;
  }

  const int active = std::max(0, ActiveTaskPoint);

  // The final leg always ends at the finish waypoint center.
  GeoPoint next = (active >= final_index) ? GetTurnpointPosition(final_index)
                                          : GetTurnpointTarget(active);

  double distance = (active > 0) ? position.Distance(next) : 0.0;

  for (int i = active + 1; i <= final_index; ++i) {
    const GeoPoint point = (i == final_index) ? GetTurnpointPosition(i)
                                              : GetTurnpointTarget(i);
    distance += next.Distance(point);
    next = point;
  }

  return distance;
}

double GetTaskTotalDistanceToFinishCenter() {
  const int final_index = getFinalWaypoint();
  if (final_index < 1 || !ValidTaskPointFast(final_index)) {
    return 0.0;
  }

  double distance = 0.0;
  GeoPoint previous = GetTurnpointTarget(0);

  for (int i = 1; i <= final_index; ++i) {
    const GeoPoint point = (i == final_index) ? GetTurnpointPosition(i)
                                              : GetTurnpointTarget(i);
    distance += previous.Distance(point);
    previous = point;
  }

  return distance;
}

GeoPoint GetStartLineTarget(const GeoPoint& position) {
  // The start line is centered on the start waypoint and perpendicular to the
  // outbound course (same layout as TaskRendererLine), half length StartRadius.
  // We return the point of the start line that minimizes the total path
  //   distance(position -> point) + distance(point -> next turnpoint).
  const GeoPoint center = GetTurnpointPosition(0);
  const double line_axis = AngleLimit360(Task[0].OutBound + 90.0);

  // Local frame centered on the start line center:
  //   s = coordinate along the line axis, w = signed distance to the line.
  auto project = [&](const GeoPoint& p, double& s, double& w) {
    double d = 0.0;
    double brg = 0.0;
    center.Reverse(p, brg, d);
    const double rel = (brg - line_axis) * DEG_TO_RAD;
    s = d * cos(rel);
    w = d * sin(rel);
  };

  double sa = 0.0, wa = 0.0;  // current position (pilot)
  project(position, sa, wa);

  double sb = 0.0, wb = 0.0;  // next turnpoint
  project(GetTurnpointTarget(1), sb, wb);

  // For a point P = (t, 0) on the line, f(t) = |A-P| + |P-B| is convex in t,
  // so the optimum over the segment is clamp(t_opt, [ -StartRadius, +StartRadius ]).
  double t;
  if (wa * wb <= 0.0) {
    // A and B on opposite sides (or one on the line): the straight path A-B
    // already crosses the line, so the optimum is that crossing point.
    const double denom = wb - wa;
    if (fabs(denom) > 1e-9) {
      t = (sa * wb - wa * sb) / denom;
    } else {
      t = 0.5 * (sa + sb);  // both points on the line
    }
  } else {
    // A and B on the same side: reflect B across the line (wb -> -wb); the
    // optimum is where the straight path A-B' crosses the line.
    t = (sa * wb + wa * sb) / (wa + wb);
  }

  // clamp to the line segment (half length is StartRadius)
  if (t < -StartRadius) {
    t = -StartRadius;
  } else if (t > StartRadius) {
    t = StartRadius;
  }

  if (t >= 0.0) {
    return center.Direct(line_axis, t);
  }
  return center.Direct(AngleLimit360(line_axis + 180.0), -t);
}

sector_param GetTaskSectorParameter(int TskIdx) {
  if (TskIdx == 0) {
    // start ...
    return { StartLine, StartRadius };
  }

  if (!ValidTaskPoint(TskIdx + 1)) {
    // finish
    return { FinishLine, FinishRadius };
  }

  if (UseAATTarget()) { 
    // GP or AAT task 
    LKASSERT(ValidTaskPoint(TskIdx));  // could be -1
    if (Task[TskIdx].AATType == sector_type_t::SECTOR) {
      return { Task[TskIdx].AATType, Task[TskIdx].AATSectorRadius };
    } else {
      return { Task[TskIdx].AATType, Task[TskIdx].AATCircleRadius };
    }
  }

  return { SectorType, SectorRadius };
}

void ResetTaskWpt(TASK_POINT& TaskWpt) {
    TaskWpt.Index = -1;
    TaskWpt.AATTargetOffsetRadius = 0.0;
    TaskWpt.AATTargetOffsetRadial = 0.0;
    TaskWpt.AATTargetLocked = false;
    TaskWpt.AATType = SectorType;
    TaskWpt.AATSectorRadius = SectorRadius;
    TaskWpt.AATCircleRadius = SectorRadius;
    TaskWpt.AATStartRadial = 0;
    TaskWpt.AATFinishRadial = 360;
}

void ResetTaskStat(TASKSTATS_POINT& StatPt) {
    std::fill(std::begin(StatPt.IsoLine_valid), std::end(StatPt.IsoLine_valid), false);
}

void ResetTaskWaypoint(int j) {
    if(j>=0 && j<MAXTASKPOINTS) {
        ResetTaskWpt(Task[j]);
        ResetTaskStat(TaskStats[j]);
    } else {
        LKASSERT(false);
    }
}

void RefreshTaskWaypoint(int i) {
  if(i==0)
    {
      Task[i].Leg = 0;
      Task[i].InBound = 0;
    }
  else
    {
      if (Task[i-1].Index == Task[i].Index) {
        // Leg is Always 0 !
        Task[i].Leg = 0;

        // InBound need calculated with previous not same as current.
        int j = i-1;
        while(j>=0 && Task[j].Index == Task[i].Index) {
            --j;
        }
        if(j>=0) {
            DistanceBearing(WayPointList[Task[i].Index].Latitude,
                            WayPointList[Task[i].Index].Longitude,
                            WayPointList[Task[j].Index].Latitude,
                            WayPointList[Task[j].Index].Longitude,
                            nullptr,
                            &Task[i].InBound);
        } else {
            j = i+1;
            while(j>=0 && ValidWayPoint(Task[j].Index) && Task[j].Index == Task[i].Index) {
                j++;
            }
            if(ValidWayPoint(Task[j].Index)) {
                DistanceBearing(WayPointList[Task[j].Index].Latitude,
                                WayPointList[Task[j].Index].Longitude,
                                WayPointList[Task[i].Index].Latitude,
                                WayPointList[Task[i].Index].Longitude,
                                nullptr,
                                &Task[i].InBound);
            }
        }
      } else {
            DistanceBearing(WayPointList[Task[i].Index].Latitude,
                      WayPointList[Task[i].Index].Longitude,
                      WayPointList[Task[i-1].Index].Latitude,
                      WayPointList[Task[i-1].Index].Longitude,
                      &Task[i].Leg,
                      &Task[i].InBound);
      }

      Task[i].InBound += 180;
      if (Task[i].InBound >= 360)
        Task[i].InBound -= 360;

      Task[i-1].OutBound = Task[i].InBound;
      Task[i-1].Bisector = BiSector(Task[i-1].InBound,Task[i-1].OutBound);
      if (i==1) {
        if (EnableMultipleStartPoints()) {
          for (int j=0; j<MAXSTARTPOINTS; j++) {
            if ((StartPoints[j].Index != -1)&&(StartPoints[j].Active)) {
              DistanceBearing(WayPointList[StartPoints[j].Index].Latitude,
                              WayPointList[StartPoints[j].Index].Longitude,
                              WayPointList[Task[i].Index].Latitude,
                              WayPointList[Task[i].Index].Longitude,
                              nullptr, &StartPoints[j].OutBound);
            }
          }
        }
      }
    }
}


double FindInsideAATSectorDistance(double latitude,
                                   double longitude,
                                   int taskwaypoint,
                                   double course_bearing,
                                   double p_found) {

  double max_distance;
  if(Task[taskwaypoint].AATType == sector_type_t::SECTOR) {
    max_distance = Task[taskwaypoint].AATSectorRadius;
  } else {
    max_distance = Task[taskwaypoint].AATCircleRadius;
  }

  // Do binary bounds search for longest distance within sector

  double delta = max_distance;
  double t_distance_lower = p_found;
  double t_distance = p_found+delta*2;
  int steps = 0;
  do {

    double t_lat, t_lon;
    FindLatitudeLongitude(latitude, longitude,
                          course_bearing, t_distance,
                          &t_lat, &t_lon);

    if (InTurnSector({{t_lat, t_lon}, 0 }, taskwaypoint)) {
      t_distance_lower = t_distance;
      // ok, can go further
      t_distance += delta;
    } else {
      t_distance -= delta;
    }
    delta /= 2.0;
  } while ((delta>5.0)&&(steps++<20));

  return t_distance_lower;
}


double FindInsideAATSectorRange(double latitude,
                                double longitude,
                                int taskwaypoint,
                                double course_bearing,
                                double p_found) {

  double t_distance = FindInsideAATSectorDistance(latitude, longitude, taskwaypoint,
                                                  course_bearing, p_found);
  return (p_found /
          max(1.0,t_distance))*2-1;
}


namespace {

/**
 * Return the extend (radius) of an AAT zone of task point `taskwaypoint`.
 */
double GetAATZoneRadius(int taskwaypoint) {
  if (Task[taskwaypoint].AATType == sector_type_t::SECTOR) {
    return Task[taskwaypoint].AATSectorRadius;
  }
  return Task[taskwaypoint].AATCircleRadius;
}

/**
 * Remaining task distance through a point `p` of the AAT zone of `taskwaypoint`:
 *   distance(previous target -> p) + distance(p -> next target).
 * This is exactly the value represented by the AAT iso-lines (blue arcs).
 */
double AATThroughDistance(int taskwaypoint, const GeoPoint& p) {
  return DoubleLegDistance(taskwaypoint, p.longitude, p.latitude);
}

/**
 * Gradient of AATThroughDistance() at `p`, east/north components (per meter).
 * A small finite difference works for any zone shape.
 */
void AATThroughGradient(int taskwaypoint, const GeoPoint& p, double& gE, double& gN) {
  constexpr double eps = 5.0;
  const double f0 = AATThroughDistance(taskwaypoint, p);
  gE = (AATThroughDistance(taskwaypoint, p.Direct(90.0, eps)) - f0) / eps;
  gN = (AATThroughDistance(taskwaypoint, p.Direct(0.0, eps)) - f0) / eps;
}

/**
 * Move `p` along the gradient of AATThroughDistance() to the nearest point where
 * the remaining task distance equals `reference`, i.e. back onto the iso-line.
 * `max_step` bounds the correction so it stays local.
 */
GeoPoint AATReproject(int taskwaypoint, const GeoPoint& p, double reference, double max_step) {
  double gE = 0.0;
  double gN = 0.0;
  AATThroughGradient(taskwaypoint, p, gE, gN);
  const double gn = sqrt(gE * gE + gN * gN);
  if (gn < 1e-9) {
    return p;
  }
  const double bearing = AngleLimit360(RAD_TO_DEG * atan2(gE, gN));
  auto along = [&](double s) {
    return (s >= 0.0) ? p.Direct(bearing, s)
                      : p.Direct(AngleLimit360(bearing + 180.0), -s);
  };
  double lo = -max_step;
  double hi = max_step;
  if (AATThroughDistance(taskwaypoint, along(lo)) > reference) {
    return along(lo);
  }
  if (AATThroughDistance(taskwaypoint, along(hi)) < reference) {
    return along(hi);
  }
  for (int i = 0; i < 12; ++i) {
    const double middle = (lo + hi) / 2.0;
    if (AATThroughDistance(taskwaypoint, along(middle)) < reference) {
      lo = middle;
    } else {
      hi = middle;
    }
  }
  return along((lo + hi) / 2.0);
}

/**
 * Points where the iso-line (AATThroughDistance == reference) crosses the zone
 * boundary of `taskwaypoint`. These are the ends of the visible blue arc(s) and
 * are used as seeds to trace the iso-line, including when it is split into
 * several disconnected parts (non convex shape, or iso-line wider than the zone).
 */
void AATIsoLineBoundaryPoints(int taskwaypoint, double reference, std::vector<GeoPoint>& out) {
  out.clear();

  const TASK_POINT& tp = Task[taskwaypoint];
  const double radius = GetAATZoneRadius(taskwaypoint);
  if (radius <= 0.0) {
    return;
  }
  const GeoPoint center = GetTurnpointPosition(taskwaypoint);
  const double r = std::max(1.0, radius - 0.5);  // keep strictly inside the zone
  const bool is_sector = (tp.AATType == sector_type_t::SECTOR);

  // Scan an ordered series of boundary points and bisect every crossing of the
  // iso-line; the crossing point (inside the zone) is appended to `out`.
  auto scan = [&](const std::vector<GeoPoint>& series) {
    if (series.size() < 2) {
      return;
    }
    double prev = AATThroughDistance(taskwaypoint, series.front()) - reference;
    for (size_t i = 1; i < series.size(); ++i) {
      const double cur = AATThroughDistance(taskwaypoint, series[i]) - reference;
      if ((prev <= 0.0) != (cur <= 0.0)) {
        GeoPoint a = series[i - 1];
        GeoPoint b = series[i];
        double va = prev;
        for (int k = 0; k < 26; ++k) {
          const GeoPoint m{(a.latitude + b.latitude) / 2.0,
                           (a.longitude + b.longitude) / 2.0};
          const double vm = AATThroughDistance(taskwaypoint, m) - reference;
          if ((va <= 0.0) == (vm <= 0.0)) {
            a = m;
            va = vm;
          } else {
            b = m;
          }
        }
        out.push_back(a);
      }
      prev = cur;
    }
  };

  // outer boundary (arc of the cylinder, or of the sector)
  {
    const int n = is_sector ? 180 : 360;
    std::vector<GeoPoint> arc;
    arc.reserve(n + 1);
    if (is_sector) {
      const double start = tp.AATStartRadial;
      const double span = AngleLimit360(tp.AATFinishRadial - tp.AATStartRadial);
      for (int i = 0; i <= n; ++i) {
        arc.push_back(center.Direct(AngleLimit360(start + span * i / n), r));
      }
    } else {
      for (int i = 0; i <= n; ++i) {
        arc.push_back(center.Direct(AngleLimit360(360.0 * i / n), r));
      }
    }
    scan(arc);
  }

  // radial edges of a sector
  if (is_sector) {
    constexpr int n = 64;
    std::vector<GeoPoint> edge;
    edge.reserve(n + 1);
    for (int i = 0; i <= n; ++i) {
      edge.push_back(center.Direct(tp.AATStartRadial, r * i / n));
    }
    scan(edge);
    edge.clear();
    for (int i = 0; i <= n; ++i) {
      edge.push_back(center.Direct(tp.AATFinishRadial, r * i / n));
    }
    scan(edge);
  }
}

}  // namespace

GeoPoint GetAATNeutralTarget(int taskwaypoint) {
  const TASK_POINT& tp = Task[taskwaypoint];

  double targetbearing = AngleLimit360(tp.Bisector + tp.AATTargetOffsetRadial);

  double targetrange;
  if (tp.AATType == sector_type_t::SECTOR) {
    targetrange = ((tp.AATTargetOffsetRadius + 1.0) / 2.0);

    double aatbisector = HalfAngle(tp.AATStartRadial, tp.AATFinishRadial);

    if (fabs(AngleLimit180(aatbisector - targetbearing)) > 90) {
      // bisector is going away from sector
      targetbearing = Reciprocal(targetbearing);
      targetrange = 1.0 - targetrange;
    }
    if (!AngleInRange(tp.AATStartRadial, tp.AATFinishRadial, targetbearing, true)) {
      // Bisector is not within AAT sector, so
      // choose the closest radial as the target line

      if (fabs(AngleLimit180(tp.AATStartRadial - targetbearing)) <
          fabs(AngleLimit180(tp.AATFinishRadial - targetbearing))) {
        targetbearing = tp.AATStartRadial;
      } else {
        targetbearing = tp.AATFinishRadial;
      }
    }

    targetrange *= tp.AATSectorRadius;
  } else {
    targetrange = tp.AATTargetOffsetRadius * tp.AATCircleRadius;
  }

  return GetTurnpointPosition(taskwaypoint).Direct(targetbearing, targetrange);
}

bool GetAATCourseTarget(const GeoPoint& position, int taskwaypoint, GeoPoint& target) {
  if (taskwaypoint < 1 || !ValidTaskPointFast(taskwaypoint) ||
      !ValidTaskPointFast(taskwaypoint + 1)) {
    return false;  // last task point is not an AAT zone
  }

  const double zone_radius = GetAATZoneRadius(taskwaypoint);
  if (zone_radius <= 0.0) {
    return false;
  }

  // Reference level = remaining task distance of the neutral (bisector) target.
  // The placed target must stay on that iso-line (the "blue arc") so no task
  // distance is lost. Among all points of the iso-line that lie inside the zone
  // we pick the one minimizing
  //     distance(position -> target) + distance(target -> next target),
  // i.e. the shortest total path through the target (AAT rule: aim the point of
  // the optimal-distance contour which is best aligned with the route). This
  // fixes the side-approach case where the old "course ray" method used to pick
  // a point far along a grazing arc (near its middle) instead of the near side.
  const GeoPoint neutral = GetAATNeutralTarget(taskwaypoint);
  const double reference = AATThroughDistance(taskwaypoint, neutral);
  if (reference <= 0.0) {
    return false;
  }

  const GeoPoint next{Task[taskwaypoint + 1].AATTargetLat,
                      Task[taskwaypoint + 1].AATTargetLon};
  const double tol = std::max(2.0, reference * 0.0007);
  const double delta = std::max(120.0, zone_radius / 20.0);
  constexpr double two_pi = 2.0 * 3.14159265358979323846;
  const int max_steps =
      std::min(static_cast<int>(two_pi * zone_radius / delta) + 20, 250);

  bool found = false;
  double best_score = 0.0;
  GeoPoint best = neutral;

  auto score_of = [&](const GeoPoint& p) {
    return position.Distance(p) + p.Distance(next);
  };

  // Keep `p` as a candidate target if it lies on the iso-line and inside the zone.
  auto consider = [&](const GeoPoint& p) {
    if (!InTurnSector({p, 0}, taskwaypoint)) {
      return;
    }
    if (fabs(AATThroughDistance(taskwaypoint, p) - reference) > tol) {
      return;
    }
    const double score = score_of(p);
    if (!found || score < best_score) {
      found = true;
      best_score = score;
      best = p;
    }
  };

  // Walk the iso-line from `seed` in both tangential directions until it leaves
  // the zone, keeping the best (shortest path) point. `delta` is the arc step.
  auto trace_from = [&](const GeoPoint& seed) {
    if (!InTurnSector({seed, 0}, taskwaypoint)) {
      return;
    }
    if (fabs(AATThroughDistance(taskwaypoint, seed) - reference) > tol) {
      return;
    }
    double gE = 0.0;
    double gN = 0.0;
    AATThroughGradient(taskwaypoint, seed, gE, gN);
    double gn = sqrt(gE * gE + gN * gN);
    if (gn < 1e-9) {
      return;
    }
    // tangent (perpendicular to the gradient), as an east/north unit vector
    const double te = -gN / gn;
    const double tn = gE / gn;
    consider(seed);
    for (int dir = 0; dir < 2; ++dir) {
      const double sign = (dir == 0) ? 1.0 : -1.0;
      GeoPoint p = seed;
      double cte = te;
      double ctn = tn;
      for (int step = 0; step < max_steps; ++step) {
        const double heading =
            AngleLimit360(RAD_TO_DEG * atan2(sign * cte, sign * ctn));
        GeoPoint pn = AATReproject(taskwaypoint, p.Direct(heading, delta),
                                   reference, 2.0 * delta);
        if (!InTurnSector({pn, 0}, taskwaypoint)) {
          // refine the last in-zone point between p and pn
          double lo = 0.0;
          double hi = 1.0;
          GeoPoint pb = p;
          for (int k = 0; k < 16; ++k) {
            const double mid = (lo + hi) / 2.0;
            GeoPoint pm{p.latitude + (pn.latitude - p.latitude) * mid,
                        p.longitude + (pn.longitude - p.longitude) * mid};
            pm = AATReproject(taskwaypoint, pm, reference, 2.0 * delta);
            if (InTurnSector({pm, 0}, taskwaypoint)) {
              lo = mid;
              pb = pm;
            } else {
              hi = mid;
            }
          }
          consider(pb);
          break;
        }
        p = pn;
        consider(p);
        double ngE = 0.0;
        double ngN = 0.0;
        AATThroughGradient(taskwaypoint, p, ngE, ngN);
        gn = sqrt(ngE * ngE + ngN * ngN);
        if (gn > 1e-9) {
          cte = -ngN / gn;
          ctn = ngE / gn;
        }
      }
    }
  };

  // Seed from the neutral target (always on the iso-line) and from the iso-line
  // ends on the zone boundary, so every disconnected arc of the iso-line is
  // traced (the iso-line may be wider than the zone and split in several parts).
  trace_from(neutral);

  std::vector<GeoPoint> boundary_points;
  AATIsoLineBoundaryPoints(taskwaypoint, reference, boundary_points);
  for (const GeoPoint& seed : boundary_points) {
    trace_from(seed);
  }

  if (!found) {
    return false;  // no point of the iso-line lies inside the zone
  }
  target = best;
  return true;
}


bool UpdateAATTargetFromCourse(const GeoPoint& position, int taskwaypoint) {
  if (gTaskType != task_type_t::AAT) {
    return false;
  }
  if (taskwaypoint < 1 || !ValidTaskPointFast(taskwaypoint) ||
      !ValidTaskPointFast(taskwaypoint + 1)) {
    return false;
  }
  if (Task[taskwaypoint].AATTargetLocked) {
    return false;  // user set the target, don't move it
  }

  // Recomputing the iso-line target is comparatively expensive, and its result
  // only depends on the aircraft position (the search is over every bearing from
  // the aircraft, not on the course). So skip it while the aircraft has not moved
  // enough since the last computation; this keeps the per-cycle cost low on
  // embedded targets while the target itself stays steady.
  static GeoPoint cached_position{0., 0.};
  static int cached_waypoint = -1;
  static bool cache_valid = false;
  const double cache_move = std::max(75.0, GetAATZoneRadius(taskwaypoint) * 0.01);
  if (cache_valid && cached_waypoint == taskwaypoint &&
      cached_position.Distance(position) < cache_move) {
    return false;  // nothing changed : keep the current target
  }
  cached_position = position;
  cached_waypoint = taskwaypoint;
  cache_valid = true;

  GeoPoint target;
  if (!GetAATCourseTarget(position, taskwaypoint, target)) {
    return false;
  }

  const GeoPoint current{Task[taskwaypoint].AATTargetLat, Task[taskwaypoint].AATTargetLon};

  // don't move the target for nothing : avoid useless redraw and iso lines
  // calculation, and keep the target steady for the pilot
  const double min_move = std::max(100.0, GetAATZoneRadius(taskwaypoint) * 0.01);
  if (current.Distance(target) < min_move) {
    return false;
  }

  Task[taskwaypoint].AATTargetLat = target.latitude;
  Task[taskwaypoint].AATTargetLon = target.longitude;
  UpdateTargetAltitude(Task[taskwaypoint]);

  TargetModified = true;
  CalculateAATIsoLines();

  return true;
}

double DoubleLegDistance(int taskwaypoint,
                         double longitude,
                         double latitude) {

  if (taskwaypoint>0) {
    return DoubleDistance(Task[taskwaypoint-1].AATTargetLat,
			  Task[taskwaypoint-1].AATTargetLon,
			  latitude,
			  longitude,
			  Task[taskwaypoint+1].AATTargetLat,
			  Task[taskwaypoint+1].AATTargetLon);
  } else {
    double d1;
    DistanceBearing(latitude,
		    longitude,
		    Task[taskwaypoint+1].AATTargetLat,
		    Task[taskwaypoint+1].AATTargetLon,
		    &d1, nullptr);
    return d1;
  }

}


const WAYPOINT* TaskWayPoint(size_t idx) {
    if (ValidTaskPoint(idx)) {
        return &WayPointList[Task[idx].Index];
    }
    return nullptr;
}

void ReverseTask() {
	int lower=0;
	int upper = getFinalWaypoint();
	while(lower<upper) { //Swap in pairs starting from the sides of task array
		std::swap(Task[lower++],Task[upper--]);
	}
	ResetTask(false); // Reset the task without showing the message about task reset
	RefreshTask(); //Recalculate the task
	DoStatusMessage(MsgToken<1853>()); // LKTOKEN  _@M1853_ "TASK REVERSED"
}

int GetTaskBearing() {
  LockTaskData();
  AtScopeExit() {
    UnlockTaskData();
  };

  if (ValidTaskPointFast(ActiveTaskPoint)) {
    int index = Task[ActiveTaskPoint].Index;
    if (index>=0) {

      double value = UseAATTarget()
              ? CALCULATED_INFO.WaypointBearing
              : WayPointCalc[index].Bearing;

      return AngleLimit360(value);
    }
  }

  return 0;
}
