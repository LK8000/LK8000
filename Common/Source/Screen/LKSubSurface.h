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
      : hDC(parent), nSavedDC(::SaveDC(hDC)) {
    ::OffsetViewportOrgEx(hDC, offset.x, offset.y, NULL);
    ::IntersectClipRect(hDC, 0, 0, size.cx, size.cy);
#else
      : mCanvas(parent, offset, size) {
    Attach(&mCanvas);
#endif
  }

  ~LKSubSurface() {
#ifdef USE_GDI
    ::RestoreDC(hDC, nSavedDC);
#else
    Detach();
#endif
  }

 private:
#ifdef USE_GDI
  HDC hDC;
  int nSavedDC;
#else
  SubCanvas mCanvas;
#endif
};
