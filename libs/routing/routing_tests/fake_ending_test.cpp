#include "testing/testing.hpp"

#include "routing/fake_ending.hpp"
#include "routing/latlon_with_altitude.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

namespace fake_ending_test
{
using namespace routing;

// A point projected beyond a segment end must give exactly that end, otherwise the zero-length fake
// edge to the projection is not degenerate and breaks turn angles (bicycle route in Villach, Austria).
UNIT_TEST(CalcProjectionToSegment_ClampedToEnds)
{
  LatLonWithAltitude const begin({46.5910997, 13.8787969}, 500 /* altitude */, true /* hasAltitude */);
  LatLonWithAltitude const end({46.5911218, 13.8786655}, 510 /* altitude */, true /* hasAltitude */);
  m2::PointD const beginPt = mercator::FromLatLon(begin.GetLatLon());
  m2::PointD const endPt = mercator::FromLatLon(end.GetLatLon());

  // Behind |begin|.
  auto const projBegin = CalcProjectionToSegment(begin, end, mercator::FromLatLon(46.5911536, 13.8799912));
  TEST_EQUAL(projBegin, begin, ());
  TEST_EQUAL(mercator::FromLatLon(projBegin.GetLatLon()), beginPt, ());

  // Beyond |end|.
  auto const projEnd = CalcProjectionToSegment(begin, end, mercator::FromLatLon(46.5911400, 13.8780000));
  TEST_EQUAL(projEnd, end, ());
  TEST_EQUAL(mercator::FromLatLon(projEnd.GetLatLon()), endPt, ());

  // Inside the segment: the projection lies on it, with an interpolated altitude.
  m2::PointD const middle = (beginPt + endPt) / 2;
  auto const projMiddle = CalcProjectionToSegment(begin, end, middle);
  TEST(m2::ParametrizedSegment<m2::PointD>(beginPt, endPt)
           .ClosestPointTo(mercator::FromLatLon(projMiddle.GetLatLon()))
           .EqualDxDy(middle, mercator::kPointEqualityEps),
       (projMiddle));
  TEST_EQUAL(projMiddle.GetAltitude(), 505, ());
}
}  // namespace fake_ending_test
