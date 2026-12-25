#pragma once

#include "wearable/navigation_screen.hpp"
#include "wearable/pick_point.hpp"
#include "wearable/tilt.hpp"

#include "geometry/latlon.hpp"
#include "geometry/point2d.hpp"

#include <optional>
#include <string>
#include <vector>

namespace wearable
{
// The direction to a point (docs/WEARABLES_FEATURES.md, "Direction to a point"): where a chosen point lies and how far
// it is in a straight line, without a route. With a recording or without one, never together with a guided route: the
// apps clear it as one starts, and offer it only while no route is planned or guided.

// Near enough to be told, once.
double constexpr kPointReachedMeters = 30;

class PointDirection
{
public:
  struct Target
  {
    bool operator==(Target const &) const = default;

    ms::LatLon m_point;
    // May be empty.
    std::string m_name;
  };

  void Set(ms::LatLon const & point, std::string const & name);
  void Clear() { *this = {}; }
  std::optional<Target> const & GetTarget() const { return m_target; }

  // The user is there now: whether the point is reached, true once for a target. It stays until it is cleared.
  bool OnPosition(ms::LatLon const & position);
  // In the user's units; empty without a target.
  std::string GetDistance(ms::LatLon const & position) const;

  // For the app to keep through its restart, a reached point told no more; empty without a target.
  std::string Save() const;
  // None from anything but Save's.
  static PointDirection Restore(std::string const & saved);

private:
  std::optional<Target> m_target;
  bool m_isReached = false;
};

// The marks on the map, by its camera: WearableFramework::GetDirectionMarks makes the scene.
struct DirectionScene
{
  // On the ground as Tilt takes it: pixels from the place of the map's center on the screen.
  m2::PointD m_target;
  // None while not known.
  std::optional<m2::PointD> m_position;
  // That place, screen pixels.
  m2::PointD m_center;
  Tilt m_tilt;
  screen::Screen m_screen;
  // The share of the screen's width a panel at its left edge takes.
  double m_panelWidth = 0;
  // Of the distance as drawn, pixels.
  m2::PointD m_textSize;
  // The capsule with the followed way's name, screen pixels: the distance is over it only where it has no other place.
  std::optional<m2::RectD> m_wayName;
};

// Pixels of the screen, the middles of what is drawn.
struct DirectionMarks
{
  std::optional<m2::PointD> m_target;
  std::optional<m2::PointD> m_edge;
  // Where the edge mark points, degrees clockwise from the screen's top.
  double m_angle = 0;
  // Of the distance; none while the position is not known.
  std::optional<m2::PointD> m_text;
};

// The target's mark where it is seen: on the map beside the panel, clear of the screen's rim and of the controls.
// Elsewhere the edge mark, as far as the map is seen on the way to it from the position, or from the middle of the seen
// map once the position is not there, is not known or has no room for the mark on that way: it is at the edge itself or
// before a control. So the two meet where the target comes in.
DirectionMarks GetDirectionMarks(DirectionScene const & scene);

// A tap there takes the direction, before what is under the finger: the target's mark or the one at the edge is within
// the fingertip's radius. All in pixels of the screen.
bool IsOnDirectionMark(DirectionMarks const & marks, m2::PointD const & tap, double radius);

// The marks' parts, drawn as those of the picked point's: a small ring with a large dot on the target; the edge mark a
// triangle pointing up, to be turned.
std::vector<PickMarkPart> GetDirectionTargetMark(View view);
std::vector<PickMarkPart> GetDirectionEdgeMark(View view);
}  // namespace wearable
