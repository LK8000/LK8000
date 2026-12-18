/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 *
 * File:   Common.cpp
 */

#include "Common.h"
#include <array>
#include "utils/strcpy.h"
#include "utils/printf.h"
#include "Util/tstring.hpp"
#include "Units.h"
#include "LKObjects.h"
#include "Flarm.h"
#include "Library/PolygonTransform.h"
#include "Screen/LKSurface.h"

namespace {

bool ValidCn(tstring_view Cn) {
  return !Cn.empty() && Cn[0] != _T('?');
}

bool ValidName(tstring_view Name) {
  return !Name.empty() && Name[0] != _T('?') && Name[0] != _T(' ');
}

// clang-format off
const auto vario_brush = std::to_array({
    &LKBrush_Vario_neg4,
    &LKBrush_Vario_neg3,
    &LKBrush_Vario_neg2,
    &LKBrush_Vario_neg1,
    &LKBrush_Vario_0   ,
    &LKBrush_Vario_pos1,
    &LKBrush_Vario_pos2,
    &LKBrush_Vario_pos3,
    &LKBrush_Vario_pos4
});
// clang-format on

size_t VarioBrushIdx(double vario) {
  double size = std::size(vario_brush);
  double idx = std::floor(2. * vario) + size / 2.;
  idx = std::clamp(idx, 0., size - 1.);
  return static_cast<size_t>(idx);
}

}  // namespace

void Flarm::Label(TCHAR* buffer, size_t size, const FLARM_TRAFFIC& item) {
  if (ValidCn(item.Cn)) {  // 100322
    lk::strcpy(buffer, item.Cn, size);
  }
  else if (ValidName(item.Name)) {
    lk::strcpy(buffer, item.Name, size);
  }
  else {
    lk::strcpy(buffer, _T(""), size);
  }

  if (item.Speed > 0 && item.Average30s >= 0.1) {
    size_t len = _tcslen(buffer);
    lk::snprintf(buffer + len, size - len, _T("%s%.1f"),
                 ((len > 0) ? _T(":") : _T("")),
                 Units::ToVerticalSpeed(item.Average30s));
  }
}

const LKBrush& Flarm::Brush(size_t idx) {
  static_assert(std::size(vario_brush) > 0, "vario_brush must not be empty");
  size_t size = std::size(vario_brush);
  idx = std::clamp<size_t>(idx, 0U, size - 1);
  return *vario_brush[idx];
}

size_t Flarm::BrushIdx(const FLARM_TRAFFIC& item) {
  return VarioBrushIdx(item.Average30s);
}

size_t Flarm::BrushIdx(const FLARM_TRACE& item) {
  return VarioBrushIdx(item.Vario);
}

const LKBrush& Flarm::Brush(const FLARM_TRAFFIC& item) {
  return Brush(BrushIdx(item));
}

const LKBrush& Flarm::Brush(const FLARM_TRACE& item) {
  return Brush(BrushIdx(item));
}

void Flarm::Arrow(LKSurface& Surface, const RasterPoint& pt, double scale, double angle) {
  auto polygon =
      std::to_array<RasterPoint>({{0, -6}, {4, 5}, {0, 2}, {-4, 5}, {0, -6}});
  for (auto& p : polygon) {
    p.x *= scale;
    p.y *= scale;
  }
  PolygonTransform(pt, angle).Apply(polygon);
  Surface.DrawTriangleFan(polygon);
}
