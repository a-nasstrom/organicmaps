#include "testing/testing.hpp"

#include "wearable/subway_layer.hpp"
#include "wearable/wearable_framework.hpp"

#include "platform/platform.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"

#include <cstdlib>
#include <variant>

namespace subway_layer_tests
{
using namespace wearable;

size_t CountLines(cpu_render::DisplayList const & list)
{
  size_t count = 0;
  for (auto const & primitive : list.m_geometry)
    count += std::holds_alternative<cpu_render::LinePrimitive>(primitive) ? 1 : 0;
  return count;
}

UNIT_TEST(SubwayLayer_NoTransit)
{
  // The test map has no transit section: the layer adds nothing.
  WearableFramework framework({});
  TEST(framework.RegisterMap(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm")), ());
  auto const center = mercator::FromLatLon(53.9, 27.56);
  auto const key = framework.GetVisibleTiles(Viewport{center, 13, 512, 512}).front().m_key;
  auto const without = framework.RenderTile(key);
  framework.SetSubwayVisible(true);
  TEST(framework.IsSubwayVisible(), ());
  auto const with = framework.RenderTile(key);
  TEST_EQUAL(CountLines(with), CountLines(without), ());
}

// Not a test: the subway of a real map, given by OMIM_SUBWAY_MAP as the path to an .mwm and a point in it
// as OMIM_SUBWAY_POINT ("lat,lon"); skipped without them.
UNIT_TEST(SubwayLayer_RealMap)
{
  char const * path = std::getenv("OMIM_SUBWAY_MAP");
  char const * point = std::getenv("OMIM_SUBWAY_POINT");
  if (!path || !point)
    return;
  double lat = 0, lon = 0;
  TEST_EQUAL(std::sscanf(point, "%lf,%lf", &lat, &lon), 2, ());
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  framework.SetSubwayVisible(true);
  for (int const zoom : {10, 12, 14})
  {
    auto const tiles = framework.GetVisibleTiles(Viewport{mercator::FromLatLon(lat, lon), double(zoom), 512, 512});
    size_t lines = 0, names = 0;
    for (auto const & tile : tiles)
    {
      auto const list = framework.RenderTile(tile.m_key);
      lines += CountLines(list);
      names += list.m_overlays.size();
    }
    LOG(LINFO, ("zoom", zoom, "tiles", tiles.size(), "lines", lines, "overlays", names));
  }
}
}  // namespace subway_layer_tests
