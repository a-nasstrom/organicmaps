#include "testing/testing.hpp"

#include "wearable/map_matching.hpp"

#include "geometry/mercator.hpp"

#include <vector>

namespace map_matching_tests
{
using namespace wearable;
using namespace wearable::map_matching;

// About 1.1 m in latitude, 0.75 m in longitude at 46.6 degrees.
double constexpr kDegree = 1e-5;
double constexpr kLat = 46.6;
double constexpr kLon = 14.3;

m2::PointD At(double northMeters, double eastMeters)
{
  return mercator::FromLatLon(kLat + northMeters / 1.112 * kDegree, kLon + eastMeters / 0.765 * kDegree);
}

FeatureID Id(uint32_t index)
{
  return FeatureID(MwmSet::MwmId(), index);
}

// Two parallel roads 30 m apart, east to west, and one north from the first at 500 m.
std::vector<Road> const kRoads = {
    {Id(1), {At(0, 0), At(0, 1000)}},
    {Id(2), {At(30, 0), At(30, 1000)}},
    {Id(3), {At(0, 500), At(500, 500)}},
};

RoadsInRect const kInRect = [](m2::RectD const & rect, std::function<void(Road const &)> const & fn)
{
  for (auto const & road : kRoads)
  {
    m2::RectD bounds;
    for (auto const & p : road.m_points)
      bounds.Add(p);
    if (bounds.IsIntersect(rect))
      fn(road);
  }
};

double MetersOn(std::vector<Piece> const & pieces, std::optional<FeatureID> const & road)
{
  double meters = 0;
  for (auto const & piece : pieces)
    if (piece.m_road == road)
      meters += piece.m_meters;
  return meters;
}

UNIT_TEST(MapMatching_NoisyTrackStaysOnItsRoad)
{
  // Along the first road, the GPS 6 m to either side: nearer the first road than the second always.
  std::vector<m2::PointD> track;
  for (int i = 0; i <= 40; ++i)
    track.push_back(At(i % 2 == 0 ? 6 : -6, i * 10.0));
  auto const pieces = MatchTrack(track, kInRect);
  TEST(!pieces.empty(), ());
  TEST_ALMOST_EQUAL_ABS(MetersOn(pieces, Id(1)), 400.0, 20.0, ());
  TEST_EQUAL(MetersOn(pieces, Id(2)), 0, ());
}

UNIT_TEST(MapMatching_ParallelRoadNotJumpedTo)
{
  // Along the first road, a stretch 16 m off it, nearer the second road (14 m): one point near the other
  // road does not change the road, the way along the first one stays as straight.
  std::vector<m2::PointD> track;
  for (int i = 0; i <= 30; ++i)
    track.push_back(At(i == 15 ? 16 : 0, i * 10.0));
  auto const pieces = MatchTrack(track, kInRect);
  TEST_EQUAL(MetersOn(pieces, Id(2)), 0, ());
}

UNIT_TEST(MapMatching_TurnsOntoAnotherRoad)
{
  // East along the first road to its junction, then north along the third.
  std::vector<m2::PointD> track;
  for (int i = 0; i <= 50; ++i)
    track.push_back(At(2, 300 + i * 4.0));
  for (int i = 1; i <= 30; ++i)
    track.push_back(At(i * 10.0, 502));
  auto const pieces = MatchTrack(track, kInRect);
  TEST_GREATER(MetersOn(pieces, Id(1)), 150, ());
  TEST_GREATER(MetersOn(pieces, Id(3)), 250, ());
}

UNIT_TEST(MapMatching_OffTheRoads)
{
  // Across a meadow 200 m away from any road.
  std::vector<m2::PointD> track;
  for (int i = 0; i <= 20; ++i)
    track.push_back(At(200, 100 + i * 10.0));
  auto const pieces = MatchTrack(track, kInRect);
  TEST_ALMOST_EQUAL_ABS(MetersOn(pieces, std::nullopt), 200.0, 1.0, ());
}

// A jump of the position the workout did not count (watchos-2 N3: 27 km off and back): no piece, the way before and
// after it are matched apart.
UNIT_TEST(MapMatching_JumpIsNoPiece)
{
  std::vector<m2::PointD> track;
  for (int i = 0; i <= 10; ++i)
    track.push_back(At(200, 100 + i * 10.0));
  track.push_back(At(27'200, 200));
  for (int i = 0; i <= 10; ++i)
    track.push_back(At(200, 200 + i * 10.0));
  auto const pieces = MatchTrack(track, kInRect);
  TEST_ALMOST_EQUAL_ABS(MetersOn(pieces, std::nullopt), 200.0, 1.0, ());
}

// A jittering indoor GPS: thousands of jumps, each stretch between them matched apart, in a loop, not by recursion
// whose depth and copies grow with the jumps (review 5, P2-8).
UNIT_TEST(MapMatching_ManyJumps)
{
  std::vector<m2::PointD> track;
  for (int i = 0; i < 5000; ++i)
  {
    track.push_back(At(200, 100));
    track.push_back(At(200, 110));
    track.push_back(At(2000, 110));
  }
  auto const pieces = MatchTrack(track, kInRect);
  TEST_ALMOST_EQUAL_ABS(MetersOn(pieces, std::nullopt), 5000 * 10.0, 50.0, ());
}

UNIT_TEST(MapMatching_ShortTracks)
{
  TEST(MatchTrack({}, kInRect).empty(), ());
  TEST(MatchTrack({At(0, 0)}, kInRect).empty(), ());
  // Two points closer than a step still make a piece.
  TEST_EQUAL(MatchTrack({At(0, 0), At(0, 3)}, kInRect).size(), 1, ());
}
}  // namespace map_matching_tests
