#pragma once

#include "wearable/route_follower.hpp"

#include "geometry/latlon.hpp"

#include <optional>

namespace wearable
{
// Whether the user passed the next stop of a route by the roads by and goes on: the watch asks once whether to skip it,
// as the route leads back to it. Not by the distance alone, or a trail winding away from the stop on its way to it
// would ask: the user must have left the way to it as well. Lives beside RouteRebuild, not in the guidance: a route
// built anew leads back to the same stop and must neither lose the question nor ask it again. Fed with the positions;
// both watches act only on its answers. The numbers are chosen on walks simulated over a real map.
class MissedStop
{
public:
  // Asked this far, and by this share, farther from the stop in a straight line than the nearest the user came to it
  // since they left the way to it: one who left it a kilometer before is asked later than one who passed close by.
  static double constexpr kAwayMeters = 40;
  static double constexpr kAwayShare = 0.4;
  // In so many positions in a row, not in one jump of the GPS.
  static int constexpr kPositions = 3;
  // The user has left the way to the stop off the route for sure, or where the way along it, the rebuilt one's too, got
  // this much longer: by less it does at a hairpin the matching first cuts.
  static double constexpr kLongerMeters = 50;
  // They are on it again this far along a rebuilt route; once asked, this much and by this share nearer in a straight
  // line as well: a route may go on past the stop first and come round to it.
  static double constexpr kReturnedMeters = 50;
  static double constexpr kReturnedShare = 0.2;

  struct Position
  {
    ms::LatLon m_latLon;
    double m_accuracyMeters = 0;
    // The next stop, where it may be taken out of the route (MayRemoveStop); none otherwise.
    std::optional<ms::LatLon> m_stop;
    // RouteFollower::State's.
    std::optional<double> m_metersToStop;
    bool m_offRoute = false;
  };

  // True when the question comes with this position: once for a stop, but after it went by itself.
  bool OnPosition(Position const & position);
  // The question stands. It goes by itself with the stop, or when the user is on the way to it again.
  bool IsAsked() const { return m_isAsked; }
  // By the user: this stop is not asked about any more, whatever route is built to it.
  void Close();
  // Another route, by the user.
  void Reset() { *this = MissedStop(); }

  // Told of each notice of the guidance: while the question stands, those that would call the user back to the stop
  // keep quiet, the tap and the voice alike, and so does "back on the route" after an "off the route" that was not
  // told.
  bool Mutes(RouteFollower::Notice notice);

private:
  std::optional<ms::LatLon> m_stop;
  bool m_isClosed = false;
  bool m_isAsked = false;
  // In a straight line, the nearest since the last progress along the route.
  double m_nearestMeters = 0;
  // Along the route, the least so far.
  double m_leastAlongMeters = 0;
  // Since the user left the way to the stop: along the route, the most, and in a straight line, the farthest since
  // then.
  double m_mostAlongMeters = 0;
  double m_farthestMeters = 0;
  int m_awayPositions = 0;
  // An "off the route" kept quiet since the last one told.
  bool m_isOffRouteMuted = false;
};
}  // namespace wearable
