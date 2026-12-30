/*
LK8000 Tactical Flight Computer - WWW.LK8000.IT
Released under GNU/GPL License v.2 or later
See CREDITS.TXT file for authors and copyrights

$Id$
*/

#include "externs.h"
#include "LKInterface.h"
#include "AATDistance.h"
#include "DoInits.h"
#include "RGB.h"
#include "TaskColors.h"
#include "Asset.hpp"
#include "LKObjects.h"
#include "utils/2dpclip.h"
#include "ScreenProjection.h"
#include "NavFunctions.h"
#include "Task/TaskRendererCircle.h"
#include "Task/TaskRendererSector.h"
#include "Task/TaskRendererDae.h"
#include "Task/TaskRendererLine.h"
#include "Task/TaskRendererMgr.h"
#include "ScreenGeometry.h"
#include "LKObjects.h"
#include "DrawFAIOpti.h"
#include "../Calc/Task/task_zone.h"
#include "Library/PolygonTransform.h"

namespace {

/**
 * Visual priority of a task point, used to color the zone outline and the task
 * leg (track line) of each turnpoint : only the active turnpoint and the next
 * one are highlighted, already passed turnpoints are grey, the others are
 * muted, so that a task with many turnpoints in a small area stays readable.
 * Colors are the RGB_TASKCOLOR_* constants (RGB.h).
 */
enum class task_visual_priority {
  PASSED,        // turnpoint already passed (index < ActiveTaskPoint)
  START_FINISH,  // start or finish gate
  TARGET,        // active task point (the one we fly to)
  NEXT,          // task point after the active one
  SUBSEQUENT,    // far ahead
};

/**
 * e-ink / greyscale screens (Kobo, greyscale Android e-ink devices) keep the
 * original task display : single color, original drawing order. Only color
 * screens (color e-ink included) use the visual priority colors.
 */
bool UseTaskPriorityColors() {
  return !IsDithered() || IsEinkColored();
}

/**
 * true for the start gate (task point 0) and the finish gate (last valid task
 * point). Must be called with CritSec_TaskData locked.
 */
bool IsTaskGate(int tp_index) {
  return (tp_index == 0) || !ValidTaskPointFast(tp_index + 1);
}

/**
 * Must be called with CritSec_TaskData locked (reads Task[] and ActiveTaskPoint).
 */
task_visual_priority GetTaskPointPriority(int tp_index) {
  // the active turnpoint and the next one are highlighted, even when they are
  // the start or the finish gate
  if (tp_index == ActiveTaskPoint) {
    return task_visual_priority::TARGET;
  }
  if (tp_index == ActiveTaskPoint + 1) {
    return task_visual_priority::NEXT;
  }
  // start gate and finish gate (last valid task point) keep their own color
  if (IsTaskGate(tp_index)) {
    return task_visual_priority::START_FINISH;
  }
  // already passed turnpoint : grey (a gate is never "passed", see above)
  if (tp_index < ActiveTaskPoint) {
    return task_visual_priority::PASSED;
  }
  return task_visual_priority::SUBSEQUENT;
}

LKColor GetTaskPriorityColor(task_visual_priority priority) {
  switch (priority) {
    case task_visual_priority::PASSED:
      return RGB_TASKCOLOR_PASSED;
    case task_visual_priority::START_FINISH:
      return RGB_TASKCOLOR_START_FINISH;
    case task_visual_priority::TARGET:
      return RGB_TASKCOLOR_TARGET;
    case task_visual_priority::NEXT:
      return RGB_TASKCOLOR_NEXT;
    case task_visual_priority::SUBSEQUENT:
      break;
  }
  return RGB_TASKCOLOR_SUBSEQUENT;
}

/**
 * Color of the zone outline of a turnpoint (not a start / finish gate : gates
 * are always red, see DrawTaskGate). e-ink / greyscale screens keep the
 * original single task color.
 * Must be called with CritSec_TaskData locked.
 */
LKColor GetTaskZoneColor(int tp_index) {
  if (!UseTaskPriorityColors()) {
    return RGB_TASKLINECOL;
  }
  return GetTaskPriorityColor(GetTaskPointPriority(tp_index));
}

} // namespace

