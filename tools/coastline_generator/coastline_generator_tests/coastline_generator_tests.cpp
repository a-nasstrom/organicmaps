#include "testing/testing.hpp"

#include "tools/coastline_generator/coastline_builder.hpp"

#include "generator/feature_builder.hpp"

#include "indexer/classificator_loader.hpp"

#include "platform/platform_tests_support/scoped_file.hpp"

#include "geometry/mercator.hpp"

#include "base/exception.hpp"

#include <bit>
#include <sstream>
#include <string>
#include <vector>

namespace coastline_generator_tests
{
using namespace coastline_generator;

template <typename T>
void Append(std::string & s, T value)
{
  s.append(reinterpret_cast<char const *>(&value), sizeof(T));
}

std::string MakeShapefile(std::vector<Line> const & lines)
{
  std::string s;
  Append(s, std::byteswap(int32_t{9994}));
  s.resize(32);
  Append(s, int32_t{3});
  s.resize(100);
  int32_t number = 0;
  for (auto const & line : lines)
  {
    Append(s, std::byteswap(++number));
    Append(s, std::byteswap(static_cast<int32_t>((48 + line.size() * 16) / 2)));
    Append(s, int32_t{3});
    s.append(32, '\0');
    Append(s, int32_t{1});
    Append(s, static_cast<int32_t>(line.size()));
    Append(s, int32_t{0});
    for (auto const & p : line)
    {
      Append(s, p.x);
      Append(s, p.y);
    }
  }
  return s;
}

double GetArea(Line const & ring)
{
  double area = 0;
  for (size_t i = 1; i < ring.size(); ++i)
    area += CrossProduct(ring[i - 1], ring[i]) / 2;
  return area;
}

UNIT_TEST(Coastline_ReadShapefile)
{
  std::vector<Line> const lines = {{{1, 2}, {3, 4}, {5, 6}}, {{-1.5, 7}, {8, -9.25}}};
  auto const data = MakeShapefile(lines);
  std::istringstream stream(data);
  TEST_EQUAL(ReadShapefile(stream), lines, ());

  for (size_t const cut : {size_t{4}, size_t{20}})
  {
    std::istringstream broken(data.substr(0, data.size() - cut));
    TEST_ANY_THROW(ReadShapefile(broken), (cut));
  }
  std::istringstream other(std::string(200, 'a'));
  TEST_ANY_THROW(ReadShapefile(other), ());
}

UNIT_TEST(Coastline_JoinPieces)
{
  auto const rings =
      JoinToRings({{{0, 0}, {0, 1}, {1, 1}}, {{5, 5}, {6, 6}, {6, 5}, {5, 5}}, {{1, 0}, {0, 0}}, {{1, 1}, {1, 0}}});
  TEST_EQUAL(rings.size(), 2, ());
  for (auto const & ring : rings)
    TEST(ring.front() == ring.back(), ());
  TEST_ALMOST_EQUAL_ABS(GetArea(rings[0]) + GetArea(rings[1]), -1.5, 1e-9, ());

  TEST_ANY_THROW(JoinToRings({{{0, 0}, {1, 0}, {1, 1}}}), ("A gap in the coast"));
  TEST_ANY_THROW(JoinToRings({{{5, 5}, {6, 5}, {6, 6}, {5, 5}}}), ("The land is to the left"));
}

UNIT_TEST(Coastline_EdgeOfTheWorld)
{
  // A cape to the west of the 180th meridian.
  auto rings = JoinToRings({{{180, 10}, {170, 15}, {180, 20}}});
  TEST_EQUAL(rings.size(), 1, ());
  TEST_ALMOST_EQUAL_ABS(GetArea(rings[0]), -50.0, 1e-6, ());

  // The other way round it is a bay: everything is the land except the triangle.
  rings = JoinToRings({{{180, 20}, {170, 15}, {180, 10}}});
  TEST_EQUAL(rings.size(), 1, ());
  TEST_ALMOST_EQUAL_ABS(GetArea(rings[0]), -(360.0 * 180 - 50), 1e-6, ());

  // An island on both sides of the meridian, its cut may be a few meters away.
  rings = JoinToRings({{{180, 10}, {170, 15}, {180, 20}}, {{-179.99997, 20}, {-175, 15}, {-180, 10}}});
  TEST_EQUAL(rings.size(), 2, ());
  TEST_ALMOST_EQUAL_ABS(GetArea(rings[0]) + GetArea(rings[1]), -75.0, 1e-3, ());

  // Antarctica.
  rings = JoinToRings({{{-180, -70}, {180, -70}}});
  TEST_EQUAL(rings.size(), 1, ());
  TEST_ALMOST_EQUAL_ABS(GetArea(rings[0]), -360.0 * 20, 1e-6, ());

  // A land with a bay on the meridian: two chains make one ring.
  rings = JoinToRings({{{180, 30}, {100, 25}, {180, 20}}, {{180, 0}, {90, 0}, {90, 50}, {180, 50}}});
  TEST_EQUAL(rings.size(), 1, ());
  TEST_ALMOST_EQUAL_ABS(GetArea(rings[0]), -(90.0 * 50 - 80 * 10 / 2), 1e-6, ());
}

UNIT_TEST(Coastline_BuildSea)
{
  classificator::Load();
  platform::tests_support::ScopedFile const geom("test_coasts.geom",
                                                 platform::tests_support::ScopedFile::Mode::DoNotCreate);
  platform::tests_support::ScopedFile const raw("test_coasts.rawgeom",
                                                platform::tests_support::ScopedFile::Mode::DoNotCreate);
  // An island of 2 x 2 degrees in the ocean.
  BuildSea(JoinToRings({{{13, 45}, {13, 47}, {15, 47}, {15, 45}, {13, 45}}}), 2, geom.GetFullPath(), raw.GetFullPath());

  double sea = 0;
  size_t cells = 0;
  feature::ForEachFeatureRawFormat<feature::serialization_policy::MaxAccuracy>(
      geom.GetFullPath(), [&](feature::FeatureBuilder const & fb, uint64_t)
  {
    ++cells;
    fb.ForEachPolygon([&](auto const & polygon) { sea += std::abs(GetArea(polygon)); });
  });
  TEST_EQUAL(cells, 256, ());
  double const island = 2 * (mercator::LatToY(47) - mercator::LatToY(45));
  // The island is a hole of a cell, it is counted once more.
  TEST_ALMOST_EQUAL_ABS(sea, 360.0 * 360 + island, 1e-2, ());
}
}  // namespace coastline_generator_tests
