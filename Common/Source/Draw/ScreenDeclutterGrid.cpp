/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 *
 * File:   ScreenDeclutterGrid.cpp
 * Author: Bruno de Lacheisserie
 */
#include "ScreenDeclutterGrid.h"
#include <sys/types.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <ranges>

void ScreenDeclutterGrid::BeginFrame(const PixelRect& rc,
                                     const PixelSize& cell_size_px) {
  grid_rect = rc;
  cell_width_px = std::max<uint32_t>(cell_size_px.cx, 1u);
  cell_height_px = std::max<uint32_t>(cell_size_px.cy, 1u);

  // compute the width and height of the declutter grid area
  const auto width = std::max<int32_t>(rc.GetWidth(), 0);
  const auto height = std::max<int32_t>(rc.GetHeight(), 0);

  // compute the number of columns and rows in the declutter grid
  cols =
      static_cast<uint32_t>(width + static_cast<int32_t>(cell_width_px - 1)) /
      cell_width_px;
  rows =
      static_cast<uint32_t>(height + static_cast<int32_t>(cell_height_px - 1)) /
      cell_height_px;

  if ((cols == 0u) || (rows == 0u)) {
    // no columns or rows, clear the slots and reset the stamp
    slots.clear();
    stamp = 1;
    return;
  }

  const auto new_size = static_cast<std::size_t>(cols) * rows;
  if (slots.size() != new_size) {
    slots.assign(new_size, 0u);
    stamp = 1;
  }
  else {
    if (++stamp == 0) {
      // overflow, reset all slots and restart the stamp
      std::ranges::fill(slots, 0);
      stamp = 1;
    }
  }
}

bool ScreenDeclutterGrid::Accept(const RasterPoint& pt) {
  // check if the point is within the grid bounds
  const auto cell_opt = GetCell(pt);
  if (!cell_opt) {
    return false;
  }

  // get the cell coordinates for the point
  const std::size_t idx = GetSlotIndex(*cell_opt);
  if (slots[idx] == stamp) {
    // the cell is already occupied, reject it
    return false;
  }

  // accept the cell by marking it with the current stamp
  slots[idx] = stamp;
  return true;
}

bool ScreenDeclutterGrid::Accept(const PixelRect& rect) {
  // get the cell range for the rectangle
  const auto range_opt = GetCellRange(rect);
  if (!range_opt) {
    // the rectangle is outside the grid bounds
    return false;
  }
  const auto& range = *range_opt;
  if (IsOccupied(range)) {
    // the rectangle overlaps with already occupied cells, reject it
    return false;
  }
  // mark the cells as occupied to accept the rectangle
  Occupy(range);
  return true;
}

bool ScreenDeclutterGrid::Contains(const RasterPoint& point) const {
  return (cols != 0u) && (rows != 0u) && (point.x >= grid_rect.left) &&
         (point.x < grid_rect.right) && (point.y >= grid_rect.top) &&
         (point.y < grid_rect.bottom);
}

std::optional<ScreenDeclutterGrid::Cell>
ScreenDeclutterGrid::GetCell(const RasterPoint& point) const {
  if (!Contains(point)) {
    // the point is outside the grid bounds, reject it
    return std::nullopt;
  }

  // compute the relative coordinates of the point within the grid
  const auto rel_x = static_cast<int32_t>(point.x) - grid_rect.left;
  const auto rel_y = static_cast<int32_t>(point.y) - grid_rect.top;
  // compute the cell coordinates for the point within the grid

  Cell cell = {
    static_cast<uint32_t>(rel_x / cell_width_px),
    static_cast<uint32_t>(rel_y / cell_height_px)
  };

  // ensure the cell coordinates are within the grid bounds
  if ((cell.x < cols) && (cell.y < rows)) {
    return cell;
  }
  return std::nullopt;
}

std::optional<ScreenDeclutterGrid::CellRange>
ScreenDeclutterGrid::GetCellRange(const PixelRect& rect) const {
  if ((cols == 0u) || (rows == 0u)) {
    // the grid has no columns or rows, reject the rectangle
    return std::nullopt;
  }

  // clamp the rectangle to the grid bounds
  const auto left = std::max<int32_t>(rect.left, grid_rect.left);
  const auto right = std::min<int32_t>(rect.right, grid_rect.right);
  if (left >= right) {
    // the rectangle is outside the grid bounds horizontally
    return std::nullopt;
  }

  const auto top = std::max<int32_t>(rect.top, grid_rect.top);
  const auto bottom = std::min<int32_t>(rect.bottom, grid_rect.bottom);
  if (top >= bottom) {
    // the rectangle is outside the grid bounds vertically
    return std::nullopt;
  }

  // convert the clamped rectangle to cell coordinates
  // coordinate are always positive within the grid because we clamped the
  // rectangle to the grid bounds
  CellRange range = {
    .left = static_cast<uint32_t>((left - grid_rect.left) / cell_width_px),
    .top = static_cast<uint32_t>((top - grid_rect.top) / cell_height_px),
    .right = static_cast<uint32_t>((right - 1 - grid_rect.left) / cell_width_px),
    .bottom = static_cast<uint32_t>((bottom - 1 - grid_rect.top) / cell_height_px)
  };

  // ensure the cell range is within the grid bounds
  if ((range.left < cols) && (range.top < rows) && (range.right < cols) &&
      (range.bottom < rows)) {
    return range;
  }

  return std::nullopt;
}

