#include "wearable/point_direction.hpp"

#include "wearable/scale_ring.hpp"

#include "platform/distance.hpp"

#include "geometry/distance_on_sphere.hpp"
#include "geometry/rect2d.hpp"

#include "base/assert.hpp"
#include "base/math.hpp"
#include "base/string_utils.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace wearable
{
namespace
{
// Of Save: latitude, longitude, whether it is reached, then the name to the end.
char constexpr kSavedDelimiter = ' ';
int constexpr kSavedDigits = 7;

// The marks' sizes, points.
double constexpr kDirectionLineWidth = 2;
double constexpr kDirectionHaloWidth = 1.5;
double constexpr kDirectionRingRadius = 7;
double constexpr kDirectionDotRadius = 3;
// Around either mark's middle, its halo with it.
double constexpr kDirectionMarkReach = 10;
// Off the edge of the seen map and off the controls.
double constexpr kDirectionGap = 2;
// The distance's: the box of a text has room of its own.
double constexpr kDirectionTextGap = 1;
// The position's mark around its middle: neither the edge mark nor the distance is over it.
double constexpr kDirectionPositionReach = 12;
// Where the distance has no such room, beside a panel: the arrow itself, then what is inside it.
std::array<double, 3> constexpr kDirectionPositionReaches = {kDirectionPositionReach, 9, 6};
// Of a square screen's smaller side, the radius of its corners: Apple Watch Ultra's, the roundest.
double constexpr kDirectionCornerShare = 0.26;

// What is seen of the map: inside the rim, beside the panel. Convex.
class SeenMap
{
public:
  SeenMap(screen::Screen const & screen, double panelWidth) : m_screen(screen), m_rect(screen.m_rect)
  {
    m_rect.setMinX(m_rect.minX() + panelWidth * m_rect.SizeX());
  }

  // This far inside, pixels.
  bool Has(m2::PointD const & point, double inset) const
  {
    if (point.x < m_rect.minX() + inset || point.x > m_rect.maxX() - inset || point.y < m_rect.minY() + inset ||
        point.y > m_rect.maxY() - inset)
    {
      return false;
    }
    auto const & whole = m_screen.m_rect;
    double const side = std::min(whole.SizeX(), whole.SizeY());
    double const radius = m_screen.m_isRound ? side / 2 : kDirectionCornerShare * side;
    // To the middle of the nearest corner's arc.
    m2::PointD const out(std::max({whole.minX() + radius - point.x, point.x - whole.maxX() + radius, 0.0}),
                         std::max({whole.minY() + radius - point.y, point.y - whole.maxY() + radius, 0.0}));
    return out.x == 0 || out.y == 0 || out.Length() <= radius - inset;
  }

  bool HasWhole(m2::RectD const & box, double inset) const
  {
    return Has(box.LeftTop(), inset) && Has(box.RightTop(), inset) && Has(box.LeftBottom(), inset) &&
           Has(box.RightBottom(), inset);
  }

private:
  screen::Screen const & m_screen;
  m2::RectD m_rect;
};

bool IsClearOfControls(screen::Screen const & screen, m2::RectD const & box)
{
  return std::ranges::none_of(screen.m_controls, [&](m2::RectD const & control)
  { return !control.IsEmptyInterior() && control.IsIntersect(box); });
}

m2::RectD MakeBox(m2::PointD const & middle, m2::PointD const & size)
{
  return {middle - size / 2, middle + size / 2};
}

// Beside the mark, as near to this side of it as the distance is whole and over nothing.
m2::PointD GetTextPlace(DirectionScene const & scene, SeenMap const & seen, m2::PointD const & mark,
                        m2::PointD const & side, std::optional<m2::PointD> const & position)
{
  double const scale = scene.m_screen.m_pxPerPoint;
  double const gap = kDirectionTextGap * scale;
  m2::PointD const reach = scene.m_textSize / 2 + m2::PointD(1, 1) * (kDirectionMarkReach * scale + gap);
  auto const getPlace = [&](double degrees)
  {
    m2::PointD const to = m2::Rotate(side, math::DegToRad(degrees));
    // Until the box leaves the mark's square on one of its sides.
    double const x =
        std::abs(to.x) * reach.y > std::abs(to.y) * reach.x ? reach.x / std::abs(to.x) : reach.y / std::abs(to.y);
    return mark + to * x;
  };
  auto const find = [&](double positionReach, bool clearsName) -> std::optional<m2::PointD>
  {
    // Turned less first, to either side.
    for (int i = 0; i <= 72; ++i)
    {
      auto const place = getPlace((i % 2 == 0 ? 5 : -5) * ((i + 1) / 2));
      auto const box = MakeBox(place, scene.m_textSize);
      if (seen.HasWhole(box, gap) && IsClearOfControls(scene.m_screen, box) &&
          (!position || screen::IsNameClearOf(*position, positionReach * scale, box)) &&
          !(clearsName && scene.m_wayName && scene.m_wayName->IsIntersect(box)))
      {
        return place;
      }
    }
    return {};
  };
  for (bool const clearsName : {true, false})
    for (double const reach : kDirectionPositionReaches)
      if (auto const place = find(reach, clearsName))
        return *place;
  return getPlace(0);
}

// Longer than wide: which corner points is seen at any angle.
std::vector<m2::PointD> const & GetEdgeTriangle()
{
  static std::vector<m2::PointD> const kTriangle = {{0, -8}, {5.5, 4.5}, {-5.5, 4.5}};
  return kTriangle;
}
}  // namespace

void PointDirection::Set(ms::LatLon const & point, std::string const & name)
{
  m_target = {point, name};
  m_isReached = false;
}

bool PointDirection::OnPosition(ms::LatLon const & position)
{
  if (!m_target || m_isReached || ms::DistanceOnEarth(position, m_target->m_point) > kPointReachedMeters)
    return false;
  m_isReached = true;
  return true;
}

std::string PointDirection::GetDistance(ms::LatLon const & position) const
{
  if (!m_target)
    return {};
  return platform::Distance::CreateFormatted(ms::DistanceOnEarth(position, m_target->m_point)).ToString();
}

std::string PointDirection::Save() const
{
  if (!m_target)
    return {};
  return strings::to_string_dac(m_target->m_point.m_lat, kSavedDigits) + kSavedDelimiter +
         strings::to_string_dac(m_target->m_point.m_lon, kSavedDigits) + kSavedDelimiter + (m_isReached ? "1" : "0") +
         kSavedDelimiter + m_target->m_name;
}

PointDirection PointDirection::Restore(std::string const & saved)
{
  std::array<std::string, 3> fields;
  size_t from = 0;
  for (auto & field : fields)
  {
    size_t const to = saved.find(kSavedDelimiter, from);
    if (to == std::string::npos)
      return {};
    field = saved.substr(from, to - from);
    from = to + 1;
  }
  ms::LatLon point;
  if (!strings::to_double(fields[0], point.m_lat) || !strings::to_double(fields[1], point.m_lon) || !point.IsValid())
    return {};
  PointDirection direction;
  direction.Set(point, saved.substr(from));
  direction.m_isReached = fields[2] == "1";
  return direction;
}

DirectionMarks GetDirectionMarks(DirectionScene const & scene)
{
  double const scale = scene.m_screen.m_pxPerPoint;
  double const inset = (kDirectionMarkReach + kDirectionGap) * scale;
  SeenMap const seen(scene.m_screen, scene.m_panelWidth);
  auto const isClear = [&](m2::PointD const & mark)
  { return IsClearOfControls(scene.m_screen, MakeBox(mark, {2 * inset, 2 * inset})); };

  m2::PointD const target = scene.m_center + scene.m_tilt.Project(scene.m_target);
  // Where it is seen; `arrow` if only a part of its mark is.
  std::optional<m2::PointD> position, arrow;
  if (scene.m_position)
  {
    m2::PointD const place = scene.m_center + scene.m_tilt.Project(*scene.m_position);
    if (seen.Has(place, inset))
      position = place;
    if (seen.Has(place, -kDirectionPositionReach * scale))
      arrow = place;
  }
  auto const getText = [&](m2::PointD const & mark, m2::PointD const & side) -> std::optional<m2::PointD>
  {
    if (!scene.m_position)
      return {};
    return GetTextPlace(scene, seen, mark, side, arrow);
  };
  auto const atTarget = [&]
  {
    DirectionMarks marks;
    marks.m_target = target;
    marks.m_text = getText(target, {0, 1});
    return marks;
  };
  bool const isTargetIn = seen.Has(target, inset);
  if (isTargetIn && isClear(target))
    return atTarget();

  m2::PointD const size(scene.m_screen.m_rect.SizeX(), scene.m_screen.m_rect.SizeY());
  double const positionRoom = (kDirectionPositionReach + kDirectionMarkReach) * scale;
  // On the way to the target from there: before the controls on it and off the position; or, where there is no such
  // place, at the edge if it `mayCover` them.
  auto const getEdge = [&](m2::PointD const & from, bool mayCover) -> std::optional<DirectionMarks>
  {
    // A line on the ground is one on the leaned map too, but the target may be behind the camera: by a point near.
    m2::PointD const ground = scene.m_tilt.Unproject(from - scene.m_center);
    m2::PointD const way = scene.m_target - ground;
    double const wayPx = way.Length();
    if (wayPx < 1)
      return {};
    m2::PointD const to = (scene.m_center + scene.m_tilt.Project(ground + way / wayPx) - from).Normalize();
    // The last place in the seen map, and not beyond a target under a control.
    double last = 0;
    double out = size.x + size.y;
    while (out - last > 0.1)
    {
      double const middle = (last + out) / 2;
      (seen.Has(from + to * middle, inset) ? last : out) = middle;
    }
    if (isTargetIn)
      last = std::min(last, (target - from).Length());
    double clear = last;
    while (clear > 0 && !(isClear(from + to * clear) && (!arrow || arrow->Length(from + to * clear) > positionRoom)))
      clear -= scale;
    if (clear <= 0)
    {
      if (!mayCover)
        return {};
      clear = last;
    }
    m2::PointD const mark = from + to * clear;
    double const angle = math::RadToDeg(std::atan2(to.x, -to.y));
    return DirectionMarks{
        .m_target = {}, .m_edge = mark, .m_angle = angle < 0 ? angle + 360 : angle, .m_text = getText(mark, -to)};
  };

  m2::PointD const middle = GetScaleRingRoom(size, scene.m_screen.m_isRound, scene.m_panelWidth, {}).m_center;
  if (position)
    if (auto const marks = getEdge(*position, false /* mayCover */))
      return *marks;
  if (auto const marks = getEdge(middle, false /* mayCover */))
    return *marks;
  if (!isTargetIn)
    if (auto const marks = getEdge(position.value_or(middle), true /* mayCover */))
      return *marks;
  return atTarget();
}

bool IsOnDirectionMark(DirectionMarks const & marks, m2::PointD const & tap, double radius)
{
  auto const isNear = [&](std::optional<m2::PointD> const & mark) { return mark && mark->Length(tap) <= radius; };
  return isNear(marks.m_target) || isNear(marks.m_edge);
}

std::vector<PickMarkPart> GetDirectionTargetMark(View view)
{
  auto const [ink, edge] = GetPickMarkColors(view, true /* hasTarget */);
  auto const ring = MakePickCircle(kDirectionRingRadius);
  return {{ring, kDirectionLineWidth + 2 * kDirectionHaloWidth, edge},
          {MakePickCircle(kDirectionRingRadius), 0, edge},
          {ring, kDirectionLineWidth, ink},
          {MakePickCircle(kDirectionDotRadius), 0, ink}};
}

std::vector<PickMarkPart> GetDirectionEdgeMark(View view)
{
  auto const [ink, edge] = GetPickMarkColors(view, true /* hasTarget */);
  return {{GetEdgeTriangle(), 2 * kDirectionHaloWidth, edge}, {GetEdgeTriangle(), 0, ink}};
}
}  // namespace wearable
