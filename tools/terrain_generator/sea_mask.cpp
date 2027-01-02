#include "tools/terrain_generator/sea_mask.hpp"

#include "tools/terrain_generator/heights.hpp"

#include "generator/feature_builder.hpp"

#include "geometry/mercator.hpp"
#include "geometry/rect2d.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <cmath>

namespace terrain_generator
{
namespace
{
double constexpr kNode = 1.0 / kSamplesPerDegree;

class TileFiller
{
public:
  TileFiller(terrain::GridBlock const & tile, uint32_t margin)
    : m_left(tile.m_left - margin * kNode)
    , m_side(SeaMask{margin, {}}.Side())
  {
    m_mask.m_margin = margin;
    m_mask.m_data.resize(size_t{m_side} * m_side);
    double const top = tile.m_bottom + 1 + margin * kNode;
    for (uint32_t row = 0; row < m_side; ++row)
      m_rows.push_back(mercator::LatToY(top - row * kNode));
    m_rect = {mercator::LonToX(m_left), m_rows.back(), mercator::LonToX(m_left + (m_side - 1) * kNode), m_rows.front()};
    m_crossings.resize(m_side);
  }

  void Add(feature::FeatureBuilder const & sea)
  {
    if (!m_rect.IsIntersect(sea.GetLimitRect()))
      return;

    for (auto const & ring : sea.GetGeometry())
      for (size_t i = 0; i < ring.size(); ++i)
        AddEdge(ring[i], ring[(i + 1) % ring.size()]);

    for (uint32_t row = 0; row < m_side; ++row)
    {
      auto & crossings = m_crossings[row];
      ASSERT_EQUAL(crossings.size() % 2, 0, ());
      std::sort(crossings.begin(), crossings.end());
      for (size_t i = 0; i + 1 < crossings.size(); i += 2)
      {
        auto const begin = m_mask.m_data.begin() + size_t{row} * m_side;
        std::fill(begin + GetColumn(crossings[i]), begin + GetColumn(crossings[i + 1]), 1);
      }
      crossings.clear();
    }
  }

  SeaMask && Finish() { return std::move(m_mask); }

private:
  // An edge has its southern end and has not its northern one, so a common vertex is counted once.
  void AddEdge(m2::PointD a, m2::PointD b)
  {
    if (a.y > b.y)
      std::swap(a, b);
    // Rows go down from the north.
    auto const first = std::partition_point(m_rows.begin(), m_rows.end(), [&b](double y) { return y >= b.y; });
    for (auto it = first; it != m_rows.end() && *it >= a.y; ++it)
      m_crossings[it - m_rows.begin()].push_back(a.x + (b.x - a.x) * (*it - a.y) / (b.y - a.y));
  }

  uint32_t GetColumn(double x) const
  {
    return static_cast<uint32_t>(
        std::clamp(std::ceil((mercator::XToLon(x) - m_left) / kNode), 0.0, static_cast<double>(m_side)));
  }

  double m_left;
  uint32_t m_side;
  std::vector<double> m_rows;
  std::vector<std::vector<double>> m_crossings;
  m2::RectD m_rect;
  SeaMask m_mask;
};
}  // namespace

uint32_t SeaMask::Side() const
{
  return kSamplesPerDegree + 1 + 2 * m_margin;
}

std::vector<SeaMask> BuildSeaMasks(std::string const & coastsPath, std::vector<terrain::GridBlock> const & tiles,
                                   uint32_t margin)
{
  std::vector<TileFiller> fillers;
  for (auto const & tile : tiles)
    fillers.emplace_back(tile, margin);

  feature::ForEachFeatureRawFormat(coastsPath, [&fillers](feature::FeatureBuilder && sea, uint64_t)
  {
    for (auto & filler : fillers)
      filler.Add(sea);
  });

  std::vector<SeaMask> masks;
  for (auto & filler : fillers)
    masks.push_back(filler.Finish());
  return masks;
}
}  // namespace terrain_generator
