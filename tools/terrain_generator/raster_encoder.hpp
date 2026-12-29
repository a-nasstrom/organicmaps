#pragma once

#include "terrain/raster_patch.hpp"

#include <cstdint>
#include <vector>

namespace terrain_generator
{
struct RasterPayload
{
  terrain::RasterCodec m_codec;
  std::vector<uint8_t> m_bytes;
};

// The smallest encoding of the heights which decodes with at most |maxError| difference inside of the patch and
// exactly on its perimeter. The sea stays zero, see IsSea. |maxError| is from 1 to 3 meters.
RasterPayload EncodeRaster(std::vector<terrain::Altitude> const & heights, uint32_t cellsX, uint32_t cellsY,
                           uint32_t maxError);
}  // namespace terrain_generator
