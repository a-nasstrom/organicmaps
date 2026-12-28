#pragma once

#include "tools/terrain_generator/tin_builder.hpp"

#include "terrain/twm_grid.hpp"

#include <string>
#include <vector>

namespace terrain_generator
{
uint32_t constexpr kSamplesPerDegree = 3600;

// The heights of a block with its sides, rows run south to north.
struct BlockHeights
{
  HeightsView View() const { return {m_data.data(), m_cols, m_cols, m_rows}; }
  HeightsView View(uint32_t x, uint32_t y, uint32_t cols, uint32_t rows) const
  {
    return {m_data.data() + size_t{y} * m_cols + x, m_cols, cols, rows};
  }

  uint32_t m_cols = 0;
  uint32_t m_rows = 0;
  std::vector<Altitude> m_data;
};

// Reads the 1 arc second tiles named like N46E014.SRTMGL1.hgt.zip. All the tiles of the block should exist. A node
// between tiles is read from the northern and eastern one if it exists, so the neighbor blocks agree on it.
BlockHeights LoadHeights(std::string const & dir, terrain::GridBlock const & block);
}  // namespace terrain_generator
