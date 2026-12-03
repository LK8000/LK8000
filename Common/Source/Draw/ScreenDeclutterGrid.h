/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 *
 * File:   ScreenDeclutterGrid.h
 * Author: Bruno de Lacheisserie
 */
#pragma once
#include "options.h"
#include "Screen/Point.hpp"
#include "Math/Point2D.hpp"

#include <cstdint>
#include <optional>
#include <vector>

/**
 * @brief A grid used to declutter screen elements by accepting or rejecting
 *        positions based on their occupancy within grid cells.
 */
class ScreenDeclutterGrid final {
 public:
  /**
   * @brief Begin a new frame and initialize the declutter grid.
   * @param rc The rectangular area of the screen to be covered by the grid.
   * @param cell_size_px The size of each grid cell in pixels.
   */
  void BeginFrame(const PixelRect& rc, const PixelSize& cell_size_px);

  /**
   * @brief Accept a position if it is not already occupied within the grid.
   * @param point The raster point representing the position.
   * @return True if the position is accepted, false if it is rejected.
   */
  bool Accept(const RasterPoint& point);

  /**
   * @brief Accept a rectangular area if does not overlap with already occupied
   * grid cells.
   * @param rc The rectangular area to check.
   * @return True if the area is accepted, false if it is rejected.
   */
  bool Accept(const PixelRect& rc);

 private:
  /**
   * @brief Represents a range of cells within the grid.
   */
  struct CellRange {
    uint32_t left;
    uint32_t top;
    uint32_t right;
    uint32_t bottom;

    uint32_t Width() const {
      return right - left;
    }
    uint32_t Height() const {
      return bottom - top;
    }
  };

  /**
   * @brief Represents a grid cell coordinate.
   */
  using Cell = Point2D<uint32_t>;

  /**
   * @brief Check if a raster point is within the grid bounds.
   * @param point The raster point to check.
   * @return True if the point is within the grid, false otherwise.
   */
  bool Contains(const RasterPoint& point) const;

  /**
   * @brief Get the cell coordinates for a given raster point.
   * @param point The raster point to check.
   * @return An optional containing the cell coordinates if the point is within the grid, std::nullopt otherwise.
   */
  std::optional<Cell> GetCell(const RasterPoint& point) const;

  /**
   * @brief Get the cell range for a given rectangular area.
   * @param rc The rectangular area to check.
   * @param range The resulting cell range (output).
   * @return An optional containing the cell range if the rectangle intersects the grid, std::nullopt otherwise.
   */
  std::optional<CellRange> GetCellRange(const PixelRect& rc) const;

  /**
   * @brief Check if any cells within the specified range are occupied.
   * @param range The cell range to check.
   * @return True if any cell in the range is occupied, false otherwise.
   */
  bool IsOccupied(const CellRange& range) const;

  /**
   * @brief Mark all cells within the specified range as occupied.
   * @param range The cell range to mark as occupied.
   */
  void Occupy(const CellRange& range);

  /**
   * @brief Get the index of a slot in the grid based on its cell coordinates.
   * @param cell The cell coordinates as a Cell.
   * @return The index of the slot in the linear storage.
   */
  std::size_t GetSlotIndex(const Cell& cell) const;

  PixelRect grid_rect = {};
  uint32_t cell_width_px = 1;
  uint32_t cell_height_px = 1;
  uint32_t cols = 0;
  uint32_t rows = 0;
  std::uint16_t stamp = 1;
  std::vector<std::uint16_t> slots;
};
