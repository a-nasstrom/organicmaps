#pragma once

#include "wearable/look.hpp"

#include "indexer/feature_decl.hpp"

#include "geometry/point2d.hpp"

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
  };

  bool HasTarget() const { return m_kind != Kind::Point; }

  Kind m_kind = Kind::Point;
  // Mercator: the target's own point, not the mark's.
  m2::PointD m_point;
  // The place's name or its type; the names of the junction's ways, "Main Street / Mill Lane". May be empty: the apps
  // have the words for a junction and a point without a name.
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
// While the map moves, what is under the mark is looked for this often at most.
double constexpr kPickStepSeconds = 0.15;

// The junction of ways nearest to the point.
struct PickWay
{
  std::vector<m2::PointD> m_points;
  std::string m_name;
};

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

// The second line of the plate: how far the point is from the user, or its coordinates while the position is not known.
std::string GetPickDetail(PickedPoint const & picked, std::optional<m2::PointD> const & position);

// How the mark looks: all of them are here until the owner chooses one, a setting of the debug builds.
enum class PickMarkLook : uint8_t
{
  // A thin ring with a dot.
  Ring,
  // A pin raised over its point while the map moves.
  Pin,
  // The corners of a square with a dot.
  Brackets,
  Crosshair,
  Count
};

std::string DebugPrint(PickMarkLook look);

// Both watches draw the parts one over another as they are, so that the mark is the same.
struct PickMarkPart
{
  // From the point the mark tells, y down, in points of the screen.
  std::vector<m2::PointD> m_line;
  bool m_isClosed = false;
  // 0 for a filled shape; the ends and the joins are round.
  double m_width = 0;
  Look::Color m_color = 0;
};

// The pin goes up as the map begins to move and down as it stops for this long.
double constexpr kPickLiftSeconds = 0.18;

// `lift` from 0, the map stands, to 1, it moves; `hasTarget`: the mark is on something (PickedPoint::HasTarget).
std::vector<PickMarkPart> GetPickMark(PickMarkLook look, View view, double lift, bool hasTarget);
}  // namespace wearable
