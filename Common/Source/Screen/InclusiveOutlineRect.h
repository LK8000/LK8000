/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 *
 * File:   InclusiveOutlineRect.h
 * Author: Bruno de Lacheisserie
 */
#pragma once

#include "Screen/Point.hpp"

/**
 * Returns a PixelRect that is adjusted to include the outline thickness.
 * The adjustment is based on the Thickness.
 * @param Rect The original rectangle.
 * @param Thickness The thickness of the outline.
 * @return A PixelRect adjusted to include the outline thickness.
 *
 * Rectangle() function (GDI, Canvas, ...)
 *  - draw outline with centered strokes.
 *  - excludes the bottom-most and right-most coordinate pixels from the 
 *    interior area of the rectangle.
 *
 *  top/left corner must be shifted inward by half the thickness.
 *  bottom/right corner must be shifted outward by half the thickness minus one.
 */
inline
PixelRect InclusiveOutlineRect(const PixelRect& Rect, int Thickness) {
  return PixelRect{
    Rect.left + (Thickness / 2),
    Rect.top + (Thickness / 2),
    Rect.right - ((Thickness - 1) / 2),
    Rect.bottom - ((Thickness - 1) / 2)
  };
}
