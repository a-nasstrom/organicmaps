#include "testing/testing.hpp"

#include "tools/terrain_generator/geometry_encoder.hpp"
#include "tools/terrain_generator/heights.hpp"
#include "tools/terrain_generator/raster_encoder.hpp"
#include "tools/terrain_generator/sea_mask.hpp"
#include "tools/terrain_generator/tin_builder.hpp"
#include "tools/terrain_generator/twm_builder.hpp"

#include "generator/feature_builder.hpp"

#include "indexer/classificator.hpp"
#include "indexer/classificator_loader.hpp"

#include "platform/platform.hpp"
#include "platform/platform_tests_support/scoped_dir.hpp"
#include "platform/platform_tests_support/scoped_file.hpp"

#include "coding/file_writer.hpp"
#include "coding/reader.hpp"
#include "coding/writer.hpp"
#include "coding/zip_creator.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <random>

namespace terrain_generator_tests
{
using namespace terrain_generator;

std::vector<Altitude> MakeHills(uint32_t cols, uint32_t rows, double height)
{
  std::mt19937 random(7);
  std::vector<Altitude> heights;
  for (uint32_t y = 0; y < rows; ++y)
    for (uint32_t x = 0; x < cols; ++x)
      heights.push_back(
          static_cast<Altitude>(height * (std::sin(x * 0.05) * std::cos(y * 0.07) + 0.01 * (random() % 9))));
  return heights;
}

// Every triangle is CCW, together they cover the grid once, and no inner node is farther than |maxError|.
void CheckTin(HeightsView const & heights, std::vector<Triangle> const & triangles, double maxError)
{
  int64_t area = 0;
  for (auto const & [a, b, c] : triangles)
  {
    auto const cross = [](m2::PointI64 const & p, m2::PointI64 const & q, m2::PointI64 const & r)
    { return (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x); };
    m2::PointI64 const pa(a), pb(b), pc(c);
    int64_t const twice = cross(pa, pb, pc);
    TEST_GREATER(twice, 0, (a, b, c));
    area += twice;
    for (int64_t y = std::min({pa.y, pb.y, pc.y}); y <= std::max({pa.y, pb.y, pc.y}); ++y)
    {
      for (int64_t x = std::min({pa.x, pb.x, pc.x}); x <= std::max({pa.x, pb.x, pc.x}); ++x)
      {
        m2::PointI64 const p(x, y);
        double const wa = cross(pb, pc, p), wb = cross(pc, pa, p), wc = cross(pa, pb, p);
        if (wa < 0 || wb < 0 || wc < 0)
          continue;
        double const height =
            (wa * heights.Get(a.x, a.y) + wb * heights.Get(b.x, b.y) + wc * heights.Get(c.x, c.y)) / twice;
        TEST_LESS_OR_EQUAL(std::abs(height - heights.Get(x, y)), maxError + 0.01, (x, y));
      }
    }
  }
  TEST_EQUAL(area, int64_t{2} * (heights.m_cols - 1) * (heights.m_rows - 1), ());
}

UNIT_TEST(TerrainGenerator_SimplifyLine)
{
  TEST_EQUAL(SimplifyLine(std::vector<Altitude>{5, 5, 5, 5}, 1), (std::vector<uint32_t>{0, 3}), ());
  TEST_EQUAL(SimplifyLine(std::vector<Altitude>{0, 1, 2, 3, 4}, 0), (std::vector<uint32_t>{0, 4}), ());
  TEST_EQUAL(SimplifyLine(std::vector<Altitude>{0, 0, 10, 0, 0}, 3), (std::vector<uint32_t>{0, 1, 2, 3, 4}), ());
  TEST_EQUAL(SimplifyLine(std::vector<Altitude>{0, 0, 10, 0, 0}, 10), (std::vector<uint32_t>{0, 4}), ());
}

UNIT_TEST(TerrainGenerator_Tin)
{
  std::vector<Altitude> const flat(20 * 10, 7);
  TEST_EQUAL(BuildTin({flat.data(), 20, 20, 10}, 1).size(), 2, ());

  auto const hills = MakeHills(120, 90, 300);
  HeightsView const view{hills.data(), 120, 120, 90};
  size_t previous = 0;
  for (double const maxError : {50.0, 20.0, 5.0, 0.0})
  {
    auto const triangles = BuildTin(view, maxError);
    CheckTin(view, triangles, maxError);
    TEST_GREATER(triangles.size(), previous, (maxError));
    previous = triangles.size();
  }
}

// The flat sea next to a coast which is a bit below zero, both in a mesh and in a raster patch.
UNIT_TEST(TerrainGenerator_FlatSea)
{
  uint32_t constexpr kSide = 65;
  std::mt19937 random(5);
  std::vector<Altitude> heights(kSide * kSide, 0);
  for (uint32_t y = 0; y < kSide; ++y)
    for (uint32_t x = 40 + y / 8; x < kSide; ++x)
      heights[y * kSide + x] = static_cast<Altitude>(random() % 9) - 4;
  HeightsView const view{heights.data(), kSide, kSide, kSide};
  for (double const maxError : {10.0, 2.0})
  {
    auto const triangles = BuildTin(view, maxError);
    CheckTin(view, triangles, maxError);
    for (auto const & [a, b, c] : triangles)
    {
      auto const middle = (m2::PointD(a) + m2::PointD(b) + m2::PointD(c)) / 3.0;
      if (middle.x < 38)
        TEST_GREATER_OR_EQUAL(view.Get(a.x, a.y) + view.Get(b.x, b.y) + view.Get(c.x, c.y), 0, (a, b, c));
    }
  }
  TEST_EQUAL(SimplifyLine(std::vector<Altitude>{0, 0, 0, 0, -4}, 5), (std::vector<uint32_t>{0, 2, 4}), ());

  auto const payload = EncodeRaster(heights, kSide - 1, kSide - 1, 3);
  auto const [min, max] = std::minmax_element(heights.begin(), heights.end());
  terrain::RasterRecord record;
  record.m_codec = payload.m_codec;
  record.m_minAltitude = *min;
  record.m_maxAltitude = *max;
  auto const decoded = DecodeRasterPayload(record, payload.m_bytes, kSide - 1, kSide - 1);
  for (size_t i = 0; i < heights.size(); ++i)
    if (IsSea(view, i % kSide, i / kSide))
      TEST_EQUAL(decoded[i], 0, (i));
  TEST(IsSea(view, 0, 0), ());
  TEST(!IsSea(view, 39, 0), ("It has the coast next to it"));
}

// The neighbor meshes have the same vertices on their common side.
UNIT_TEST(TerrainGenerator_TinCommonSide)
{
  auto const hills = MakeHills(101, 50, 300);
  auto const side = [](std::vector<Triangle> const & triangles, uint32_t x)
  {
    std::vector<uint32_t> result;
    for (auto const & triangle : triangles)
      for (auto const & p : triangle)
        if (p.x == x)
          result.push_back(p.y);
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
  };
  auto const left = side(BuildTin({hills.data(), 101, 51, 50}, 10), 50);
  TEST_GREATER(left.size(), 2, ());
  TEST_EQUAL(left, side(BuildTin({hills.data() + 50, 101, 51, 50}, 10), 0), ());
}

UNIT_TEST(TerrainGenerator_Raster)
{
  std::mt19937 random(3);
  for (auto const [cellsX, cellsY] : {std::pair{128u, 128u}, {128u, 14u}, {1u, 1u}, {14u, 128u}})
  {
    for (int const kind : {0, 1, 2})
    {
      auto heights = MakeHills(cellsX + 1, cellsY + 1, kind == 0 ? 0 : 800);
      if (kind == 2)
        for (auto & height : heights)
          height = static_cast<Altitude>(random() % 9000 - 400);
      for (uint32_t const maxError : {1, 3})
      {
        auto const payload = EncodeRaster(heights, cellsX, cellsY, maxError);
        auto const [min, max] = std::minmax_element(heights.begin(), heights.end());
        terrain::RasterRecord record;
        record.m_codec = payload.m_codec;
        record.m_minAltitude = *min;
        record.m_maxAltitude = *max;
        auto const decoded = DecodeRasterPayload(record, payload.m_bytes, cellsX, cellsY);
        TEST_EQUAL(decoded.size(), heights.size(), ());
        for (uint32_t i = 0; i < heights.size(); ++i)
        {
          uint32_t const x = i % (cellsX + 1), y = i / (cellsX + 1);
          bool const isSide = x == 0 || y == 0 || x == cellsX || y == cellsY;
          TEST_LESS_OR_EQUAL(std::abs(decoded[i] - heights[i]), isSide ? 0 : static_cast<int>(maxError), (x, y, kind));
        }
      }
    }
  }
}

// Decoding with the reader of the app gives the same triangles, separate parts and a hole included.
UNIT_TEST(TerrainGenerator_Geometry)
{
  uint32_t constexpr kCols = 60, kRows = 40;
  auto const hills = MakeHills(kCols, kRows, 500);
  auto triangles = BuildTin({hills.data(), kCols, kCols, kRows}, 2);
  std::erase_if(triangles, [](Triangle const & t)
  {
    auto const x = t[0].x + t[1].x + t[2].x, y = t[0].y + t[1].y + t[2].y;
    return (x > 45 && x < 60) || (x > 100 && x < 130 && y > 40 && y < 80);
  });

  FeatureMesh mesh;
  std::map<m2::PointU, uint32_t> vertices;
  terrain::Altitude minAltitude = std::numeric_limits<terrain::Altitude>::max();
  for (auto const & triangle : triangles)
  {
    for (auto const & p : triangle)
    {
      auto const [it, added] = vertices.emplace(p, mesh.m_lattice.size());
      if (added)
      {
        mesh.m_lattice.push_back(p);
        mesh.m_altitudes.push_back(hills[p.y * kCols + p.x]);
        minAltitude = std::min(minAltitude, mesh.m_altitudes.back());
      }
      mesh.m_triangles.push_back(it->second);
    }
  }

  auto const tokens = EncodeChains(mesh, {kCols - 1, kRows - 1}, minAltitude);
  TokenCoder coder;
  coder.Count(tokens);
  coder.Build();
  std::vector<uint8_t> tables, geometry;
  MemWriter<std::vector<uint8_t>> writer(tables);
  coder.WriteTables(writer);
  coder.Write(triangles.size(), tokens, geometry);

  terrain::GeometryTables decodedTables;
  MemReader tablesReader(tables.data(), tables.size());
  NonOwningReaderSource tablesSource(tablesReader);
  decodedTables.Deserialize(tablesSource);
  TEST_EQUAL(tablesSource.Size(), 0, ());

  terrain::MeshGrid grid;
  for (uint32_t i = 0; i < kCols; ++i)
    grid.m_colX.push_back(1000 + 10 * i);
  for (uint32_t i = 0; i < kRows; ++i)
    grid.m_rowY.push_back(5000 + 10 * i);
  terrain::FeatureRecord record;
  record.m_minAltitude = minAltitude;
  terrain::GeometryScratch scratch;
  terrain::TileMesh decoded;
  MemReader reader(geometry.data(), geometry.size());
  NonOwningReaderSource source(reader);
  DeserializeFeatureGeometry(source, grid, decodedTables, record, scratch, decoded);

  using Vertex = std::tuple<uint32_t, uint32_t, int32_t>;
  auto const normalize = [](std::vector<std::array<Vertex, 3>> list)
  {
    for (auto & triangle : list)
      std::rotate(triangle.begin(), std::min_element(triangle.begin(), triangle.end()), triangle.end());
    std::sort(list.begin(), list.end());
    return list;
  };
  std::vector<std::array<Vertex, 3>> expected, actual;
  for (auto const & triangle : triangles)
  {
    auto & item = expected.emplace_back();
    for (size_t i = 0; i < 3; ++i)
    {
      auto const p = grid.GetPoint(triangle[i]);
      item[i] = {p.x, p.y, hills[triangle[i].y * kCols + triangle[i].x]};
    }
  }
  auto const & indices = decoded.GetTriangles();
  for (size_t i = 0; i < indices.size(); i += 3)
  {
    auto & item = actual.emplace_back();
    for (size_t j = 0; j < 3; ++j)
    {
      auto const p = decoded.GetPointU(indices[i + j]);
      item[j] = {p.x, p.y, decoded.GetAltitudes()[indices[i + j]]};
    }
  }
  TEST(normalize(expected) == normalize(actual), (expected.size(), actual.size()));
}

// A long code of a rare symbol is cut to the length of the format.
UNIT_TEST(TerrainGenerator_LongCodes)
{
  std::vector<Token> tokens;
  for (uint32_t width = 0, count = 1; width < 20; ++width, count = count * 17 / 10 + 1)
    tokens.insert(tokens.end(), count, {width == 0 ? 0 : 1u << (width - 1), terrain::impl::kDxContext});
  TokenCoder coder;
  coder.Count(tokens);
  coder.Build();
  std::vector<uint8_t> tables, bytes;
  MemWriter<std::vector<uint8_t>> writer(tables);
  coder.WriteTables(writer);
  coder.Write(0, tokens, bytes);

  terrain::GeometryTables decoded;
  MemReader tablesReader(tables.data(), tables.size());
  NonOwningReaderSource tablesSource(tablesReader);
  decoded.Deserialize(tablesSource);
  MemReader reader(bytes.data(), bytes.size());
  NonOwningReaderSource source(reader);
  TEST_EQUAL(ReadVarUint<uint32_t>(source), 0, ());
  terrain::impl::BlobBitReader<NonOwningReaderSource> in(source);
  for (auto const & token : tokens)
    TEST_EQUAL(decoded.ReadValue(in, terrain::impl::kDxContext), token.m_value, ());
}

UNIT_TEST(TerrainGenerator_Block)
{
  terrain::GridBlock const block{14, 46, 1, 1};
  BlockHeights heights;
  heights.m_cols = heights.m_rows = kSamplesPerDegree + 1;
  heights.m_data = MakeHills(heights.m_cols, heights.m_rows, 100);
  platform::tests_support::ScopedFile const file(block.GetFileName(),
                                                 platform::tests_support::ScopedFile::Mode::DoNotCreate);
  BuildTwm(heights, block, 3, file.GetFullPath());
  TEST(CheckTwm(heights, block, file.GetFullPath()), ());
}

UNIT_TEST(TerrainGenerator_Depths)
{
  using namespace platform::tests_support;
  terrain::GridBlock const block{13, 45, 1, 1};
  uint32_t constexpr kSide = kSamplesPerDegree + 1;
  auto const writeTile = [](std::string const & dir, auto && getHeight)
  {
    std::string data;
    for (uint32_t y = kSide; y-- > 0;)
    {
      for (uint32_t x = 0; x < kSide; ++x)
      {
        auto const height = static_cast<uint16_t>(static_cast<int16_t>(getHeight(x, y)));
        data.push_back(static_cast<char>(height >> 8));
        data.push_back(static_cast<char>(height & 0xFF));
      }
    }
    std::string const file = base::JoinPath(dir, "N45E013.hgt");
    FileWriter(file).Write(data.data(), data.size());
    TEST(CreateZipFromFiles({file}, {"N45E013.hgt"}, base::JoinPath(dir, "N45E013.SRTMGL1.hgt.zip")), ());
  };

  std::string const root = base::JoinPath(GetPlatform().WritableDir(), "terrain_generator_depths");
  ScopedDirCleanup const cleanup(root);
  TEST(Platform::MkDirChecked(root), ());
  auto const heightsDir = base::JoinPath(root, "heights"), depthsDir = base::JoinPath(root, "depths");
  TEST(Platform::MkDirChecked(heightsDir) && Platform::MkDirChecked(depthsDir), ());
  // The sea with a cliff of the land over it, a land at zero and below it, a hill.
  writeTile(heightsDir, [](uint32_t x, uint32_t) {
    return x < 990 ? 0 : x < 1000 ? 9 : x < 1050 ? 0 : x < 1100 ? -2 : 50;
  });
  writeTile(depthsDir, [](uint32_t x, uint32_t) {
    return x == 5 ? 0 : x < 1000 ? -30 : int{geometry::kInvalidAltitude};
  });

  auto heights = LoadHeights(heightsDir, block);
  AddDepths(depthsDir, block, heights);
  for (uint32_t const y : {0u, 1800u, kSide - 1})
  {
    TEST_EQUAL(heights.View().Get(0, y), -30, (y));
    TEST_EQUAL(heights.View().Get(5, y), 0, (y));
    TEST_EQUAL(heights.View().Get(999, y), -30, (y));
    TEST_EQUAL(heights.View().Get(1000, y), 0, (y));
    TEST_EQUAL(heights.View().Get(1050, y), -2, (y));
    TEST_EQUAL(heights.View().Get(1100, y), 50, (y));
    TEST_EQUAL(heights.View().Get(kSide - 1, y), 50, (y));
  }

  // A block without depths does not change.
  auto const before = heights.m_data;
  AddDepths(heightsDir + "_absent", block, heights);
  TEST(heights.m_data == before, ());
}

UNIT_TEST(TerrainGenerator_SeaMask)
{
  classificator::Load();
  platform::tests_support::ScopedFile const file("terrain_generator_sea.geom",
                                                 platform::tests_support::ScopedFile::Mode::DoNotCreate);
  {
    feature::FeatureBuilderWriter<feature::serialization_policy::MaxAccuracy> writer(file.GetFullPath());
    auto const addSea = [&writer](std::vector<ms::LatLon> const & ring)
    {
      std::vector<m2::PointD> points;
      for (auto const & p : ring)
        points.push_back(mercator::FromLatLon(p));
      feature::FeatureBuilder fb;
      fb.AddPolygon(std::move(points));
      fb.AddType(classif().GetTypeByPath({"natural", "coastline"}));
      fb.SetArea();
      writer.Write(fb);
    };
    // Two pieces of one sea with a common side in the middle of the tile, and one far away.
    double constexpr kHalf = 0.5 / kSamplesPerDegree;
    addSea({{44, 12}, {46.5, 12}, {46.5, 13.5 + kHalf}, {44, 13.5 + kHalf}, {44, 12}});
    addSea({{45.25 + kHalf, 13.5 + kHalf},
            {46.5, 13.5 + kHalf},
            {46.5, 15},
            {45.25 + kHalf, 15},
            {45.25 + kHalf, 13.5 + kHalf}});
    addSea({{10, 10}, {11, 10}, {11, 11}, {10, 10}});
  }

  uint32_t constexpr kMargin = 10;
  auto const masks = BuildSeaMasks(file.GetFullPath(), {{13, 45, 1, 1}, {20, 45, 1, 1}}, kMargin);
  TEST_EQUAL(masks.size(), 2, ());
  auto const & sea = masks[0];
  TEST_EQUAL(sea.Side(), kSamplesPerDegree + 1 + 2 * kMargin, ());
  TEST_EQUAL(sea.m_data.size(), size_t{sea.Side()} * sea.Side(), ());
  // The land is the south-eastern quarter of a degree high.
  for (uint32_t row = 0; row < sea.Side(); ++row)
  {
    for (uint32_t col = 0; col < sea.Side(); ++col)
    {
      bool const isLand = row >= kMargin + kSamplesPerDegree * 3 / 4 && col > kMargin + kSamplesPerDegree / 2;
      TEST_EQUAL(sea.m_data[size_t{row} * sea.Side() + col], isLand ? 0 : 1, (row, col));
    }
  }
  TEST(std::ranges::all_of(masks[1].m_data, [](uint8_t isSea) { return isSea == 0; }), ());
}
}  // namespace terrain_generator_tests
