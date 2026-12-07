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
 * Find the part(s) of the ray (position, bearing) which are inside the zone of
 * task point `taskwaypoint`. Each connected part is returned as an
 * (entry, exit) pair of distances from `position` (in meter).
 *
 * Return false if the ray don't cross the zone at all.
 */
bool GetZoneRayCrossing(const GeoPoint& position, double bearing, int taskwaypoint,
                        std::vector<std::pair<double, double>>& intervals) {

  intervals.clear();

  const GeoPoint center = GetTurnpointPosition(taskwaypoint);
  const double radius = GetAATZoneRadius(taskwaypoint);
  if (radius <= 0.0) {
    return false;
  }

  // Conservative bounds of the ray/zone intersection, valid on the sphere : the
  // zone is included in the circle of `radius` around the turnpoint, so a point
  // of the ray at `t` meter from `position` can only be inside the zone when
  //   |t - center_distance| < radius      (triangle inequality)
  // Using this geographic bound (instead of a planar cross-track distance)
  // can't reject a valid crossing, the real membership is then verified with
  // InTurnSector() for every sample.
  const double center_distance = position.Distance(center);
  const double scan_start = std::max(0.0, center_distance - radius);
  const double scan_end = center_distance + radius;
  const double scan_length = scan_end - scan_start;

  auto in_zone = [&](double distance) {
    return InTurnSector({position.Direct(bearing, distance), 0}, taskwaypoint);
  };

  // Sampling step : the zone bounding circle span at most 2*radius along the
  // ray. For a sector, the bearing from the turnpoint change fastest near the
  // circle border, so a step based on the sector opening keep a thin sector
  // from slipping between two samples.
  double step = scan_length / 32.0;
  if (Task[taskwaypoint].AATType == sector_type_t::SECTOR) {
    const double opening = AngleLimit360(Task[taskwaypoint].AATFinishRadial -
                                         Task[taskwaypoint].AATStartRadial);
    if (opening > 0.0 && opening < 360.0) {
      const double sector_step =
          std::max(radius * opening * DEG_TO_RAD / 2.0, radius / 64.0);
      step = std::min(step, sector_step);
    }
  }
  int samples = static_cast<int>(scan_length / step) + 1;
  samples = std::clamp(samples, 32, 2048);
  step = scan_length / samples;

  // refine a boundary (5 meter accuracy), `outside` must be outside the zone
  // and `inside` inside it.
  auto boundary = [&](double outside, double inside) {
    for (int i = 0; i < 24 && fabs(inside - outside) > 5.0; ++i) {
      const double middle = (outside + inside) / 2.0;
      if (in_zone(middle)) {
        inside = middle;
      } else {
        outside = middle;
      }
    }
    return inside;
  };

  // scan the ray, splitting it into connected in-zone intervals
  bool inside_prev = false;
  double run_start = 0.0;
  for (int i = 0; i <= samples; ++i) {
    const double distance = scan_start + step * i;
    const bool inside = in_zone(distance);

    if (inside && !inside_prev) {
      // entering the zone : refine the entry between the previous (outside)
      // sample and this one. At the scan start there is no previous sample.
      run_start = (i == 0) ? scan_start
                           : boundary(scan_start + step * (i - 1), distance);
    } else if (!inside && inside_prev) {
      // leaving the zone : refine the exit between this (outside) sample and
      // the previous one, then close the interval.
      intervals.emplace_back(run_start,
                             boundary(distance, scan_start + step * (i - 1)));
    }
    inside_prev = inside;
  }

  if (inside_prev) {
    // the last sample is still inside : close the interval at the scan end
    intervals.emplace_back(run_start,
                           boundary(scan_end + step, scan_start + step * samples));
  }

  return !intervals.empty();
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

  const TASK_POINT& tp = Task[taskwaypoint];

  // course of the aircraft : from previous target through current position,
  // with the user radial offset (same convention as in sector optimization)
  double qdist;
  double course_bearing;
  DistanceBearing(Task[taskwaypoint - 1].AATTargetLat,
                  Task[taskwaypoint - 1].AATTargetLon,
                  position.latitude, position.longitude,
                  &qdist, &course_bearing);
  course_bearing = AngleLimit360(course_bearing + tp.AATTargetOffsetRadial);

  std::vector<std::pair<double, double>> intervals;
  if (!GetZoneRayCrossing(position, course_bearing, taskwaypoint, intervals) ||
      intervals.empty()) {
    return false;  // current course don't cross the sector, keep neutral target
  }

  // remaining task distance through a point of the sector
  auto leg_distance = [&](double distance) {
    const GeoPoint point = position.Direct(course_bearing, distance);
    return DoubleLegDistance(taskwaypoint, point.longitude, point.latitude);
  };

  // keep the same remaining task distance as the neutral target, so the glider
  // don't have to fly a dogleg to reach a target which is off his course.
  const GeoPoint neutral = GetAATNeutralTarget(taskwaypoint);
  const double reference = DoubleLegDistance(taskwaypoint, neutral.longitude, neutral.latitude);

  // The ray may cross the zone in more than one connected part (non convex
  // sector) : search a target inside each part separately, so a point of the
  // gap between two parts is never evaluated nor selected. The remaining task
  // distance is not necessarily monotonic along the ray either (DoubleDistance
  // may decrease or have a local extremum), so look for a pair of points
  // bracketing the reference distance instead of assuming monotonic growth.
  bool found = false;
  double best_distance = 0.0;
  double best_error = 0.0;

  for (const auto& interval : intervals) {
    const double enter = interval.first;
    const double exit = interval.second;
    if (exit <= enter) {
      continue;
    }

    constexpr int samples = 16;
    const double step = (exit - enter) / samples;

    std::array<double, samples + 1> leg_distances;
    for (int i = 0; i <= samples; ++i) {
      leg_distances[i] = leg_distance(enter + step * i);
    }

    // find the first pair of consecutive samples which bracket the reference
    int bracket = -1;
    for (int i = 0; i < samples; ++i) {
      if ((leg_distances[i] < reference) != (leg_distances[i + 1] < reference)) {
        bracket = i;
        break;
      }
    }

    double distance;
    if (bracket >= 0) {
      // refine the crossing (5 meter accuracy), staying on the side which is
      // not longer than the reference ("no dogleg" side).
      double short_d = enter + step * bracket;
      double long_d = short_d + step;
      if (leg_distances[bracket] >= reference) {
        // the first point of the pair is on the long side
        long_d = short_d;
        short_d = enter + step * (bracket + 1);
      }
      for (int i = 0; i < 24 && fabs(long_d - short_d) > 5.0; ++i) {
        const double middle = (short_d + long_d) / 2.0;
        if (leg_distance(middle) <= reference) {
          short_d = middle;
        } else {
          long_d = middle;
        }
      }
      distance = short_d;
    } else {
      // the reference distance is not attainable in this interval : keep the
      // sample closest to it (an interval boundary for a monotonic profile).
      distance = enter;
      double best = fabs(leg_distances[0] - reference);
      for (int i = 1; i <= samples; ++i) {
        const double error = fabs(leg_distances[i] - reference);
        if (error < best) {
          best = error;
          distance = enter + step * i;
        }
      }
    }

    // keep the candidate closest to the reference over all intervals
    const double error = fabs(leg_distance(distance) - reference);
    if (!found || error < best_error) {
      found = true;
      best_error = error;
      best_distance = distance;
    }
  }

  if (!found) {
    return false;  // no valid course target : keep the neutral target
  }

  target = position.Direct(course_bearing, best_distance);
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
