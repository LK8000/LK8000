/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 *
 * File:   Common.h
 */

#pragma once

#include "tchar.h"
#include <cstddef>
#include "types.h"

class LKSurface;
class LKBrush;
struct FLARM_TRAFFIC;
struct FLARM_TRACE;
struct RasterPoint;

namespace Flarm {

void Label(TCHAR* buffer, size_t size, const FLARM_TRAFFIC& item);

template <size_t size>
void Label(TCHAR (&buffer)[size], const FLARM_TRAFFIC& item) {
  Label(buffer, size, item);
}

const LKBrush& Brush(size_t idx);

size_t BrushIdx(const FLARM_TRAFFIC& item);
size_t BrushIdx(const FLARM_TRACE& item);

const LKBrush& Brush(const FLARM_TRAFFIC& item);
const LKBrush& Brush(const FLARM_TRACE& item);

void Arrow(LKSurface& Surface, const RasterPoint& pt, double scale, double angle);

}  // namespace Flarm
