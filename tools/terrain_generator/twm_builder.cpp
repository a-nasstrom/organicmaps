#include "tools/terrain_generator/twm_builder.hpp"

#include "tools/terrain_generator/geometry_encoder.hpp"
#include "tools/terrain_generator/raster_encoder.hpp"
#include "tools/terrain_generator/tin_builder.hpp"

#include "terrain/raster_patch.hpp"
#include "terrain/terrain_reader.hpp"

#include "indexer/cell_coverer.hpp"
#include "indexer/cell_value_pair.hpp"
#include "indexer/interval_index_builder.hpp"

#include "coding/files_container.hpp"
#include "coding/writer.hpp"

#include "geometry/mercator.hpp"

#include "base/logging.hpp"
#include "base/thread_pool_computational.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <thread>
#include <unordered_map>

namespace terrain_generator
{
namespace
{
using terrain::FeatureRecord;
using terrain::MeshGrid;
using terrain::RasterRecord;
using terrain::TwmHeader;
using Bytes = std::vector<uint8_t>;

// The scales and the errors of the ready files.
TwmHeader::Geometry constexpr kGeometries[] = {{12, 50000}, {14, 20000}, {17, 5000}};
size_t constexpr kGeometriesCount = std::size(kGeometries);
// The mesh the features are cut by.
size_t constexpr kMainGeometry = 1;
size_t constexpr kMaxFeatureTriangles = 3000;
size_t constexpr kIndexCells = 16;

template <typename Fn>
void ForEachParallel(size_t count, Fn && fn)
{
  base::ComputationalThreadPool pool(std::max(1u, std::thread::hardware_concurrency()));
  std::vector<std::future<void>> results;
  for (size_t i = 0; i < count; ++i)
    results.push_back(pool.Submit([&fn, i] { fn(i); }));
  for (auto & result : results)
    result.get();
}

MeshGrid MakeGrid(terrain::GridBlock const & block)
{
  // Every node is projected from its global number, so the same meridian is the same number in all the files.
  double constexpr kSamples = kSamplesPerDegree;
  MeshGrid grid;
  for (int i = 0; i <= block.m_width * static_cast<int>(kSamplesPerDegree); ++i)
  {
    double const lon = (block.m_left * static_cast<int>(kSamplesPerDegree) + i) / kSamples;
    grid.m_colX.push_back(PointDToPointU(mercator::FromLatLon(0, lon), terrain::kTerrainCoordBits).x);
  }
  for (int i = 0; i <= block.m_height * static_cast<int>(kSamplesPerDegree); ++i)
  {
    double const lat = (block.m_bottom * static_cast<int>(kSamplesPerDegree) + i) / kSamples;
    grid.m_rowY.push_back(PointDToPointU(mercator::FromLatLon(lat, 0), terrain::kTerrainCoordBits).y);
  }
  return grid;
}

template <typename Sink>
void WriteAxis(Sink & sink, std::vector<uint32_t> const & axis)
{
  WriteVarUint(sink, axis[0]);
  int64_t step = int64_t{axis[1]} - axis[0];
  WriteVarUint(sink, static_cast<uint32_t>(step));
  for (size_t i = 2; i < axis.size(); ++i)
  {
    int64_t const next = int64_t{axis[i]} - axis[i - 1];
    CHECK_GREATER(next, 0, (i));
    WriteVarInt(sink, next - step);
    step = next;
  }
}

template <typename Sink>
void WriteGrid(Sink & sink, MeshGrid const & grid, terrain::GridBlock const & block)
{
  WriteVarInt(sink, block.m_bottom * static_cast<int32_t>(kSamplesPerDegree));
  WriteVarInt(sink, block.m_left * static_cast<int32_t>(kSamplesPerDegree));
  WriteVarUint(sink, kSamplesPerDegree);
  WriteVarUint(sink, grid.GetMax().x);
  WriteVarUint(sink, grid.GetMax().y);
  WriteAxis(sink, grid.m_rowY);
  WriteAxis(sink, grid.m_colX);
}

// The meshes of the 1 degree tiles, equal along their common sides.
std::vector<Triangle> BuildMesh(BlockHeights const & heights, terrain::GridBlock const & block, double maxError)
{
  std::vector<std::vector<Triangle>> tiles(block.m_width * block.m_height);
  ForEachParallel(tiles.size(), [&](size_t i)
  {
    auto const x = static_cast<uint32_t>(i % block.m_width) * kSamplesPerDegree;
    auto const y = static_cast<uint32_t>(i / block.m_width) * kSamplesPerDegree;
    tiles[i] = BuildTin(heights.View(x, y, kSamplesPerDegree + 1, kSamplesPerDegree + 1), maxError);
    for (auto & triangle : tiles[i])
      for (auto & point : triangle)
        point += m2::PointU(x, y);
  });
  std::vector<Triangle> result;
  for (auto const & tile : tiles)
    result.insert(result.end(), tile.begin(), tile.end());
  return result;
}

// The one cell wide strip between the block sides and the raster patches. The outer line is simplified like the
// sides of the meshes, the inner one has all the raster nodes.
std::vector<Triangle> BuildRim(BlockHeights const & heights, double maxError)
{
  uint32_t const right = heights.m_cols - 1, top = heights.m_rows - 1;
  std::vector<Triangle> result;
  // |getPoint| maps the position along the side and the distance from it, the inner nodes are to the left.
  auto const addSide = [&](uint32_t length, bool reversed, auto && getPoint)
  {
    std::vector<uint32_t> outer = {0};
    std::vector<Altitude> line;
    for (uint32_t begin = 0; begin < length; begin += kSamplesPerDegree)
    {
      line.clear();
      for (uint32_t i = 0; i <= kSamplesPerDegree; ++i)
      {
        // Always from the south or from the west: the neighbor block walks its side the other way.
        uint32_t const along = begin + i;
        auto const p = getPoint(reversed ? length - along : along, 0);
        line.push_back(heights.View().Get(p.x, p.y));
      }
      auto const kept = SimplifyLine(line, maxError);
      for (size_t i = 1; i < kept.size(); ++i)
        outer.push_back(begin + kept[i]);
    }
    if (reversed)
    {
      std::reverse(outer.begin(), outer.end());
      for (auto & position : outer)
        position = length - position;
    }

    uint32_t inner = 1;
    size_t i = 0;
    while (i + 1 < outer.size() || inner < length - 1)
    {
      bool const moveInner = i + 1 == outer.size() || (inner < length - 1 && inner + 1 <= outer[i + 1]);
      if (moveInner)
      {
        result.push_back({getPoint(outer[i], 0), getPoint(inner + 1, 1), getPoint(inner, 1)});
        ++inner;
      }
      else
      {
        result.push_back({getPoint(outer[i], 0), getPoint(outer[i + 1], 0), getPoint(inner, 1)});
        ++i;
      }
    }
  };
  addSide(right, false, [](uint32_t i, uint32_t d) { return m2::PointU(i, d); });
  addSide(top, false, [right](uint32_t i, uint32_t d) { return m2::PointU(right - d, i); });
  addSide(right, true, [right, top](uint32_t i, uint32_t d) { return m2::PointU(right - i, top - d); });
  addSide(top, true, [top](uint32_t i, uint32_t d) { return m2::PointU(d, top - i); });
  return result;
}

// Halves the main mesh until its parts are small, and the other meshes by the same lines.
class FeaturesSplitter
{
public:
  using Meshes = std::array<std::vector<Triangle>, kGeometriesCount>;

