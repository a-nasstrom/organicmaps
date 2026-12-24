#pragma once

#include "wearable/guidance.hpp"
#include "wearable/workout_session.hpp"

#include "geometry/latlon.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace wearable
{
// Back to where the outing began, or to a mark dropped on the way (docs/WEARABLES_PLAN_H.md, "Back to the start"): what
// a watch offers and the line it follows, from the session alone, so that both watches offer and follow the same.

enum class BackMode : uint8_t
{
  // The walked track, backwards.
  Track,
  // By the router, as to any place.
  Shortest,
};

// The user's setting. Kept by number.
enum class BackSetting : uint8_t
{
  Track,
  Shortest,
  // Both are offered each time.
  Ask,
};

struct BackChoice
{
  // The number of a mark, 0 for the start.
  int m_mark = 0;
  BackMode m_mode = BackMode::Track;

  bool operator==(BackChoice const &) const = default;
};

// Nearer than this in a straight line there is nowhere to lead back to, as on both watches before.
double constexpr kMinBackMeters = 50;

// What Back offers now: nothing (no Back then), one choice, done at once, or the rows of one question. The last mark
// first, then the start, each only when farther than kMinBackMeters; asked each time, both along the track, then both
// by the shortest way.
std::vector<BackChoice> GetBackChoices(WorkoutSession const & session, BackSetting setting);

struct WayBack
{
  ms::LatLon m_target;
  // Along the track: from its last point back to the target's first pass. Loops are kept as walked, what was walked
  // there and back is left out, as is where the GPS jumped to and came back from. Empty by the shortest way, or when no
  // way was recorded from there: the router builds it to the target.
  std::vector<ms::LatLon> m_line;
  // The indices of the points of the line the way to is not known: a gap of the GPS, a vehicle, a pause by hand while
  // moving. RouteBuilder::BuildWayBack finds a way there.
  std::vector<size_t> m_breaks;
};

// The line keeps this near to the track (our choice): the GPS's own error, a quarter of the corridor a walker is
// matched within (20 m).
double constexpr kWayBackToleranceMeters = 5;

// None for a mark the outing does not have, or before its first position.
std::optional<WayBack> GetWayBack(WorkoutSession const & session, BackChoice const & choice);

// The rest of a way back followed when the app was killed, to be followed anew: from the route's line and its breaks
// (Guidance::GetBreaks), both saved by the watch, and the progress journaled (GetResumeLine). The ways found over the
// breaks are left out, RouteBuilder::BuildWayBack finds them again; killed in a break, it begins at the break's end,
// which may be the target alone.
WayBack GetResumeWayBack(std::vector<ms::LatLon> const & line, std::vector<RouteBreak> const & breaks,
                         double passedMeters, ms::LatLon const & user);

std::string DebugPrint(BackChoice const & choice);
}  // namespace wearable
