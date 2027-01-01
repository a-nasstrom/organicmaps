#include "testing/testing.hpp"

#include "routing/fake_ending.hpp"
#include "routing/latlon_with_altitude.hpp"
#include "routing/turns_generator_utils.hpp"

#include "geometry/mercator.hpp"

namespace fake_ending_test
{
using namespace routing;

// The edge to a point projected beyond a segment's end has no length: taken for a real one, it breaks the turn angles
// (a bicycle route in Villach, Austria).
UNIT_TEST(CalcProjectionToSegment_ClampedToEnds)
{
  LatLonWithAltitude const begin({46.5910997, 13.8787969}, 500 /* altitude */, true /* hasAltitude */);
  LatLonWithAltitude const end({46.5911218, 13.8786655}, 510 /* altitude */, true /* hasAltitude */);
  auto const isLoop = [](LatLonWithAltitude const & from, LatLonWithAltitude const & to)
  { return turns::PathIsFakeLoop({from.ToPointWithAltitude(), to.ToPointWithAltitude()}); };

  auto const projBegin = CalcProjectionToSegment(begin, end, mercator::FromLatLon(46.5911536, 13.8799912));
  TEST(isLoop(begin, projBegin), (projBegin));
  TEST(isLoop(projBegin, begin), (projBegin));

  auto const projEnd = CalcProjectionToSegment(begin, end, mercator::FromLatLon(46.5911400, 13.8780000));
  TEST(isLoop(end, projEnd), (projEnd));

  TEST(!isLoop(begin, end), ());
}
}  // namespace fake_ending_test