/**
 * Color of the leg (track line) leading to task point tp_index and of its arrow :
 *   - active turnpoint  -> RGB_TASKCOLOR_TARGET (magenta)
 *   - next turnpoint    -> RGB_TASKCOLOR_NEXT (light green), except a
 *     start / finish gate : RGB_TASKCOLOR_START_FINISH (red), so the leg to the
 *     finish is red only when the finish is the next point
 *   - passed turnpoint  -> RGB_TASKCOLOR_PASSED (grey)
 *   - everything else   -> RGB_TASKCOLOR_SUBSEQUENT (muted, finish gate included)
 * e-ink / greyscale screens keep the original single task color.
 * Must be called with CritSec_TaskData locked.
 */
LKColor GetTaskLegColor(int tp_index) {
  if (!UseTaskPriorityColors()) {
    return RGB_TASKLINECOL;
  }
  const task_visual_priority priority = GetTaskPointPriority(tp_index);
  if (priority == task_visual_priority::TARGET) {
    return RGB_TASKCOLOR_TARGET;
  }
  if (priority == task_visual_priority::NEXT) {
    return IsTaskGate(tp_index) ? RGB_TASKCOLOR_START_FINISH : RGB_TASKCOLOR_NEXT;
  }
  if (priority == task_visual_priority::PASSED) {
    return RGB_TASKCOLOR_PASSED;
  }
  return RGB_TASKCOLOR_SUBSEQUENT;
}

namespace {

/**
 * Color of a start / finish gate (gate core, start gate line, "fully red"
 * highlighted gate). e-ink / greyscale : original red.
 */
LKColor GetTaskGateColor() {
  return UseTaskPriorityColors() ? RGB_TASKCOLOR_START_FINISH : RGB_RED;
}

/**
 * Color of the thin dashed task line leading to task point tp_index : the AAT
 * planned route through the turnpoint centers and the line from the aircraft
 * to the active turnpoint center. These thin lines are not part of the "visual
 * priority" highlighting : they keep the original task color (RGB_TASKLINECOL,
 * dark green), only the legs of already passed turnpoints are grey
 * (RGB_TASKCOLOR_PASSED). Never magenta / light green / red, so that they do
 * not compete with the highlighted turnpoint zones and legs.
 * e-ink / greyscale screens keep the original single task color.
 * Must be called with CritSec_TaskData locked.
 */
LKColor GetTaskThinLegColor(int tp_index) {
  if (UseTaskPriorityColors() &&
      (GetTaskPointPriority(tp_index) == task_visual_priority::PASSED)) {
    return RGB_TASKCOLOR_PASSED;
  }
  return RGB_TASKLINECOL;
}

/**
 * Color of the "route" leg drawn from turnpoint to turnpoint (through the
 * turnpoint centers, or through the AAT targets when the task is optimized) :
 * same as GetTaskLegColor(), except the leg leading to the active turnpoint :
 * it keeps the original task color (RGB_TASKLINECOL) and is never magenta. The
 * track to the active turnpoint is already drawn as a solid magenta line from
 * the aircraft (DrawBearing), and with dash lines this leg is not drawn at all
 * ('StartTaskPoint' filter) : only the NO_DASH_LINES (GLES / Android) build
 * draws the whole route as solid lines.
 * e-ink / greyscale screens keep the original single task color.
 * Must be called with CritSec_TaskData locked.
 */
LKColor GetTaskRouteLegColor(int tp_index) {
  if (UseTaskPriorityColors() &&
      (GetTaskPointPriority(tp_index) == task_visual_priority::TARGET)) {
    return RGB_TASKLINECOL;
  }
  return GetTaskLegColor(tp_index);
}

void DrawTaskPicto(int tp_index, const task::circle_data& data, LKSurface& Surface, const RECT& rc) {
  int center_x = (rc.right - rc.left) / 2;
  int center_y = (rc.bottom - rc.top) / 2;
  int width = std::min(center_x - 2, center_y - 2);
  Surface.DrawCircle(center_x, center_y, width - 2, true);
}

void DrawTaskPicto(int tp_index, const task::sector_data& data, LKSurface& Surface, const RECT& rc) {
  int center_x = (rc.right - rc.left) / 2;
  int center_y = (rc.bottom - rc.top) / 2;
  int width = std::min(center_x - 2, center_y - 2);

  Surface.Segment(
    center_x,
    center_y, width, rc,
    data.start_radial,
    data.end_radial);
}

void DrawTaskPicto(int tp_index, const task::dae_data& data, LKSurface& Surface, const RECT& rc) {
  int center_x = (rc.right - rc.left) / 2;
  int center_y = (rc.bottom - rc.top) / 2;
  int width = std::min(center_x - 2, center_y - 2);

  Surface.Segment(center_x, center_y, width / 8, rc, data.bisector + 45, data.bisector - 45);
  Surface.Segment(center_x, center_y, width, rc, data.bisector - 45, data.bisector + 45);
}

double GetLineBearing(int tp_index, const task::line_data& data, bool finish) {
  if (tp_index == 0) {
    return data.outbound;
  } else if (finish) {
    return data.inbound;
  } else {
    return data.bisector;
  }
}

std::array<RasterPoint, 4> GetLineTrack(int tp_index, const task::line_data& data, PixelScalar width, bool finish) {
  if (finish) {
    return {{{-width / 2, -width / 5}, {0, 0}, {-width / 2, width / 5}, {-width / 2, -width / 5}}};
  } else {
    return {{{0, -width / 5}, {width / 2, 0}, {0, width / 5}, {0, -width / 5}}};
  }
}

void DrawTaskPicto(int tp_index, const task::line_data& data, LKSurface& Surface, const RECT& rc) {
  int center_x = (rc.right - rc.left) / 2;
  int center_y = (rc.bottom - rc.top) / 2;
  int width = std::min(center_x - 2, center_y - 2);

  bool finish = !ValidTaskPointFast(tp_index + 1);
  double LineBrg = GetLineBearing(tp_index, data, finish) - 90;

  RasterPoint startfinishline[2] = {{0, -width}, {0, width}};

  protateshift(startfinishline[0], LineBrg, center_x, center_y);
  protateshift(startfinishline[1], LineBrg, center_x, center_y);
  Surface.Polyline(startfinishline, 2);
  if ((tp_index == 0) || (finish)) {
    auto track = GetLineTrack(tp_index, data, width, finish);
    for (auto& pt : track) {
      protateshift(pt, LineBrg, center_x, center_y);
    }
    Surface.Polygon(track);
  }
}

struct DrawTaskPicto_t {
  using result_type = void;

