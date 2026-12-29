#include "wearable/route_ends.hpp"

#include "wearable/pick_point.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"

namespace wearable
{
namespace
{
bool AreAtOnePlace(std::optional<RoutePoint> const & a, std::optional<RoutePoint> const & b)
{
  return a && b && IsSamePlace(a->m_point, b->m_point);
}
}  // namespace

bool IsSamePlace(m2::PointD const & a, m2::PointD const & b)
{
  // Wider than the errors of two fixes at one place.
  double constexpr kSamePlaceMeters = 30;
  return mercator::DistanceOnEarth(a, b) < kSamePlaceMeters;
}

std::vector<EndRow> GetEndRows(RouteEnd end, RoutePoints const & route, std::optional<RoutePoint> const & user,
                               bool canLocate)
{
  using enum EndChoice;
  std::vector<EndRow> rows;
  if (end == RouteEnd::Start)
  {
    if (canLocate)
      rows.push_back({MyLocation, !route.m_start});
    if (!route.m_stops.empty())
    {
      auto const letter = GetStopLetter(0, route.m_start.has_value() /* isStartMarked */);
      rows.push_back({OtherEnd, false, route.m_stops.front().m_name, letter});
    }
  }
  else
  {
    // The finish again after itself is no way.
    bool const isNext = end == RouteEnd::Next;
    bool const isAtUser = AreAtOnePlace(route.m_finish, user);
    if (canLocate && user && !(isNext && isAtUser))
      rows.push_back({MyLocation, isAtUser});
    if (route.m_start && !AreAtOnePlace(route.m_finish, route.m_start))
      rows.push_back({OtherEnd, false, route.m_start->m_name, GetStopLetter(0, false /* isStartMarked */)});
  }
  for (auto const choice : {OnMap, Search, Marks})
    rows.push_back({choice});
  return rows;
}

RoutePoints SetRouteEnd(RoutePoints const & route, RouteEnd end, EndChoice choice,
                        std::optional<RoutePoint> const & picked, std::optional<RoutePoint> const & user)
{
  auto result = route;
  if (end == RouteEnd::Start)
  {
    result.m_start = choice == EndChoice::MyLocation ? std::nullopt : picked;
    if (choice == EndChoice::OtherEnd)
    {
      CHECK(!route.m_stops.empty(), ());
      result.m_start = route.m_stops.front();
      result.m_stops.erase(result.m_stops.begin());
    }
  }
  else
  {
    if (end == RouteEnd::Next && route.m_finish)
      result.m_stops.push_back(*route.m_finish);
    switch (choice)
    {
    case EndChoice::MyLocation: result.m_finish = user; break;
    case EndChoice::OtherEnd: result.m_finish = route.m_start; break;
    default: result.m_finish = picked; break;
    }
  }

  auto const getStart = [&user](RoutePoints const & route) { return route.m_start ? route.m_start : user; };
  if (!result.m_stops.empty() || !AreAtOnePlace(getStart(result), result.m_finish))
    return result;
  auto const replaced = end == RouteEnd::Start ? getStart(route) : route.m_finish;
  if (!replaced || AreAtOnePlace(replaced, result.m_finish))
    return route;
  result.m_stops.push_back(*replaced);
  return result;
}

std::string DebugPrint(RouteEnd end)
{
  switch (end)
  {
  case RouteEnd::Start: return "Start";
  case RouteEnd::Finish: return "Finish";
  case RouteEnd::Next: return "Next";
  }
  UNREACHABLE();
}

std::string DebugPrint(EndChoice choice)
{
  switch (choice)
  {
  case EndChoice::MyLocation: return "MyLocation";
  case EndChoice::OtherEnd: return "OtherEnd";
  case EndChoice::OnMap: return "OnMap";
  case EndChoice::Search: return "Search";
  case EndChoice::Marks: return "Marks";
  }
  UNREACHABLE();
}

std::string DebugPrint(EndRow const & row)
{
  auto result = DebugPrint(row.m_choice);
  if (row.m_isInUse)
    result += " in use";
  if (row.m_choice == EndChoice::OtherEnd)
    result += " " + row.m_letter + " " + row.m_name;
  return result;
}

std::string DebugPrint(RoutePoints const & route)
{
  auto result = route.m_start ? route.m_start->m_name : "user";
  for (auto const & stop : route.m_stops)
    result += " > " + stop.m_name;
  return result + " > " + (route.m_finish ? route.m_finish->m_name : "?");
}
}  // namespace wearable