bool ScreenDeclutterGrid::IsOccupied(const CellRange& range) const {
  for (unsigned cy = range.top; cy <= range.bottom; ++cy) {
    // iterate over each row in the cell range
    const auto begin = std::next(slots.begin(), cy * cols + range.left);
    const auto end = std::next(begin, range.Width() + 1);
    // check if any cell in the current row is occupied
    if (std::find(begin, end, stamp) != end) {
      return true;  // found an occupied cell, reject the range
    }
  }
  // no occupied cells found in the range, accept it
  return false;
}

void ScreenDeclutterGrid::Occupy(const CellRange& range) {
  for (unsigned cy = range.top; cy <= range.bottom; ++cy) {
    // iterate over each row in the cell range
    const auto begin = std::next(slots.begin(), cy * cols + range.left);
    const auto end = std::next(begin, range.Width() + 1);
    // mark the cells in the current row as occupied
    std::fill(begin, end, stamp);
  }
}

std::size_t ScreenDeclutterGrid::GetSlotIndex(
    const ScreenDeclutterGrid::Cell& cell) const {
  // compute the linear index of the slot at the given cell coordinates
  return static_cast<size_t>(cell.y) * cols + cell.x;
}

#ifndef DOCTEST_CONFIG_DISABLE
#include <doctest/doctest.h>

TEST_CASE("ScreenDeclutterGrid") {
  SUBCASE("basic functionality") {
    ScreenDeclutterGrid grid;
    PixelRect rc{0, 0, 100, 100};
    grid.BeginFrame(rc, {10, 10});
    CHECK(grid.Accept({5, 5}));
    CHECK_FALSE(grid.Accept({5, 5}));
    CHECK(grid.Accept({15, 5}));
    CHECK_FALSE(grid.Accept({105, 5}));
  }
  SUBCASE("empty frame") {
    ScreenDeclutterGrid grid;
    PixelRect rc{0, 0, 0, 0};
    grid.BeginFrame(rc, {10, 10});
    CHECK_FALSE(grid.Accept({5, 5}));
  }
  SUBCASE("zero cell size") {
    ScreenDeclutterGrid grid;
    PixelRect rc{0, 0, 100, 100};
    grid.BeginFrame(rc, {1, 1});
    CHECK(grid.Accept({5, 5}));
    CHECK_FALSE(grid.Accept({5, 5}));
  }
  SUBCASE("negative coordinates") {
    ScreenDeclutterGrid grid;
    PixelRect rc{0, 0, 100, 100};
    grid.BeginFrame(rc, {10, 10});
    CHECK_FALSE(grid.Accept({-5, 5}));
    CHECK_FALSE(grid.Accept({5, -5}));
  }
  SUBCASE("large coordinates") {
    ScreenDeclutterGrid grid;
    PixelRect rc{0, 0, 100, 100};
    grid.BeginFrame(rc, {10, 10});
    CHECK_FALSE(grid.Accept({1000, 1000}));
  }
  SUBCASE("stamp increment") {
    ScreenDeclutterGrid grid;
    PixelRect rc{0, 0, 100, 100};
    grid.BeginFrame(rc, {10, 10});
    CHECK(grid.Accept({5, 5}));
    grid.BeginFrame(rc, {10, 10});  // increment stamp
    CHECK(grid.Accept({5, 5}));
  }
  SUBCASE("overflow stamp") {
    ScreenDeclutterGrid grid;
    PixelRect rc{0, 0, 100, 100};
    grid.BeginFrame(rc, {10, 10});
    for (int i = 0; i < std::numeric_limits<uint16_t>::max(); ++i) {
      grid.BeginFrame(rc, {10, 10});  // increment stamp
    }
    CHECK(grid.Accept({5, 5}));
    CHECK_FALSE(grid.Accept({5, 5}));
  }
  SUBCASE("accept rectangle") {
    ScreenDeclutterGrid grid;
    PixelRect rc{0, 0, 100, 100};
    grid.BeginFrame(rc, {10, 10});
    CHECK(grid.Accept(PixelRect{RasterPoint{5, 5}, PixelSize{2, 2}}));
    CHECK_FALSE(grid.Accept(PixelRect{RasterPoint{6, 6}, PixelSize{2, 2}}));
  }
  SUBCASE("negative rectangle") {
    ScreenDeclutterGrid grid;
    PixelRect rc{0, 0, 100, 100};
    grid.BeginFrame(rc, {10, 10});
    CHECK_FALSE(grid.Accept(PixelRect{RasterPoint{-5, -5}, PixelSize{2, 2}}));
    CHECK(grid.Accept(PixelRect{RasterPoint{-5, -5}, PixelSize{10, 10}}));
    CHECK_FALSE(grid.Accept(PixelRect{RasterPoint{0, 0}, PixelSize{5, 5}}));
  }
}

#endif
