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
#include "Util/tstring.hpp"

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

  //first draw max. 10 Flarm-Objects on Ground (black dot)
  //so that the ground-objects are in background of the flying-objects
  for (int i = 0, painted = 0; painted < 10 && i < FLARM_MAX_TRAFFIC; i++) {
	const auto& traffic = DrawInfo.FLARM_Traffic[i];
    
    if ((traffic.RadioId != 0) &&
        (traffic.Status != LKT_ZOMBIE) &&
        (traffic.Speed == 0)) {

      double target_lon = traffic.Longitude;
      double target_lat = traffic.Latitude;

      if (!PointVisible(target_lon, target_lat)) {
        continue;
      }

      painted++;

      POINT sc = _Proj.ToRasterPoint(target_lat, target_lon);
      FlarmLabel(lbuffer, DrawInfo.FLARM_Traffic[i]);
      displaymode.Border = 1;

      if (_tcslen(lbuffer) > 0) {
        TextInBox(Surface, &rc, lbuffer, sc.x+tscaler, sc.y+tscaler, &displaymode, false);
      }
      // Aircraft is on ground        
      Surface.SelectObject(LKBrush_Black);
      Surface.DrawCircle(sc.x,  sc.y, iCircleSize, PixelRect(rc), true );
    }
  }

  //next we draw up to 10 flying objects (speed > 0)
  //at the moment no priority.
  /*TODO:    
    create a Buddy-List, which will be prefered to other objects (The Buddy(Friends) should be prefered displayed)
    create a sorting depending on Buddy, dist (maybe we can use the existing Flarm-id-List as Buddy-List)
  */
  for (int i = 0, painted = 0; painted < 10 && i < FLARM_MAX_TRAFFIC; i++) {
    const auto& traffic = DrawInfo.FLARM_Traffic[i];

    if ((traffic.RadioId != 0) &&
        (traffic.Status != LKT_ZOMBIE) &&
        (traffic.Speed > 0)) {

      double target_lon = traffic.Longitude;
      double target_lat = traffic.Latitude;

      if (!PointVisible(target_lon, target_lat)) {
        continue;
      }

      painted++;

      POINT sc = _Proj.ToRasterPoint(target_lat, target_lon);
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
              std::to_array<POINT>({{-4, 5}, {0, -6}, {4, 5}, {0, 2}, {-4, 5}});
          for (auto& p : Arrow) {
            p.x *= 1.7;
            p.y *= 1.7;
          }
          PolygonRotateShift(Arrow.data(), Arrow.size(), sc.x, sc.y,
                             traffic.TrackBearing - DisplayAngle);
          Surface.Polygon(Arrow);
          break;
      }

      // red circle
      if ((traffic.AlarmLevel > 0) && (traffic.AlarmLevel < 4)) {
        DrawBitmapIn(Surface, sc, hFLARMTraffic);
      }
    }
  }

  Surface.SelectObject(oldfont);
  Surface.SelectObject(hpold);
}
