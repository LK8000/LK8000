/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

*/
#include <cassert>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <iterator>
#include "MessageLog.h"

#ifdef WIN32_RESOURCE
#include <windows.h>
extern HINSTANCE _hInstance;
#else
#include "resource_data.h"
#endif

#define Log(...) StartupStore(_T("[EGM96] ") __VA_ARGS__)

namespace {

constexpr int EGM96_H = 90;
constexpr int EGM96_W = 180;
constexpr int EGM96SIZE = EGM96_W * EGM96_H;  // 16200

const uint8_t* egm96data = nullptr;

struct EGM96Grid {
  uint8_t cell[EGM96_H][EGM96_W];

  double operator()(int x, int y) const {
    assert(x >= 0 && x < EGM96_W);
    assert(y >= 0 && y < EGM96_H);
    // y = latitude index (0 = north pole, EGM96_H-1 = south pole)
    // x = longitude index (0 = Greenwich meridian, EGM96_W-1 = 358°E)
    return static_cast<double>(cell[y][x]) - 127.0;
  }
};
static_assert(sizeof(EGM96Grid) == (EGM96_W * EGM96_H), "layout mismatch");

const EGM96Grid& egm96grid() {
  assert(egm96data);
  return *reinterpret_cast<const EGM96Grid*>(egm96data);
}

double interpolation2d(double fx, double fy, double z11, double z12,
                                     double z21, double z22) {

  return z11 + fx * (z21 - z11) + fy * (z12 - z11)
             + fx * fy * (z22 - z21 - z12 + z11);
}

}

void OpenGeoid() {
#ifdef WIN32_RESOURCE
  assert(!egm96data);
  egm96data = nullptr;
  HRSRC hResInfo =
      FindResource(_hInstance, TEXT("IDR_RASTER_EGM96S"), TEXT("RASTERDATA"));
  if (hResInfo) {
    HGLOBAL hRes = LoadResource(_hInstance, hResInfo);
    if (hRes) {
      // Retrieves a pointer to the resource in memory
      const unsigned char* lpRes =
          static_cast<const unsigned char*>(LockResource(hRes));
      if (lpRes) {
        const size_t len = SizeofResource(_hInstance, hResInfo);
        if (len == EGM96SIZE) {
          egm96data = lpRes;
        }
        else {
          Log("SIZE error");
        }
      }
    }
    else {
      Log("UNABLE TO LOAD RESOURCE");
    }
  }
  else {
    Log("UNABLE TO FIND RESOURCE");
  }
#else
  if (std::distance(IDR_RASTER_EGM96S_begin, IDR_RASTER_EGM96S_end) ==
      EGM96SIZE) {
    egm96data = IDR_RASTER_EGM96S_begin;
  }
#endif
  if (!egm96data) {
    Log("OPENGEOID FAILURE!");
  }
  assert(egm96data);
}

void CloseGeoid() {
  egm96data = nullptr;
}

double LookupGeoidSeparation(double lat, double lon) {
  if (!std::isfinite(lat) || !std::isfinite(lon)) {
    assert(false && "Invalid latitude or longitude");
    return 0.0;
  }
  assert(egm96data && "OpenGeoid must be called before.");
  if (!egm96data) {
    return 0.0;
  }
  const auto& grid = egm96grid();

  // 2° cell, north pole origin, clamp to grid boundaries
  auto fy = std::clamp<double>((90.0 - lat) * 0.5, 0.0, EGM96_H - 1);

  // 2° cell, Greenwich meridian origin, wrap longitude to [0, 360[
  lon = std::fmod(std::fmod(lon, 360.0) + 360.0, 360.0);
  double fx = lon * 0.5;

  const auto ix1 = static_cast<int>(fx);
  const auto iy1 = static_cast<int>(fy);
  const int ix2 = (ix1 + 1) % EGM96_W;  // wrap around for longitude
  const int iy2 = std::min(iy1 + 1, EGM96_H - 1);  // clamp latitude to grid

  // fractional part within the cell
  fx -= ix1;
  fy -= iy1;

  // retrieve the four surrounding grid points for bilinear interpolation
  // zXY : X = indice longitude (fx), Y = indice latitude (fy)
  const double z11 = grid(ix1, iy1);
  const double z12 = grid(ix1, iy2);
  const double z21 = grid(ix2, iy1);
  const double z22 = grid(ix2, iy2);

  // perform bilinear interpolation using the fractional parts fx and fy
  return interpolation2d(fx, fy, z11, z12, z21, z22);
}