  template <sector_type_t type, task_type_t task_type>
  static void invoke(int tp_index, LKSurface& Surface, const RECT& rc) {
    DrawTaskPicto(tp_index, task::zone_data<type, task_type>::get(tp_index), Surface, rc);
  }
};

void ScreenClosestPoint(const POINT& p1, const POINT& p2, const POINT& p3, POINT* p4, int offset) {
  int v12x = p2.x - p1.x;
  int v12y = p2.y - p1.y;
  int v13x = p3.x - p1.x;
  int v13y = p3.y - p1.y;

  int mag12 = isqrt4(v12x * v12x + v12y * v12y);
  if (mag12 > 1) {
    // projection of v13 along v12 = v12.v13/|v12|
    int proj = (v12x * v13x + v12y * v13y) / mag12;
    // fractional distance
    if (offset > 0) {
      if (offset * 2 < mag12) {
        proj = std::clamp(proj + offset, offset, mag12 - offset);
      } else {
        proj = mag12 / 2;
      }
    }
    double f = std::clamp(static_cast<double>(proj) / mag12, 0.0, 1.0);

    // location of 'closest' point
    p4->x = iround(v12x * f) + p1.x;
    p4->y = iround(v12y * f) + p1.y;
  } else {
    p4->x = p1.x;
    p4->y = p1.y;
  }
}

short TasklineSize() {
  switch (ScreenSize) {
    case ss480x272:
    case ss272x480:
    case ss320x240:
    case ss240x320:
      return NIBLSCALE(4);
    default:
      return NIBLSCALE(3);
  }
}

} // namespace


//
// THIS FUNCTION IS THREAD SAFE, but not using optimized clipping
//
void MapWindow::DrawTaskPicto(LKSurface& Surface,int TaskIdx, const RECT& rc) {
  const auto oldbrush = Surface.SelectObject(UseAATTarget()
                                            ? LKBrush_LightGrey
                                            : LKBrush_Hollow);
  const auto oldpen = Surface.SelectObject(hpStartFinishThin);

  WithLock(CritSec_TaskData, [&]() {
    task::invoke_for_task_point<DrawTaskPicto_t>(TaskIdx, Surface, rc);
  });

  Surface.SelectObject(oldpen);
  Surface.SelectObject(oldbrush);
}