  explicit FeaturesSplitter(Meshes && meshes) { Split(std::move(meshes)); }

  std::vector<Meshes> m_features;

private:
  static uint32_t Center(Triangle const & t, bool byX)
  {
    return byX ? t[0].x + t[1].x + t[2].x : t[0].y + t[1].y + t[2].y;
  }

  void Split(Meshes && meshes)
  {
    auto & main = meshes[kMainGeometry];
    if (main.size() <= kMaxFeatureTriangles)
    {
      m_features.push_back(std::move(meshes));
      return;
    }
    uint32_t min[2] = {UINT32_MAX, UINT32_MAX}, max[2] = {0, 0};
    for (auto const & t : main)
    {
      for (size_t axis = 0; axis < 2; ++axis)
      {
        min[axis] = std::min(min[axis], Center(t, axis == 0));
        max[axis] = std::max(max[axis], Center(t, axis == 0));
      }
    }
    bool const byX = max[0] - min[0] >= max[1] - min[1];
    auto const middle = main.begin() + main.size() / 2;
    std::nth_element(main.begin(), middle, main.end(),
                     [byX](auto const & l, auto const & r) { return Center(l, byX) < Center(r, byX); });
    uint32_t const border = Center(*middle, byX);

    Meshes first, second;
    for (size_t g = 0; g < meshes.size(); ++g)
    {
      for (auto const & t : meshes[g])
        (Center(t, byX) < border ? first : second)[g].push_back(t);
      meshes[g] = {};
    }
    CHECK(!first[kMainGeometry].empty(), ());
    Split(std::move(first));
    Split(std::move(second));
  }
};

template <typename Record>
uint64_t GetOrder(Record const & record, m2::RectD const & rect)
{
  UNUSED_VALUE(record);
  auto const center = rect.Center();
  return CellIdConverter<mercator::Bounds, RectId>::ToCellId(center.x, center.y).ToInt64(terrain::kCellDepth);
}

// Offsets of the records by the cells of their rects, the reader walks them in Reader::ReadTin.
Bytes BuildIndex(std::vector<std::pair<m2::RectD, uint32_t>> const & records)
{
  std::vector<covering::CellValuePair<uint32_t>> cells;
  for (auto const & [rect, offset] : records)
  {
    std::vector<RectId> ids;
    CoverRect<mercator::Bounds, RectId>(rect, kIndexCells, terrain::kCellDepth - 1, ids);
    for (auto const & id : ids)
      cells.emplace_back(id.ToInt64(terrain::kCellDepth), offset);
  }
  std::sort(cells.begin(), cells.end());
  Bytes result;
  MemWriter<Bytes> writer(result);
  BuildIntervalIndex(cells.begin(), cells.end(), writer, RectId::DEPTH_LEVELS * 2 + 1);
  return result;
}

struct Feature
{
  FeatureRecord m_record;
  uint64_t m_order = 0;
  std::array<size_t, kGeometriesCount> m_trianglesCount = {};
  std::array<std::vector<Token>, kGeometriesCount> m_tokens;
};

Feature MakeFeature(FeaturesSplitter::Meshes const & meshes, BlockHeights const & heights, MeshGrid const & grid)
{
  Feature feature;
  std::array<FeatureMesh, kGeometriesCount> encoded;
  m2::PointU min(UINT32_MAX, UINT32_MAX), max(0, 0);
  int minAltitude = std::numeric_limits<Altitude>::max(), maxAltitude = std::numeric_limits<Altitude>::min();
  for (size_t g = 0; g < meshes.size(); ++g)
  {
    std::unordered_map<uint64_t, uint32_t> vertices;
    auto & mesh = encoded[g];
    for (auto const & triangle : meshes[g])
    {
      for (auto const & p : triangle)
      {
        auto const [it, added] = vertices.emplace(terrain::impl::PointKey(p), mesh.m_lattice.size());
        mesh.m_triangles.push_back(it->second);
        if (!added)
          continue;
        auto const altitude = heights.View().Get(p.x, p.y);
        mesh.m_lattice.push_back(p);
        mesh.m_altitudes.push_back(altitude);
        min = {std::min(min.x, p.x), std::min(min.y, p.y)};
        max = {std::max(max.x, p.x), std::max(max.y, p.y)};
        minAltitude = std::min<int>(minAltitude, altitude);
        maxAltitude = std::max<int>(maxAltitude, altitude);
      }
    }
  }
  auto & record = feature.m_record;
  record.m_rectLB = grid.GetPoint(min);
  record.m_rectRT = grid.GetPoint(max);
  record.m_minAltitude = static_cast<Altitude>(minAltitude);
  record.m_maxAltitude = static_cast<Altitude>(maxAltitude);
  record.m_geomOffsets.resize(kGeometriesCount);
  feature.m_order = GetOrder(record, record.GetRect(terrain::kTerrainCoordBits));
  for (size_t g = 0; g < meshes.size(); ++g)
  {
    feature.m_trianglesCount[g] = meshes[g].size();
    feature.m_tokens[g] = EncodeChains(encoded[g], grid.GetMax(), record.m_minAltitude);
  }
  return feature;
}

void WriteFeatures(FilesContainerW & container, TwmHeader const & header, std::vector<Feature> & features)
{
  Bytes freqs;
  MemWriter<Bytes> freqsWriter(freqs);
  for (size_t g = 0; g < kGeometriesCount; ++g)
  {
    TokenCoder coder;
    for (auto const & feature : features)
      coder.Count(feature.m_tokens[g]);
    coder.Build();
    coder.WriteTables(freqsWriter);

    Bytes geometry;
    for (auto & feature : features)
    {
      feature.m_record.m_geomOffsets[g] = geometry.size();
      coder.Write(feature.m_trianglesCount[g], feature.m_tokens[g], geometry);
    }
    container.Write(geometry, terrain::GetGeometryTag(g));
  }
  container.Write(freqs, terrain::kFreqTag);

  Bytes records;
  MemWriter<Bytes> writer(records);
  std::vector<std::pair<m2::RectD, uint32_t>> rects;
  for (auto const & feature : features)
  {
    rects.emplace_back(feature.m_record.GetRect(header.m_coordBits), static_cast<uint32_t>(writer.Pos()));
    SerializeFeatureRecord(writer, feature.m_record, header);
  }
  container.Write(records, terrain::kFeaturesTag);
  container.Write(BuildIndex(rects), terrain::kIndexTag);
}

struct Patch
{
  RasterRecord m_record;
  Bytes m_payload;
  uint64_t m_order = 0;
};

std::vector<Patch> BuildPatches(BlockHeights const & heights, MeshGrid const & grid, uint32_t maxError)
{
  auto const cells = [](size_t nodes) { return (nodes - 3 - 1) / terrain::kMaxRasterCells + 1; };
  std::vector<Patch> patches(cells(grid.m_colX.size()) * cells(grid.m_rowY.size()));
  ForEachParallel(patches.size(), [&](size_t i)
  {
    auto & record = patches[i].m_record;
    record.m_patchIndex = static_cast<uint32_t>(i);
    auto const rect = record.GetGridRect(grid);
    std::vector<Altitude> nodes;
    for (uint32_t y = rect.minY(); y <= rect.maxY(); ++y)
      for (uint32_t x = rect.minX(); x <= rect.maxX(); ++x)
        nodes.push_back(heights.View().Get(x, y));
    auto const [min, max] = std::minmax_element(nodes.begin(), nodes.end());
    record.m_minAltitude = *min;
    record.m_maxAltitude = *max;
    auto payload = EncodeRaster(nodes, rect.SizeX(), rect.SizeY(), maxError);
    record.m_codec = payload.m_codec;
    patches[i].m_payload = std::move(payload.m_bytes);
    patches[i].m_order = GetOrder(record, record.GetRect(grid, terrain::kTerrainCoordBits));
  });
  std::sort(patches.begin(), patches.end(), [](auto const & l, auto const & r) { return l.m_order < r.m_order; });
  return patches;
}

void WritePatches(FilesContainerW & container, MeshGrid const & grid, std::vector<Patch> & patches)
{
  Bytes records, data;
  MemWriter<Bytes> writer(records);
  std::vector<std::pair<m2::RectD, uint32_t>> rects;
  for (auto & patch : patches)
  {
    auto & record = patch.m_record;
    record.m_dataOffset = static_cast<uint32_t>(data.size());
    record.m_dataLength = static_cast<uint32_t>(patch.m_payload.size());
    data.insert(data.end(), patch.m_payload.begin(), patch.m_payload.end());
    rects.emplace_back(record.GetRect(grid, terrain::kTerrainCoordBits), static_cast<uint32_t>(writer.Pos()));
    SerializeRasterRecord(writer, record);
  }
  container.Write(records, terrain::kRasterFeaturesTag);
  container.Write(data, terrain::kRasterDataTag);
  container.Write(BuildIndex(rects), terrain::kRasterIndexTag);
}
}  // namespace

void BuildTwm(BlockHeights const & heights, terrain::GridBlock const & block, uint32_t rasterMaxError,
              std::string const & path)
{
  auto const grid = MakeGrid(block);
  CHECK(grid.m_colX.size() == heights.m_cols && grid.m_rowY.size() == heights.m_rows, ());

  FeaturesSplitter::Meshes meshes;
  for (size_t g = 0; g + 1 < kGeometriesCount; ++g)
  {
    meshes[g] = BuildMesh(heights, block, kGeometries[g].m_maxErrorMm / 1000.0);
    LOG(LINFO, ("Geometry", g, "triangles:", meshes[g].size()));
  }
  meshes.back() = BuildRim(heights, kGeometries[kGeometriesCount - 1].m_maxErrorMm / 1000.0);

  FeaturesSplitter splitter(std::move(meshes));
  std::vector<Feature> features(splitter.m_features.size());
  ForEachParallel(features.size(), [&](size_t i) { features[i] = MakeFeature(splitter.m_features[i], heights, grid); });
  std::sort(features.begin(), features.end(), [](auto const & l, auto const & r) { return l.m_order < r.m_order; });
  auto patches = BuildPatches(heights, grid, rasterMaxError);
  LOG(LINFO, ("Features:", features.size(), "patches:", patches.size()));

  TwmHeader header;
  header.m_version = terrain::kTwmVersion;
  header.m_geometries.assign(std::begin(kGeometries), std::end(kGeometries));
  header.m_limitLB = grid.GetPoint({0, 0});
  header.m_limitRT = grid.GetPoint(grid.GetMax());
  header.m_rasterPatchCount = static_cast<uint32_t>(patches.size());

  FilesContainerW container(path);
  Bytes section;
  {
    MemWriter<Bytes> writer(section);
    header.Serialize(writer);
  }
  container.Write(section, terrain::kHeaderTag);
  section.clear();
  {
    MemWriter<Bytes> writer(section);
    WriteGrid(writer, grid, block);
  }
  container.Write(section, terrain::kGridTag);
  WriteFeatures(container, header, features);
  WritePatches(container, grid, patches);
}

bool CheckTwm(BlockHeights const & heights, terrain::GridBlock const & block, std::string const & path)
{
  terrain::Reader const reader(path);
  auto const & header = reader.GetHeader();
  // The file can be larger than the block.
  auto const southWest = mercator::ToLatLon(header.GetLimitRect().LeftBottom());
  auto const northEast = mercator::ToLatLon(header.GetLimitRect().RightTop());
  terrain::GridBlock file;
  file.m_left = static_cast<int>(std::lround(southWest.m_lon));
  file.m_bottom = static_cast<int>(std::lround(southWest.m_lat));
  file.m_width = static_cast<int>(std::lround(northEast.m_lon)) - file.m_left;
  file.m_height = static_cast<int>(std::lround(northEast.m_lat)) - file.m_bottom;
  bool const isSameBlock = file.m_left == block.m_left && file.m_bottom == block.m_bottom &&
                           file.m_width == block.m_width && file.m_height == block.m_height;
  auto const grid = MakeGrid(file);
  // The numbers of the nodes are from the corner of the block.
  int64_t const left = int64_t{kSamplesPerDegree} * (block.m_left - file.m_left);
  int64_t const bottom = int64_t{kSamplesPerDegree} * (block.m_bottom - file.m_bottom);
  auto const node = [](std::vector<uint32_t> const & axis, uint32_t value)
  {
    auto const it = std::lower_bound(axis.begin(), axis.end(), value);
    CHECK(it != axis.end() && *it == value, ("Not a node of the grid", value));
    return static_cast<int64_t>(it - axis.begin());
  };

  bool isWhole = true;
  for (size_t g = 0; g < header.m_geometries.size(); ++g)
  {
    terrain::TerrainData data;
    reader.ReadTerrain(block.GetRectMercator(), g, data);

    // Twice the covered cells and the differences with the source heights.
    int64_t area = 0;
    std::vector<size_t> histogram(1 << 16);
    std::vector<bool> covered(heights.m_data.size());
    double sum = 0;
    size_t sunk = 0;
    auto const add = [&](int64_t x, int64_t y, double height)
    {
      if (x < 0 || y < 0 || x >= heights.m_cols || y >= heights.m_rows)
        return;
      size_t const i = y * heights.m_cols + x;
      if (covered[i])
        return;
      covered[i] = true;
      double const difference = height - heights.m_data[i];
      sum += difference;
      ++histogram[static_cast<size_t>(std::ceil(std::abs(difference) - 1e-6))];
      sunk += height < 0 && IsSea(heights.View(), x, y);
    };

    auto const & points = data.m_mesh.GetPoints();
    std::vector<m2::PointI64> nodes;
    for (size_t i = 0; i < points.size(); ++i)
    {
      auto const p = data.m_mesh.GetPointU(i);
      nodes.emplace_back(node(grid.m_colX, p.x) - left, node(grid.m_rowY, p.y) - bottom);
    }
    auto const & triangles = data.m_mesh.GetTriangles();
    auto const & altitudes = data.m_mesh.GetAltitudes();
    for (size_t i = 0; i < triangles.size(); i += 3)
    {
      auto const a = nodes[triangles[i]], b = nodes[triangles[i + 1]], c = nodes[triangles[i + 2]];
      auto const cross = [](auto const & p, auto const & q, auto const & r)
      { return (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x); };
      int64_t const twice = cross(a, b, c);
      if (twice <= 0)
      {
        LOG(LWARNING, ("Bad triangle", a, b, c));
        isWhole = false;
        continue;
      }
      area += twice;
      auto const [minX, maxX] = std::minmax({a.x, b.x, c.x});
      auto const [minY, maxY] = std::minmax({a.y, b.y, c.y});
      for (int64_t y = minY; y <= maxY; ++y)
      {
        for (int64_t x = minX; x <= maxX; ++x)
        {
          m2::PointI64 const p(x, y);
          int64_t const wa = cross(b, c, p), wb = cross(c, a, p), wc = cross(a, b, p);
          if (wa >= 0 && wb >= 0 && wc >= 0)
          {
            add(x, y,
                (double(wa) * altitudes[triangles[i]] + double(wb) * altitudes[triangles[i + 1]] +
                 double(wc) * altitudes[triangles[i + 2]]) /
                    twice);
          }
        }
      }
    }
    for (auto const & patch : data.m_rasterPatches)
    {
      area += int64_t{2} * patch.CellsX() * patch.CellsY();
      auto const x0 = node(grid.m_colX, patch.m_columns.front()) - left;
      auto const y0 = node(grid.m_rowY, patch.m_rows.front()) - bottom;
      for (size_t i = 0; i < patch.m_heights.size(); ++i)
        add(x0 + i % patch.m_columns.size(), y0 + i / patch.m_columns.size(), patch.m_heights[i]);
    }

    int64_t const expected = int64_t{2} * (heights.m_cols - 1) * (heights.m_rows - 1);
    auto const count = static_cast<size_t>(std::count(covered.begin(), covered.end(), true));
    isWhole = isWhole && count == covered.size() && (area == expected || !isSameBlock);
    auto const percentile = [&](double part)
    {
      size_t rest = static_cast<size_t>(part * count);
      size_t i = 0;
      while (i + 1 < histogram.size() && rest >= histogram[i])
        rest -= histogram[i++];
      return i;
    };
    size_t max = histogram.size() - 1;
    while (max > 0 && histogram[max] == 0)
      --max;
    LOG(LINFO, ("Geometry", g, "triangles:", triangles.size() / 3, "patches:", data.m_rasterPatches.size(),
                "area:", double(area) / expected, "nodes:", double(count) / covered.size(), "mean:", sum / count,
                "difference 50%:", percentile(0.5), "90%:", percentile(0.9), "99%:", percentile(0.99), "max:", max,
                "sea below zero:", sunk));
  }
  return isWhole;
}
}  // namespace terrain_generator
