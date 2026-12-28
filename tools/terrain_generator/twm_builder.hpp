#pragma once

#include "tools/terrain_generator/heights.hpp"

#include <string>

namespace terrain_generator
{
// Writes the .twm file of the block: two coarse meshes and the raster patches with a mesh along the block sides.
void BuildTwm(BlockHeights const & heights, terrain::GridBlock const & block, uint32_t rasterMaxError,
              std::string const & path);

// Reads the whole .twm file with the reader of the app, logs how far it is from |heights|, and returns false if any of
// its geometries has holes or overlaps. A file which is larger than the block is compared inside of the block.
bool CheckTwm(BlockHeights const & heights, terrain::GridBlock const & block, std::string const & path);
}  // namespace terrain_generator