void MapWindow::DrawTask(LKSurface& Surface, const RECT& rc, const ScreenProjection& _Proj,
                         const POINT& Orig_Aircraft) {
#ifdef HAVE_GLES
  using ScreenPoint = FloatPoint;
#else
  using ScreenPoint = RasterPoint;
#endif

  const GeoToScreen<ScreenPoint> ToScreen(_Proj);

  LKColor origcolor = Surface.SetTextColor(RGB_WHITE);

  short size_tasklines = TasklineSize();

  const std::lock_guard lock(CritSec_TaskData);

  if (WayPointList.empty()) {
    return;
  }

  /**
   * Drawing Task :
   *   - Draw Task Sector Except Start Point
   *        (draw finish sector only after validate the first waypoint or if task is with only 2 tps)
   *        + Start Turnpoint only if Active Turnpoint is First (or second)
   *        zones and legs are colored by visual priority of the turnpoint order :
   *        turnpoint zone = RGB_TASKCOLOR_TARGET (active), RGB_TASKCOLOR_NEXT
   *        (next), RGB_TASKCOLOR_PASSED (passed, grey), RGB_TASKCOLOR_SUBSEQUENT
   *        (far ahead) ; start / finish gate zones are always RED ("fully red"
   *        when the gate is the active turnpoint, light green outline with a red
   *        core when it is the next turnpoint, else thick task color outline +
   *        thin red core) ; a leg and its arrow take the color of its
   *        destination turnpoint, except the leg to a gate : red only when the
   *        gate is the next turnpoint, muted (or grey when passed) otherwise.
   *        Zones / legs are drawn from the lowest to the highest priority (see
   *        tp_draw_order) ; on e-ink / greyscale screens one color and the
   *        original order.
   *   - AAT Task only : Draw Isoline of Active Turnpoint
   *   - Build Polyline connecting all turn point center
   *   - Build Line from current position to Active TurnPoint
   *   - if(AAT or optimized) {
   *          - Draw Thin Dash Polyline using polyline
   *          - Draw Thin Dash line form current position to Active Turn point
   *          - replace Polyline by another one Connecting All AAT Target point
   *      }
   *   - Draw Multicolor DashLine using Polyline
   *   - Draw Arrow along multicolor DashLine
   */

  const auto oldpen = Surface.SelectObject(hpStartFinishThin);
  const auto oldbrush = Surface.SelectObject(LKBrush_Hollow);

  // Task zones (cylinders/sectors) and legs (tracks) are colored by the visual
  // priority of the turnpoint order : colors are the RGB_TASKCOLOR_* constants
  // in RGB.h. One pen per priority, created once per frame like the other pens
  // of this function. On e-ink / greyscale screens the original single color
  // display is kept (see UseTaskPriorityColors()).
  LKPen penStartFinish(PEN_SOLID, NIBLSCALE(1), GetTaskGateColor());     // thin red core inside thick gate outline
  LKPen penGateHighlight(PEN_SOLID, NIBLSCALE(4), GetTaskGateColor());  // fully red gate : active turnpoint
  LKPen penGateNext(PEN_SOLID, NIBLSCALE(4), RGB_TASKCOLOR_NEXT);       // light green gate outline : next turnpoint
  LKPen penTarget(PEN_SOLID, NIBLSCALE(2), RGB_TASKCOLOR_TARGET);
  LKPen penNext(PEN_SOLID, NIBLSCALE(2), RGB_TASKCOLOR_NEXT);
  LKPen penPassed(PEN_SOLID, NIBLSCALE(2), RGB_TASKCOLOR_PASSED);
  LKPen penSubsequent(PEN_SOLID, NIBLSCALE(2), RGB_TASKCOLOR_SUBSEQUENT);

  // select the pen outlining a turnpoint zone of the given visual priority
  const auto SelectZonePen = [&](task_visual_priority priority) {
    if (!UseTaskPriorityColors()) {
      Surface.SelectObject(hpStartFinishThin);  // e-ink : one color for all zones, like before
    } else if (priority == task_visual_priority::TARGET) {
      Surface.SelectObject(penTarget);
    } else if (priority == task_visual_priority::NEXT) {
      Surface.SelectObject(penNext);
    } else if (priority == task_visual_priority::PASSED) {
      Surface.SelectObject(penPassed);
    } else {
      Surface.SelectObject(penSubsequent);
    }
  };

  // draw a start / finish gate :
  //   - active turnpoint  -> "fully red" (thick red outline, no task color outline)
  //   - next turnpoint    -> light green outline + red core in the middle
  //   - otherwise (and on e-ink / greyscale) -> classic gate look : thick task
  //     color outline + thin red core
  const auto DrawTaskGate = [&](const TaskRenderer* pItem, task_visual_priority priority) {
    if (UseTaskPriorityColors() && (priority == task_visual_priority::TARGET)) {
      Surface.SelectObject(penGateHighlight);
      pItem->Draw(Surface, rc, false);
      return;
    }
    if (UseTaskPriorityColors() && (priority == task_visual_priority::NEXT)) {
      Surface.SelectObject(penGateNext);
      pItem->Draw(Surface, rc, false);
    } else {
      Surface.SelectObject(hpStartFinishThick);
      pItem->Draw(Surface, rc, false);
    }

    Surface.SelectObject(penStartFinish);
    pItem->Draw(Surface, rc, false);
  };

  // draw the zone (cylinder / sector / DAe / line) of task point i (i > 0)
  const auto DrawTaskZone = [&](unsigned i) {
    const TaskRenderer* pItem = gTaskSectorRenderer.GetRenderer(i);
    if (!pItem) {
      return;
    }
    const task_visual_priority priority = GetTaskPointPriority(i);
    if (IsTaskGate(i)) {  // final waypoint (the start gate is drawn by DrawTaskStartGate)
      if (ActiveTaskPoint > 1 || !ValidTaskPoint(2)) {
        // only draw finish line when past the first
        // waypoint. FIXED 110307: or if task is with only 2 tps
        DrawTaskGate(pItem, priority);
      }
      return;
    }
    if (SectorType == sector_type_t::LINE && (gTaskType != task_type_t::AAT) &&
        ISGAAIRCRAFT) {  // this Type exist only if not AAT task
      double rotation = AngleLimit360(Task[i].Bisector - DisplayAngle);
      const int length =
          IBLSCALE(14);  // Make intermediate WP lines always of the same size independent by zoom level

      const auto& wpt = WayPointList[Task[i].Index];

      const ScreenPoint Center = ToScreen(wpt.Latitude, wpt.Longitude);
      const ScreenPoint Start = {static_cast<ScreenPoint::scalar_type>(Center.x + (length * fastsine(rotation))),
                                 static_cast<ScreenPoint::scalar_type>(Center.y - (length * fastcosine(rotation)))};
      rotation = Reciprocal(rotation);
      const ScreenPoint End = {static_cast<ScreenPoint::scalar_type>(Center.x + (length * fastsine(rotation))),
                               static_cast<ScreenPoint::scalar_type>(Center.y - (length * fastcosine(rotation)))};
      Surface.DrawLine(PEN_SOLID, IBLSCALE(3), Start, End, GetTaskZoneColor(i), rc);
      return;
    }
    // zone outline color : visual priority of this turnpoint (RGB.h)
    SelectZonePen(priority);
    pItem->Draw(Surface, rc, false);
  };

  // draw the start turnpoint (and all alternate start points) : only when the
  // active turnpoint is the start or the one just after it
  const auto DrawTaskStartGate = [&]() {
    if ((ActiveTaskPoint < 2) && ValidTaskPoint(0) && ValidTaskPoint(1)) {
      const TaskRenderer* pItem = gTaskSectorRenderer.GetRenderer(0);
      assert(pItem);
      if (pItem) {
        if (StartLine == sector_type_t::SGP_START && gTaskType == task_type_t::GP) {
          double rotation = AngleLimit360(Task[0].OutBound - DisplayAngle + 90);
          const int length =
              IBLSCALE(500);  // Make intermediate WP lines always of the same size independent by zoom level

          const auto& wpt = WayPointList[Task[0].Index];

          const ScreenPoint Center = ToScreen(wpt.Latitude, wpt.Longitude);
          const ScreenPoint Start = {static_cast<ScreenPoint::scalar_type>(Center.x + (length * fastsine(rotation))),
                                     static_cast<ScreenPoint::scalar_type>(Center.y - (length * fastcosine(rotation)))};
          rotation = Reciprocal(rotation);
          const ScreenPoint End = {static_cast<ScreenPoint::scalar_type>(Center.x + (length * fastsine(rotation))),
                                   static_cast<ScreenPoint::scalar_type>(Center.y - (length * fastcosine(rotation)))};

          Surface.DrawLine(PEN_SOLID, IBLSCALE(1), Start, End, GetTaskGateColor(), rc);
        }

        DrawTaskGate(pItem, GetTaskPointPriority(0));
      }

      if (EnableMultipleStartPoints()) {
        for (int i = 0; i < MAXSTARTPOINTS; i++) {
          if (StartPoints[i].Active && ValidWayPoint(StartPoints[i].Index)) {
            const TaskRenderer* pItem = gStartSectorRenderer.GetRenderer(i);
            assert(pItem);
            if (pItem) {
              DrawTaskGate(pItem, GetTaskPointPriority(0));
            }
          }
        }
      }
    }
  };

  // Task point drawing order.
  //   - color screens : from the lowest to the highest visual priority
  //     (PASSED -> SUBSEQUENT -> START_FINISH -> NEXT -> TARGET), so that a
  //     highlighted zone or leg (track) is drawn last and is never hidden by
  //     another one drawn at the same place : in a small task, turnpoints and
  //     start / finish gates are often very close or identical.
  //   - e-ink / greyscale screens : original order (task point index, start
  //     gate last) and a single color for everything.
  std::vector<unsigned> tp_draw_order;
  tp_draw_order.reserve(std::size(Task));
  if (UseTaskPriorityColors()) {
    static constexpr task_visual_priority kPriorityOrder[] = {
        task_visual_priority::PASSED,
        task_visual_priority::SUBSEQUENT,
        task_visual_priority::START_FINISH,
        task_visual_priority::NEXT,
        task_visual_priority::TARGET,
    };
    for (task_visual_priority priority : kPriorityOrder) {
      for (unsigned i = 0; ValidTaskPointFast(i); i++) {
        if (GetTaskPointPriority(i) == priority) {
          tp_draw_order.push_back(i);
        }
      }
    }
  } else {
    for (unsigned i = 1; ValidTaskPointFast(i); i++) {
      tp_draw_order.push_back(i);
    }
    if (ValidTaskPointFast(0)) {
      tp_draw_order.push_back(0);
    }
  }

  // Draw All Task Sector (zones), start gate included
  for (unsigned i : tp_draw_order) {
    if (i == 0) {
      DrawTaskStartGate();
    } else {
      DrawTaskZone(i);
    }
  }

  // Draw Iso Line
  if (gTaskType == task_type_t::AAT) {
    // ELSE HERE IS *** AAT ***
    // JMW added iso lines

    // JMW 20080616 flash arc line if very close to target
    static bool flip = false;
    if (DerivedDrawInfo.WaypointDistance < AATCloseDistance() * 2.0) {
      flip = !flip;
    } else {
      flip = true;
    }

    if (flip) {
      constexpr LKColor color(0, 0, 255);
      if (ValidTaskPoint(ActiveTaskPoint)) {
        const TASKSTATS_POINT& StatPt = TaskStats[ActiveTaskPoint];
        for (int j = 0; j < MAXISOLINES - 1; j++) {
          if (StatPt.IsoLine_valid[j] && StatPt.IsoLine_valid[j + 1]) {
            Surface.DrawLine(PEN_SOLID, IBLSCALE(2), StatPt.IsoLine_Screen[j], StatPt.IsoLine_Screen[j + 1], color, rc);
          }
        }
      }
      if ((mode.Is(Mode::MODE_TARGET_PAN) && ValidTaskPoint(TargetPanIndex))) {
        const TASKSTATS_POINT& StatPt = TaskStats[TargetPanIndex];
        for (int j = 0; j < MAXISOLINES - 1; j++) {
          if (StatPt.IsoLine_valid[j] && StatPt.IsoLine_valid[j + 1]) {
            Surface.DrawLine(PEN_SOLID, IBLSCALE(2), StatPt.IsoLine_Screen[j], StatPt.IsoLine_Screen[j + 1], color, rc);
          }
        }
      }
    }
  }

  // Build Polyline connecting Center
  using polyline_t = std::vector<ScreenPoint>;
  using line_t = std::array<ScreenPoint, 2>;

  polyline_t task_polyline;  // make it static for save memory Alloc/Free ( don't forget to clear in this case )

  for (unsigned i = 0; ValidTaskPointFast(i); ++i) {
    const WAYPOINT& wpt = WayPointList[Task[i].Index];
    task_polyline.push_back(ToScreen(wpt.Latitude, wpt.Longitude));
  }

  if (UseAATTarget()) {
    // planned AAT route (through task point centers) : one dashed leg at a time,
    // thin line keeps the original task color, grey for already passed legs (see
    // GetTaskThinLegColor()) and drawn in the same order as the zones
    for (unsigned dest : tp_draw_order) {
      if ((dest == 0) || (dest >= task_polyline.size())) {  // no leg leads to the start gate
        continue;
      }
      const line_t leg = {task_polyline[dest - 1], task_polyline[dest]};
      const LKColor legcolor = GetTaskThinLegColor(dest);
#ifdef NO_DASH_LINES
      LKPen ThinPen(PEN_SOLID, ScreenThinSize, legcolor);
      Surface.SelectObject(ThinPen);
      Surface.Polyline(leg.data(), leg.size(), rc);
#else
      Surface.DrawDashPoly(NIBLSCALE(1), legcolor, leg.data(), leg.size(), rc);
#endif
    }

    if (static_cast<size_t>(ActiveTaskPoint) < task_polyline.size()) {
      // Draw DashLine From current position to Active TurnPoint center
      const line_t to_next_center = {
          {(ToScreen(DrawInfo.Latitude, DrawInfo.Longitude)), (task_polyline[ActiveTaskPoint])}};
      // thin line : original task color, never the highlight color of the
      // active turnpoint (see GetTaskThinLegColor())
      const LKColor to_next_color = GetTaskThinLegColor(ActiveTaskPoint);

#ifdef NO_DASH_LINES
      LKPen ThinPen(PEN_SOLID, ScreenThinSize, to_next_color);
      Surface.SelectObject(ThinPen);
      Surface.Polyline(to_next_center.data(), to_next_center.size(), rc);
#else
      Surface.DrawDashPoly(NIBLSCALE(1), to_next_color, to_next_center.data(), to_next_center.size(), rc);
#endif
    }

    // replace Polyline by another one Connecting All AAT Target point
    task_polyline.clear();
    for (unsigned i = 0; ValidTaskPointFast(i); ++i) {
      const TASK_POINT& tpt = Task[i];
      task_polyline.push_back(ToScreen(tpt.AATTargetLat, tpt.AATTargetLon));
    }
  }

  if (!task_polyline.empty()) {
    const int StartTaskPoint = ISGAAIRCRAFT ? 0 : ActiveTaskPoint;
    // legs (track lines) and arrows : same drawing order as the zones, so that
    // the highlighted leg is never hidden by a muted one crossing it
    for (unsigned dest : tp_draw_order) {
      if ((dest == 0) || (dest >= task_polyline.size())) {
        continue;
      }
      const int i = static_cast<int>(dest) - 1;  // leg i -> i + 1, destination dest
#ifdef NO_DASH_LINES
      /**
       * This is faster way to draw Task (leg) polyline
       *  instead for have same look of V6.0 we use slow "DrawMulticolorDashLine"
       * TODO : use OpenGL Textured Line instead.
       * Drawn here, in the same priority pass as the arrow of this very leg, so
       * that an arrow of a lower priority leg can never cover a higher priority
       * leg. Every leg line is drawn (no StartTaskPoint filter, like before),
       * the arrow keeps its own visibility filters below.
       * The leg leading to the active turnpoint keeps the original task color
       * (see GetTaskRouteLegColor()) : it is never magenta.
       */
      {
        const line_t leg = {task_polyline[i], task_polyline[i + 1]};
        LKPen TaskPen(PEN_SOLID, size_tasklines, GetTaskRouteLegColor(dest));
        Surface.SelectObject(TaskPen);
        Surface.Polyline(leg.data(), leg.size(), rc);
      }
#endif
      if (i < StartTaskPoint) {
        continue;
      }
      ScreenPoint sct1 = task_polyline[i];
      ScreenPoint sct2 = task_polyline[i + 1];

      if (LKGeom::ClipLine(rc, sct1, sct2)) {
        const RasterPoint Pt1(sct1.x, sct1.y);
        const RasterPoint Pt2(sct2.x, sct2.y);

        // leg color : visual priority of the destination turnpoint (RGB.h),
        // the leg (and arrow) to the finish is red only when the finish is the
        // next turnpoint, muted otherwise (see GetTaskLegColor()) ; the leg to
        // the active turnpoint keeps the original task color, never magenta
        // (see GetTaskRouteLegColor())
        const LKColor legcolor = GetTaskRouteLegColor(dest);

#ifndef NO_DASH_LINES
        // TODO : remove after implement OpenGL Textured Line
        DrawMulticolorDashLine(Surface, size_tasklines, Pt1, Pt2, legcolor, RGB_BLACK, rc);
#endif
        // Draw small arrow along task direction
        if (!ISGAAIRCRAFT || ((i + 1) != ActiveTaskPoint)) {  // ... for GA draw the arrow only after next WP
          RasterPoint p_p;
          RasterPoint Arrow[] = {{8, 0}, {-2, -5}, {0, 0}, {-2, 5}, {8, 0}};

          const ScreenPoint Vect = sct2 - sct1;
          const double angle = atan2(Vect.y, Vect.x) * RAD_TO_DEG;

          ScreenClosestPoint(Pt1, Pt2, Orig_Aircraft, &p_p, NIBLSCALE(25));
          PolygonTransform transform(p_p, angle);
          transform.Apply(Arrow);

          // arrow in the color of the leg ; restore previous pen/brush before
          // the local ones are destroyed (needed with GDI pens/brushes)
          LKPen ArrowPen(PEN_SOLID, size_tasklines - IBLSCALE(1), legcolor);
          LKBrush ArrowBrush(legcolor);
          const auto old_arrow_pen = Surface.SelectObject(ArrowPen);
          const auto old_arrow_brush = Surface.SelectObject(ArrowBrush);
          Surface.Polygon(Arrow, rc);
          Surface.SelectObject(old_arrow_brush);
          Surface.SelectObject(old_arrow_pen);
        }
      }
    }
  }

  // restore original color
  Surface.SetTextColor(origcolor);
  Surface.SelectObject(oldpen);
  Surface.SelectObject(oldbrush);
}

