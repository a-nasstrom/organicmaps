#include "tools/terrain_generator/heights.hpp"

#include "generator/srtm_parser.hpp"

#include "platform/platform.hpp"

#include "base/logging.hpp"

namespace terrain_generator
{
BlockHeights LoadHeights(std::string const & dir, terrain::GridBlock const & block)
{
  uint32_t constexpr kSide = kSamplesPerDegree + 1;
  BlockHeights heights;
  heights.m_cols = block.m_width * kSamplesPerDegree + 1;
  heights.m_rows = block.m_height * kSamplesPerDegree + 1;
  heights.m_data.assign(size_t{heights.m_cols} * heights.m_rows, geometry::kInvalidAltitude);

  // The later tiles overwrite the common sides.
  for (int lat = 0; lat <= block.m_height; ++lat)
  {
    for (int lon = 0; lon <= block.m_width; ++lon)
    {
      ms::LatLon const corner(block.m_bottom + lat, block.m_left + lon);
      bool const isInner = lat < block.m_height && lon < block.m_width;
      if (!Platform::IsFileExistsByFullPath(generator::SrtmTile::GetPath(dir, generator::SrtmTile::GetBase(corner))))
      {
        CHECK(!isInner, ("No heights for", corner));
        continue;
      }
      generator::SrtmTile tile;
      tile.Init(dir, corner);
      CHECK(tile.IsValid(), (corner));
      for (uint32_t y = 0; y < (lat < block.m_height ? kSide : 1); ++y)
      {
        for (uint32_t x = 0; x < (lon < block.m_width ? kSide : 1); ++x)
        {
          auto const height = tile.GetHeightByIndex(x, y);
          CHECK_NOT_EQUAL(height, geometry::kInvalidAltitude, (corner, x, y));
          heights.m_data[(size_t{kSamplesPerDegree} * lat + y) * heights.m_cols + kSamplesPerDegree * lon + x] = height;
        }
      }
    }
  }
  return heights;
}
}  // namespace terrain_generator
