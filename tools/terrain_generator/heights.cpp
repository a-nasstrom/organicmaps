#include "tools/terrain_generator/heights.hpp"

#include "generator/srtm_parser.hpp"

#include "platform/platform.hpp"

#include "base/assert.hpp"

#include <algorithm>

namespace terrain_generator
{
namespace
{
// Calls |fn(index of the node, height)| for the nodes of the block. The later tiles overwrite the common sides.
template <typename Fn>
void ForEachNode(std::string const & dir, terrain::GridBlock const & block, bool allowAbsent, Fn && fn)
{
  uint32_t constexpr kSide = kSamplesPerDegree + 1;
  size_t const cols = block.m_width * kSamplesPerDegree + 1;
  for (int lat = 0; lat <= block.m_height; ++lat)
  {
    for (int lon = 0; lon <= block.m_width; ++lon)
    {
      ms::LatLon const corner(block.m_bottom + lat, block.m_left + lon);
      bool const isInner = lat < block.m_height && lon < block.m_width;
      if (!Platform::IsFileExistsByFullPath(generator::SrtmTile::GetPath(dir, generator::SrtmTile::GetBase(corner))))
      {
        CHECK(!isInner || allowAbsent, ("No heights for", corner));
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
          fn((size_t{kSamplesPerDegree} * lat + y) * cols + kSamplesPerDegree * lon + x, height);
        }
      }
    }
  }
}
}  // namespace

BlockHeights LoadHeights(std::string const & dir, terrain::GridBlock const & block)
{
  BlockHeights heights;
  heights.m_cols = block.m_width * kSamplesPerDegree + 1;
  heights.m_rows = block.m_height * kSamplesPerDegree + 1;
  heights.m_data.assign(size_t{heights.m_cols} * heights.m_rows, geometry::kInvalidAltitude);
  ForEachNode(dir, block, false /* allowAbsent */, [&](size_t i, Altitude height) { heights.m_data[i] = height; });
  return heights;
}

void AddDepths(std::string const & dir, terrain::GridBlock const & block, BlockHeights & heights)
{
  // The nodes of the sides come twice, a changed node is not zero the second time.
  auto const land = heights.m_data;
  ForEachNode(dir, block, true /* allowAbsent */, [&](size_t i, Altitude depth)
  {
    if (land[i] == 0)
      heights.m_data[i] = std::min<Altitude>(depth, 0);
  });
}
}  // namespace terrain_generator
