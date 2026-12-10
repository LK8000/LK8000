/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 *
 * File:   LKSubSurface.h
 * Author: Bruno de Lacheisserie
 */
#pragma once

#include "Screen/LKSurface.h"
#ifndef USE_GDI
#include "Screen/SubCanvas.hpp"
#endif

class LKSubSurface : public LKSurface {
 public:
  LKSubSurface(LKSurface& parent, const RasterPoint& offset,
               const PixelSize& size)
#ifdef USE_GDI
{
    Attach(parent);
    state = SaveState();

    ::OffsetViewportOrgEx(*this, offset.x, offset.y, NULL);
    ::IntersectClipRect(*this, 0, 0, size.cx, size.cy);
#else
      : mCanvas(parent, offset, size) {
    Attach(&mCanvas);
#endif
  }

  ~LKSubSurface() {
#ifdef USE_GDI
    RestoreState(state);
#endif
    Detach();
  }

 private:
#ifdef USE_GDI
  int state;
#else
  SubCanvas mCanvas;
#endif
};
