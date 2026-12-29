#include "testing/testing.hpp"

#include "generator/srtm_parser.hpp"

#include "platform/platform.hpp"
#include "platform/platform_tests_support/scoped_file.hpp"

#include <string>

using namespace generator;

namespace
{
inline std::string GetBase(ms::LatLon const & coord)
{
  return SrtmTile::GetBase(coord);
}

UNIT_TEST(FilenameTests)
{
  auto name = GetBase({56.4566, 37.3467});
  TEST_EQUAL(name, "N56E037", ());

  name = GetBase({34.077433, -118.304569});
  TEST_EQUAL(name, "N34W119", ());

  name = GetBase({0.1, 0.1});
  TEST_EQUAL(name, "N00E000", ());

  name = GetBase({-35.35, -12.1});
  TEST_EQUAL(name, "S36W013", ());

  name = GetBase({-34.622358, -58.383654});
  TEST_EQUAL(name, "S35W059", ());
}

UNIT_TEST(SrtmTile_Interpolation)
{
  size_t constexpr kSide = 3601;
  // From the north to the south, from the west to the east, big-endian.
  std::string data(kSide * kSide * 2, 0);
  auto const set = [&data](size_t x, size_t y, geometry::Altitude height)
  {
    size_t const i = ((kSide - 1 - y) * kSide + x) * 2;
    data[i] = static_cast<char>(static_cast<uint16_t>(height) >> 8);
    data[i + 1] = static_cast<char>(height & 0xFF);
  };
  set(10, 20, 100);
  set(11, 20, 200);
  set(10, 21, 300);
  set(11, 21, -400);
  set(3600, 3600, 500);
  set(100, 100, 40);
  set(101, 100, geometry::kInvalidAltitude);

  platform::tests_support::ScopedFile const file("S36W013.hgt", data);
  SrtmTile tile;
  tile.Init(GetPlatform().WritableDir(), {-35.5, -12.5});
  TEST(tile.IsValid(), ());

  auto const height = [&tile](double x, double y) { return tile.GetHeight({-36 + y / 3600, -13 + x / 3600}); };
  TEST_EQUAL(height(10, 20), 100, ());
  TEST_EQUAL(height(11, 21), -400, ());
  TEST_EQUAL(height(10.25, 20), 125, ());
  TEST_EQUAL(height(10, 20.5), 200, ());
  TEST_EQUAL(height(10.5, 20.5), 50, ());
  TEST_EQUAL(height(3599.999999, 3599.999999), 500, ());
  // The nearest node when there is a void.
  TEST_EQUAL(height(100.4, 100), 40, ());
  TEST_EQUAL(height(100.6, 100), geometry::kInvalidAltitude, ());
}

// The tiles around zero are different, and an absent tile does not spoil the next ones.
UNIT_TEST(SrtmTileManager_TilesAroundZero)
{
  using platform::tests_support::ScopedFile;
  auto const makeTile = [](geometry::Altitude height)
  {
    std::string data(size_t{3601} * 3601 * 2, 0);
    for (size_t i = 0; i < data.size(); i += 2)
    {
      data[i] = static_cast<char>(height >> 8);
      data[i + 1] = static_cast<char>(height & 0xFF);
    }
    return data;
  };
  ScopedFile const northEast("N00E000.hgt", makeTile(100));
  ScopedFile const northWest("N00W001.hgt", makeTile(200));
  ScopedFile const southEast("S01E000.hgt", makeTile(300));

  SrtmTileManager manager(GetPlatform().WritableDir());
  TEST_EQUAL(manager.GetHeight({-0.5, -0.5}), geometry::kInvalidAltitude, ());
  TEST_EQUAL(manager.GetHeight({0.5, 0.5}), 100, ());
  TEST_EQUAL(manager.GetHeight({0.5, -0.5}), 200, ());
  TEST_EQUAL(manager.GetHeight({-0.5, 0.5}), 300, ());
}
}  // namespace
