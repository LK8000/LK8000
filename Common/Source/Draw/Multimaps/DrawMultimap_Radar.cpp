/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id$
 */

#include "MapWindow.h"

void MapWindow::LKDrawMultimap_Radar(LKSurface& Surface, const RECT& rc) {
  PixelRect frc(rc);
  frc.bottom -= GetBottomBarSize();
  LKDrawFlarmRadar(Surface, frc);
}
