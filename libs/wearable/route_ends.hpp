#pragma once

#include "geometry/point2d.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace wearable
{
struct RoutePoint
{
  // Mercator.
  m2::PointD m_point;
  // Of the map's object there, may be empty.
  std::string m_name;
};

// A planned route of points, as its overview lists them.
struct RoutePoints
{
  // None: at the user.
  std::optional<RoutePoint> m_start;
  std::vector<RoutePoint> m_stops;
  // None: still to be chosen.
  std::optional<RoutePoint> m_finish;
};

// What is chosen from the overview: its start, its finish or one more place after the finish, which becomes the last
// stop. Of a round trip to look for, of no route yet: where it starts and what it goes towards.
enum class RouteEnd : uint8_t
{
  Start,
  Finish,
  Next,
  LoopStart,
  LoopTowards,
};

bool IsOfLoop(RouteEnd end);

// Where from.
enum class EndChoice : uint8_t
{
  // The start follows the user until the guidance, any other point is the place where they are now.
  MyLocation,
  // For the start the first stop, a stop no more; for the others the start chosen: a round route.
  OtherEnd,
  OnMap,
  Search,
  Marks,
};

struct EndRow
{
  EndChoice m_choice = EndChoice::MyLocation;
  // It is so now: the choice changes nothing.
  bool m_isInUse = false;
  // Of OtherEnd: its name, and its letter on the map.
  std::string m_name;
  std::string m_letter;

  bool operator==(EndRow const &) const = default;
};

// The rows of the list for this end, without those which are not possible or change nothing. The user: where they are,
// if known. canLocate: whether a position is to come at all. Of a round trip's ends the route has the start only.
std::vector<EndRow> GetEndRows(RouteEnd end, RoutePoints const & route, std::optional<RoutePoint> const & user,
                               bool canLocate);

// The route with its end chosen, not a round trip's; picked: the point of OnMap, Search and Marks, it replaces the end.
// The user's place and the point at the other end drop none: the old start is the first stop then, or the finish of a
// route without one, the old finish is the last stop. Never two chosen points at one place one after another, nor a
// route without a length: from a place back to it without a stop, it goes through the end which the new one replaced.
RoutePoints SetRouteEnd(RoutePoints const & route, RouteEnd end, EndChoice choice,
                        std::optional<RoutePoint> const & picked, std::optional<RoutePoint> const & user);

// The same points the other way round. From a chosen start the ends change places. From the user the start stays, and
// so does a finish at the user's place. None when there is nothing to turn round.
std::optional<RoutePoints> GetReversed(RoutePoints const & route, std::optional<RoutePoint> const & user);

// So near to each other that there is no way between them to speak of.
bool IsSamePlace(m2::PointD const & a, m2::PointD const & b);

std::string DebugPrint(RouteEnd end);
std::string DebugPrint(EndChoice choice);
std::string DebugPrint(EndRow const & row);
std::string DebugPrint(RoutePoints const & route);
}  // namespace wearable
