/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id$
*/

#include "externs.h"
#include "LKObjects.h"
#include "ScreenGeometry.h"
#include "Library/PolygonTransform.h"

void MapWindow::DrawCompass(LKSurface& Surface, const RECT& rc, const double angle) {

    RasterPoint ArrowL[] = { {0,-11}, {-5,9}, {0,3}, {0,-11} };
    RasterPoint ArrowR[] = { {0,-11}, { 5,9}, {0,3}, {0,-11} };

    const POINT Start = {
        rc.right - NIBLSCALE(11),
        rc.top + NIBLSCALE(11)
    };

    PolygonTransform transform(Start, -angle);

    // North arrow
    transform.Apply(ArrowL);
    transform.Apply(ArrowR);


    LKBrush CompassBrush;
    CompassBrush.Create(OverColorRef);

    const auto hpOld = Surface.SelectObject(LKPen_Black_N0);
    const auto hbOld = Surface.SelectObject(CompassBrush);

    Surface.DrawTriangleFan(ArrowL);

    LKBrush CompassShaddowBrush;
    CompassShaddowBrush.Create(RGB_GREY.MixColors(OverColorRef, 0.6));

    Surface.SelectObject(CompassShaddowBrush);

    Surface.DrawTriangleFan(ArrowR);

    Surface.SelectObject(hbOld);
    Surface.SelectObject(hpOld);
}
