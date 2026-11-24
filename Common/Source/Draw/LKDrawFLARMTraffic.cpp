/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id$
*/


#include "externs.h"
#include "LKObjects.h"
#include "Bitmaps.h"
#include "DoInits.h"
#include "FlarmRadar.h"
#include "ScreenProjection.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "Util/tstring.hpp"
#include <ranges>
#include "Library/PolygonTransform.h"

extern const LKBrush* variobrush[NO_VARIO_COLORS];

namespace {

bool ValidCn(tstring_view Cn) {
  return !Cn.empty() && Cn[0] != _T('?');
}

bool ValidName(tstring_view Name) {
  return !Name.empty() && Name[0] != _T('?') && Name[0] != _T(' ');
}

template <size_t size>
void FlarmLabel(TCHAR (&buffer)[size], const FLARM_TRAFFIC& item) {
  if (ValidCn(item.Cn)) {  // 100322
    lk::strcpy(buffer, item.Cn);
  }
  else if (ValidName(item.Name)) {
    lk::strcpy(buffer, item.Name);
  }
  else {
    lk::strcpy(buffer, _T(""));
  }
}

}  // namespace

// This is painting traffic icons on the screen.
void MapWindow::LKDrawFLARMTraffic(LKSurface& Surface, const RECT& rc, const ScreenProjection& _Proj, const POINT& Orig_Aircraft) {

  if (!EnableFLARMMap) return;

  if (!DrawInfo.FLARM_Available) return;

  // init scaled coords for traffic icon
  static int iCircleSize = 7;
  static int iRectangleSize = 4;
  static short tscaler = 0;
  if (DoInit(MDI_DRAWFLARMTRAFFIC)) {

	switch (ScreenSize) {
		case ss480x640:
		case ss480x800:
		case ss800x480:
		case ss640x480:
			iCircleSize = 9;
			iRectangleSize = 5;
			tscaler=NIBLSCALE(7)-2;
			break;
		case ss240x320:
		case ss272x480:
		case ss320x240:
		case ss480x272:
		case ss480x234:
		case ss400x240:
			iCircleSize = 7;
			iRectangleSize = 4;
			tscaler=NIBLSCALE(13)-2;
			break;
		default:
			iCircleSize = 7;
			iRectangleSize = 4;
			tscaler=NIBLSCALE(7);
			break;
	}
  }

  TCHAR lbuffer[50];

  const auto hpold = Surface.SelectObject(LKPen_Black_N1);
  const auto oldfont = Surface.SelectObject(LK8MapFont);

  TextInBoxMode_t displaymode = {};
  displaymode.NoSetFont = 1;

  struct NearbyTraffic {
    const FLARM_TRAFFIC* traffic = nullptr;
    POINT point = {};
    double distance3d2 = 0.0;
  };

  std::array<NearbyTraffic, FLARM_MAX_TRAFFIC> nearby_traffic;
  size_t nearby_count = 0;
  const double meter_per_pixel = _Proj.GetPixelSize();
  const double meter_per_pixel2 = meter_per_pixel * meter_per_pixel;

  for (const auto& traffic : DrawInfo.FLARM_Traffic) {
    if ((traffic.RadioId == 0) || (traffic.Status == LKT_ZOMBIE)) {
      continue;
    }

    // Preserve existing behavior: draw only ground (speed == 0) and flying (speed > 0).
    if ((traffic.Speed < 0)) {
      continue;
    }

    const double target_lon = traffic.Longitude;
    const double target_lat = traffic.Latitude;

    if (!PointVisible(target_lon, target_lat)) {
      continue;
    }

    const POINT sc = _Proj.ToRasterPoint(target_lat, target_lon);
    const int64_t dx = static_cast<int64_t>(sc.x) - Orig_Aircraft.x;
    const int64_t dy = static_cast<int64_t>(sc.y) - Orig_Aircraft.y;
    const int64_t horizontal_distance2_pixel = dx * dx + dy * dy;
    const double vertical_distance = traffic.Altitude - DrawInfo.Altitude;
    nearby_traffic[nearby_count++] = {
        &traffic,
        sc,
        static_cast<double>(horizontal_distance2_pixel) * meter_per_pixel2 +
            vertical_distance * vertical_distance,
    };
  }

  constexpr size_t max_painted = 10;
  const auto paint_count = std::min(max_painted, nearby_count);

  std::span nearby_range(nearby_traffic.begin(), nearby_count);

  auto middle = std::next(nearby_range.begin(), paint_count);
  std::ranges::partial_sort(nearby_range, middle, std::ranges::less{},
                            &NearbyTraffic::distance3d2);

  std::span paint_range(nearby_traffic.begin(), paint_count);

  // Draw selected ground objects first.
  for (auto& nearby : std::ranges::reverse_view(paint_range)) {
    const auto& traffic = *nearby.traffic;
    if (traffic.Speed != 0) {
      continue;
    }

    FlarmLabel(lbuffer, traffic);
    displaymode.Border = 1;

    if (_tcslen(lbuffer) > 0) {
      TextInBox(Surface, &rc, lbuffer, nearby.point.x + tscaler,
                nearby.point.y + tscaler, &displaymode, false);
    }

    Surface.SelectObject(LKBrush_Black);
    Surface.DrawCircle(nearby.point.x, nearby.point.y, iCircleSize, PixelRect(rc),
                       true);
  }

  // Draw selected flying objects from farthest to closest (closest on top).
  /*TODO:    
    create a Buddy-List, which will be prefered to other objects (The Buddy(Friends) should be prefered displayed)
    create a sorting depending on Buddy, dist (maybe we can use the existing Flarm-id-List as Buddy-List)
  */
  for (auto& nearby : std::ranges::reverse_view(paint_range)) {
    const auto& traffic = *nearby.traffic;
    if (traffic.Speed <= 0) {
      continue;
    }

    const POINT& sc = nearby.point;
    FlarmLabel(lbuffer, traffic);
    if (traffic.Average30s >= 0.1) {
      size_t len = _tcslen(lbuffer);
      lk::snprintf(lbuffer + len, std::size(lbuffer) - len, _T("%s%.1f"),
                   ((len > 0) ? _T(":") : _T("")),
                   Units::ToVerticalSpeed(traffic.Average30s));
    }

    displaymode.Border = 1;

    if (_tcslen(lbuffer) > 0) {
      TextInBox(Surface, &rc, lbuffer, sc.x + tscaler, sc.y + tscaler,
                &displaymode, false);
    }

    /*************************************************************************
     * calculate climb color
     *************************************************************************/

    int iVarioIdx = static_cast<int>(std::floor(2 * traffic.Average30s)) +
                    std::size(variobrush) / 2;
    iVarioIdx = std::clamp<int>(iVarioIdx, 0, std::size(variobrush) - 1);
    Surface.SelectObject(*variobrush[iVarioIdx]);

    switch (traffic.Status) {  // 100321
      case LKT_GHOST:
        Surface.Rectangle(sc.x - iRectangleSize, sc.y - iRectangleSize,
                          sc.x + iRectangleSize, sc.y + iRectangleSize);
        break;
      case LKT_ZOMBIE:
        Surface.DrawCircle(sc.x, sc.y, iCircleSize, PixelRect(rc), true);
        break;
      default:
        auto Arrow =
            std::to_array<RasterPoint>({{-4, 5}, {0, -6}, {4, 5}, {0, 2}, {-4, 5}});
        for (auto& p : Arrow) {
          p.x *= 1.7;
          p.y *= 1.7;
        }
        PolygonTransform transform(sc, traffic.TrackBearing - DisplayAngle);
        transform.Apply(Arrow);
        Surface.Polygon(Arrow);
        break;
    }

    // red circle
    if ((traffic.AlarmLevel > 0) && (traffic.AlarmLevel < 4)) {
      DrawBitmapIn(Surface, sc, hFLARMTraffic);
    }
  }

  Surface.SelectObject(oldfont);
  Surface.SelectObject(hpold);
}
