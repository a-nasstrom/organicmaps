#pragma once

#include "wearable/look.hpp"

#include "indexer/feature_decl.hpp"

#include "geometry/latlon.hpp"
#include "geometry/point2d.hpp"
#include "geometry/rect2d.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class DataSource;

namespace wearable
{
// Choosing a point of the map (docs/WEARABLES_FEATURES.md, "Picking a point"): the mark stands still in the middle of
// the seen map (GetScaleRingRoom without a followed position), the map moves under it. WearableFramework::Pick tells
// what is under the mark; once the map stops, it slides so that the mark is right on it.

struct PickedPoint
{
  enum class Kind : uint8_t
  {
    // Nothing near: the point itself.
    Point,
    // An object of the map or a mark of the user.
    Place,
    // Where ways part or meet.
    Junction,
    // A stop of the route: its card takes it out.
    Stop,
    // The point the direction to which is shown (point_direction.hpp): its card clears the direction.
    Direction,
  };

  bool HasTarget() const { return m_kind != Kind::Point; }

  Kind m_kind = Kind::Point;
  // Mercator: the target's own point, not the mark's.
  m2::PointD m_point;
  // The stop's or the direction's name; the place's title (GetPlaceTitle); the names of the junction's ways, "Main
  // Street / Mill Lane". May be empty: the apps have the words for a junction and a point without a name.
  std::string m_name;
  // Of a map object only.
  FeatureID m_featureId;
};

std::string DebugPrint(PickedPoint::Kind kind);

// The mark is drawn to a target this near on the screen (our choice: about half an icon beyond its edge). Zoomed in it
// is fewer meters: so a point beside a target is chosen.
double constexpr kPickSnapPoints = 12;
// A place this much farther than a junction is still the one meant: its icon stands at the trails' meeting.
double constexpr kPickPlaceAdvantagePoints = 4;
// Farther out the small ways are not drawn: a junction would be one not seen.
double constexpr kPickJunctionMinZoom = 14;
// A stop of the route that may be taken out: planned, or skipped while it is followed. Along a track or a trail the way
// does not go by its stops.
struct PickStop
{
  m2::PointD m_point;
  std::string m_name;
};

bool MayRemoveStop(bool isRoutePlanned, bool isRouteFollowed, bool isAlongTrack);
// The nearest one within the radius, mercator.
std::optional<PickStop> GetNearestStop(std::vector<PickStop> const & stops, m2::PointD const & point, double radius);

// Where a new stop goes among those of a planned route, 0 for before them all: between the two points of the way it
// lengthens least, in straight lines.
size_t GetStopIndex(m2::PointD const & start, std::vector<m2::PointD> const & stops, m2::PointD const & finish,
                    m2::PointD const & stop);
// Of the stop on the map and wherever it is told: the first point marked is A, a chosen start or else the first stop;
// a number after Z.
std::string GetStopLetter(size_t index, bool isStartMarked);

// While the map moves, what is under the mark is looked for this often at most.
double constexpr kPickStepSeconds = 0.15;

struct PickWay
{
  std::vector<m2::PointD> m_points;
  std::string m_name;
  // The more important, the more (ftypes::IsWayChecker::SearchRank).
  uint8_t m_rank = 0;
};

// A point of ways and the next ones along them, each once: a road at the border is in both maps.
struct WayNode
{
  m2::PointD m_point;
  std::vector<m2::PointD> m_next;
  std::vector<std::string> m_names;
};

bool IsSameNode(m2::PointD const & l, m2::PointD const & r);
// Within the radius, mercator.
std::vector<WayNode> GetWayNodes(std::vector<PickWay> const & ways, m2::PointD const & point, double radius);
// The roads and paths of the map (IsNamedWay) with their ranks, with names when a language is given.
std::vector<PickWay> ReadWays(DataSource & dataSource, m2::RectD const & rect, int scale, std::optional<int8_t> lang);

// The junction of ways nearest to the point.
struct PickJunction
{
  m2::PointD m_point;
  std::string m_name;
};

// Within the radius, mercator: a point from where the ways lead in three directions or more. Ways that only cross, one
// over the other, have no point in common.
std::optional<PickJunction> GetNearestJunction(std::vector<PickWay> const & ways, m2::PointD const & point,
                                               double radius);
// Of the ways drawn at the zoom.
std::optional<PickJunction> FindJunction(DataSource & dataSource, m2::PointD const & point, double radius, double zoom,
                                         int8_t lang);

// How far a place is from the user, in a straight line and in the units set: the same on its card, in the search
// results, on the plate and beside the direction's mark. The systems' own formulas are of the ellipsoid, not of the
// sphere: they rounded one distance to two numbers.
std::string FormatDistance(ms::LatLon const & from, ms::LatLon const & to);

// The second line of the plate: how far the point is from the user, or its coordinates while the position is not known.
std::string GetPickDetail(PickedPoint const & picked, std::optional<m2::PointD> const & position);

// The mark, a thin ring with a dot on the point. Both watches draw its parts one over another as they are, so that it
// is the same.
struct PickMarkPart
{
  // Closed, from the point the mark tells, y down, in points of the screen.
  std::vector<m2::PointD> m_line;
  // 0 for a filled shape.
  double m_width = 0;
  Look::Color m_color = 0;
};

// `hasTarget`: the mark is on something (PickedPoint::HasTarget).
std::vector<PickMarkPart> GetPickMark(View view, bool hasTarget);

// Of the marks of this family: seen on any map, with an edge of its opposite.
struct PickMarkColors
{
  Look::Color m_ink = 0;
  Look::Color m_edge = 0;
};

PickMarkColors GetPickMarkColors(View view, bool hasTarget);
// Around the point, as a part's line.
std::vector<m2::PointD> MakePickCircle(double radius);
}  // namespace wearable