void MapWindow::DrawTaskSectors(LKSurface& Surface, const RECT& rc, const ScreenProjection& _Proj) {
  const std::lock_guard lock(CritSec_TaskData);

  int Active = ActiveTaskPoint;
  if (ValidTaskPoint(PanTaskEdit)) {
    Active = PanTaskEdit;
  }
  static FAI_Sector FAI_TaskSectorCache[2];

  /*******************************************************************************************************/
  int TaskPoints = 0;
  while (ValidTaskPoint(TaskPoints))
    TaskPoints++;
  if (TaskPoints < 2)
    return;
  if (TaskPoints > 5)
    return;
  int a = 0, b = 1;

  if (TaskPoints == 3) {
    switch (Active) {
      case 0:
        a = 0;
        b = 1;
        break;
      case 1:
        a = 0;
        b = 1;
        break;
      case 2:
        a = 1;
        b = 2;
        break;
    }
  }

  if (TaskPoints == 4) {
    switch (Active) {
      case 0:
        a = 1;
        b = 2;
        break;
      case 1:
        a = 2;
        b = 0;
        break;
      case 2:
        a = 0;
        b = 1;
        break;
      case 3:
        a = 1;
        b = 2;
        break;
    }
  }

  if (TaskPoints == 5) {
    switch (Active) {
      case 0:
        a = 3;
        b = 1;
        break;
      case 1:
        a = 2;
        b = 3;
        break;
      case 2:
        a = 3;
        b = 1;
        break;
      case 3:
        a = 1;
        b = 2;
        break;
      case 4:
        a = 3;
        b = 1;
        break;
    }
  }

  float fZoom = MapWindow::zoom.RealScale();

  double fTic = 100;
  if (fZoom > 50)
    fTic = 100;
  else if (fZoom > 20)
    fTic = 50;
  else if (fZoom > 10)
    fTic = 25;
  else
    fTic = 25;
  fTic = Units::FromDistance(fTic);

  double lat1 = WayPointList[Task[a].Index].Latitude;
  double lon1 = WayPointList[Task[a].Index].Longitude;
  double lat2 = WayPointList[Task[b].Index].Latitude;
  double lon2 = WayPointList[Task[b].Index].Longitude;

  FAI_TaskSectorCache[0].CalcSectorCache(lat1, lon1, lat2, lon2, fTic, 0);
  FAI_TaskSectorCache[0].DrawFAISector(Surface, rc, _Proj, RGB_YELLOW);

  FAI_TaskSectorCache[1].CalcSectorCache(lat1, lon1, lat2, lon2, fTic, 1);
  FAI_TaskSectorCache[1].DrawFAISector(Surface, rc, _Proj, RGB_CYAN);

  /*******************************************************************************************************/
}
