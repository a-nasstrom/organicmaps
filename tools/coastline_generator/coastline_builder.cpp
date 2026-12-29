#include "tools/coastline_generator/coastline_builder.hpp"

#include "generator/coastlines_generator.hpp"
#include "generator/feature_builder.hpp"
#include "generator/feature_generator.hpp"

#include "geometry/mercator.hpp"

#include "coding/endianness.hpp"

#include "base/assert.hpp"
#include "base/exception.hpp"
#include "base/logging.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <unordered_map>

namespace coastline_generator
{
namespace
{
DECLARE_EXCEPTION(CoastlineException, RootException);

size_t constexpr kHeaderSize = 100;
int32_t constexpr kFileCode = 9994;
int32_t constexpr kPolyline = 3;

template <typename T>
T FromLittleEndian(char const * data)
{
  T value;
  std::memcpy(&value, data, sizeof(T));
  static_assert(std::endian::native == std::endian::little);
  return value;
}

int32_t FromBigEndian(char const * data)
{
  return static_cast<int32_t>(ReverseByteOrder(FromLittleEndian<uint32_t>(data)));
}

struct PointHash
{
  size_t operator()(m2::PointD const & p) const { return std::hash<double>()(p.x) * 31 + std::hash<double>()(p.y); }
};
using LineByStart = std::unordered_multimap<m2::PointD, size_t, PointHash>;

// About 10 meters: some islands of Fiji are cut 3 meters away from the meridian.
double constexpr kEdgeEps = 1e-4;

/// Position of a point on the border of the world, clockwise from the north-east corner: 0-1 is the 180th meridian to
/// the south, 2-3 is the -180th one to the north. Nothing for an inner point.
std::optional<double> GetEdgePosition(m2::PointD const & p)
{
  double const lat = std::clamp((90.0 - p.y) / 180.0, 0.0, 1.0);
  if (p.x >= 180.0 - kEdgeEps)
    return lat;
  if (p.x <= -180.0 + kEdgeEps)
    return 3.0 - lat;
  return {};
}

/// Positive for a counterclockwise ring.
double GetArea(Line const & ring)
{
  double area = 0;
  for (size_t i = 1; i < ring.size(); ++i)
    area += CrossProduct(ring[i - 1] - ring[0], ring[i] - ring[0]) / 2;
  return area;
}

m2::PointD GetCorner(int index)
{
  static std::array<m2::PointD, 4> constexpr kCorners = {
      {{180.0, 90.0}, {180.0, -90.0}, {-180.0, -90.0}, {-180.0, 90.0}}};
  return kCorners[index % 4];
}
}  // namespace

std::vector<Line> ReadShapefile(std::istream & stream)
{
  std::vector<char> buffer(kHeaderSize);
  if (!stream.read(buffer.data(), kHeaderSize) || FromBigEndian(buffer.data()) != kFileCode ||
      FromLittleEndian<int32_t>(buffer.data() + 32) != kPolyline)
  {
    MYTHROW(CoastlineException, ("Not a shapefile of lines"));
  }

  std::vector<Line> lines;
  std::array<char, 8> header;
  while (stream.read(header.data(), header.size()))
  {
    // The number of the record, then its size in 16-bit words: type, rect, counts of parts and points, starts of the
    // parts, points.
    size_t const size = static_cast<size_t>(FromBigEndian(header.data() + 4)) * 2;
    buffer.resize(size);
    if (!stream.read(buffer.data(), static_cast<std::streamsize>(size)))
      MYTHROW(CoastlineException, ("The shapefile is cut after", lines.size(), "lines"));
    if (size < 44 || FromLittleEndian<int32_t>(buffer.data()) != kPolyline)
      continue;

    size_t const partsCount = FromLittleEndian<uint32_t>(buffer.data() + 36);
    size_t const pointsCount = FromLittleEndian<uint32_t>(buffer.data() + 40);
    char const * const points = buffer.data() + 44 + partsCount * 4;
    CHECK_EQUAL(size, 44 + partsCount * 4 + pointsCount * 16, (lines.size()));
    for (size_t part = 0; part < partsCount; ++part)
    {
      size_t const begin = FromLittleEndian<uint32_t>(buffer.data() + 44 + part * 4);
      size_t const end =
          part + 1 == partsCount ? pointsCount : FromLittleEndian<uint32_t>(buffer.data() + 48 + part * 4);
      Line line;
      line.reserve(end - begin);
      for (size_t i = begin; i < end; ++i)
        line.emplace_back(FromLittleEndian<double>(points + i * 16), FromLittleEndian<double>(points + i * 16 + 8));
      if (line.size() > 1)
        lines.push_back(std::move(line));
    }
  }
  if (stream.gcount() != 0)
    MYTHROW(CoastlineException, ("The shapefile is cut after", lines.size(), "lines"));
  return lines;
}

std::vector<Line> JoinToRings(std::vector<Line> && lines)
{
  LineByStart starts, ends;
  starts.reserve(lines.size());
  ends.reserve(lines.size());
  for (size_t i = 0; i < lines.size(); ++i)
  {
    starts.emplace(lines[i].front(), i);
    ends.emplace(lines[i].back(), i);
  }

  std::vector<Line> rings, open;
  std::vector<bool> used(lines.size());
  auto const join = [&](size_t i)
  {
    Line chain;
    while (true)
    {
      used[i] = true;
      chain.insert(chain.end(), lines[i].begin() + (chain.empty() ? 0 : 1), lines[i].end());
      Line().swap(lines[i]);
      if (chain.front() == chain.back())
        break;
      auto const [first, last] = starts.equal_range(chain.back());
      auto const next = std::find_if(first, last, [&](auto const & item) { return !used[item.second]; });
      if (next == last)
        break;
      i = next->second;
    }
    (chain.front() == chain.back() ? rings : open).push_back(std::move(chain));
  };

  // The lines that nothing leads to go first, to get whole open chains.
  for (size_t i = 0; i < lines.size(); ++i)
    if (!used[i] && !ends.contains(lines[i].front()))
      join(i);
  for (size_t i = 0; i < lines.size(); ++i)
    if (!used[i])
      join(i);

  double area = 0;
  for (auto const & ring : rings)
    area += GetArea(ring);
  if (area > 0)
    MYTHROW(CoastlineException, ("The land must be to the right of the coast"));

  // Go along the edge of the world from the end of a chain, the land is to the right, to the nearest start.
  struct Item
  {
    double m_start, m_end;
    bool m_used = false;
  };
  std::vector<Item> items;
  for (auto const & chain : open)
  {
    auto const start = GetEdgePosition(chain.front());
    auto const end = GetEdgePosition(chain.back());
    if (!start || !end)
      MYTHROW(CoastlineException, ("The coast has a gap", chain.front(), chain.back(), "points:", chain.size()));
    items.push_back({*start, *end});
  }
  for (size_t i = 0; i < open.size(); ++i)
  {
    if (items[i].m_used)
      continue;
    Line ring = std::move(open[i]);
    items[i].m_used = true;
    double pos = items[i].m_end;
    while (true)
    {
      size_t next = i;
      auto const distance = [&](size_t k) { return std::fmod(items[k].m_start - pos + 4.0, 4.0); };
      for (size_t k = 0; k < open.size(); ++k)
        if (!items[k].m_used && distance(k) < distance(next))
          next = k;
      double const target = pos + distance(next);
      for (int corner = static_cast<int>(std::floor(pos)) + 1; corner < target; ++corner)
        ring.push_back(GetCorner(corner));
      if (next == i)
        break;
      items[next].m_used = true;
      ring.insert(ring.end(), open[next].begin(), open[next].end());
      pos = items[next].m_end;
    }
    ring.push_back(ring.front());
    rings.push_back(std::move(ring));
  }
  return rings;
}

void BuildSea(std::vector<Line> && rings, size_t threadsCount, std::string const & geomPath,
              std::string const & rawGeomPath)
{
  CoastlineFeaturesGenerator generator;
  for (auto & ring : rings)
  {
    if (ring.size() < 4)
      continue;
    for (auto & p : ring)
      p = mercator::FromLatLon(std::clamp(p.y, ms::LatLon::kMinLat, ms::LatLon::kMaxLat), p.x);
    feature::FeatureBuilder fb;
    fb.AddPolygon(std::move(ring));
    fb.SetArea();
    generator.AddRegionToTree(fb);
  }
  rings.clear();

  auto const features = generator.GetFeatures(threadsCount);
  feature::FeaturesAndRawGeometryCollector collector(geomPath, rawGeomPath);
  for (auto const & fb : features)
    collector.Collect(fb);
  LOG(LINFO, ("Sea cells:", features.size()));
}
}  // namespace coastline_generator
