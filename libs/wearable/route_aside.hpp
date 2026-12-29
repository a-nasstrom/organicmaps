#pragma once

#include <optional>
#include <utility>

namespace wearable
{
// The route planned while another is built in its place: a new finish, a point added, another way of travel. It is the
// way again when that one does not come: not found, without its maps, given up by the user.
template <typename Route>
class RouteAside
{
public:
  // Another is asked for. Asked for one after another before any is there, the route planned stays: those built
  // meanwhile were never shown.
  void Put(std::optional<Route> planned)
  {
    if (!m_route)
      m_route = std::move(planned);
  }
  // The other one is there.
  void Drop() { m_route.reset(); }
  // None without a route planned before.
  std::optional<Route> TakeBack() { return std::exchange(m_route, std::nullopt); }

private:
  std::optional<Route> m_route;
};
}  // namespace wearable
