#pragma once

#include "terrain/twm_grid.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace terrain_generator
{
// The sea at the nodes of a tile of one degree and of |m_margin| nodes around it, rows run north to south.
struct SeaMask
{
  uint32_t Side() const;

  uint32_t m_margin = 0;
  std::vector<uint8_t> m_data;  // 1 is the sea.
};

// |coastsPath| is latest_coasts.geom of coastline_generator_tool. Only the south-west corners of |tiles| are used.
std::vector<SeaMask> BuildSeaMasks(std::string const & coastsPath, std::vector<terrain::GridBlock> const & tiles,
                                   uint32_t margin);
}  // namespace terrain_generator
