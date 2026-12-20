/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 *
 * File:   DrawBestCruiseTrack.cpp
 */
#include "externs.h"
#include "LKObjects.h"
#include "Library/PolygonTransform.h"

void MapWindow::DrawBestCruiseTrack(LKSurface& Surface, const POINT& Orig) {
  if (OvertargetMode > OVT_TASK) {
    return;
  }
  if (DerivedDrawInfo.WaypointDistance < 0.010) {
    return;
  }

  double dAngle = DerivedDrawInfo.BestCruiseTrack - DisplayAngle;
  // dont draw bestcruise indicator if not needed
  if (std::abs(dAngle) < 2.) {  // 091202 10 to 2
    return;
  }

  if (!ValidTaskPoint(ActiveTaskPoint)) {
    return;
  }

  const auto hpOld = Surface.SelectObject(LKPen_Blue_N1);
  const auto hbOld = Surface.SelectObject(LKBrush_Blue);

  PolygonTransform transform(Orig, dAngle);
  // clang-format off

  /* Arrow (y axis points down, 1 unit = 2 characters in x, shaft shortened)
   *
   *            2                   y = -70  tip (x = 0)
   *           / \
   *          /   \
   *         /     \
   *        /       \
   *       /         \
   *      /           \
   *     /             \
   *    /               \
   *   1------0   4------3       y = -62  head base (x = -6..6)
   *          |   |
   *          |   |
   *          6---5                 y = -40  shaft bottom (x = -1..1)
   *            :
   *            :   40 units
   *            :
   *   ---------O----------> x      y = 0    origin (0,0)
   *            :
   *            v
   *            y
   *
   * 0:(-1,-62) pivot  1:(-6,-62)  2:(0,-70)  3:(6,-62)
   * 4:(1,-62)         5:(1,-40)   6:(-1,-40)
   *
   * Vertex 0 sees every other vertex, so the same array works with both
   * GDI Polygon(hdc, pts, 7) and a 7-vertex GL_TRIANGLE_FAN.
   */

  RasterPoint Arrow[7] = {
    {-1, -62},
    {-6, -62},
    { 0, -70},
    { 6, -62},
    { 1, -62},
    { 1, -40},
    {-1, -40}
  };
  // clang-format on

  transform.Apply(Arrow);

  Surface.DrawTriangleFan(Arrow);

  Surface.SelectObject(hpOld);
  Surface.SelectObject(hbOld);
}
