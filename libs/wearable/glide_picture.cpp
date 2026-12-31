#include "wearable/glide_picture.hpp"

#include "wearable/scale_ring.hpp"
#include "wearable/tilt.hpp"

#include "geometry/mercator.hpp"

#include "base/math.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace wearable
{
namespace
{
// The map turns around a point inside the screen: the farthest points are by its edge.
size_t constexpr kEdgePoints = 8;

double constexpr kFrameSeconds = 1.0 / 60;
// Longer pauses spare hardly any steps more.
int constexpr kMaxPauseFrames = 9;
// The arrows of the guidance and the compass button go by the look itself, by a degree.
double constexpr kLookDegrees = 1;

m2::PointD Turn(m2::PointD const & point, double degrees)
{
  double const angle = math::DegToRad(degrees);
  double const c = std::cos(angle), s = std::sin(angle);
  return {point.x * c - point.y * s, point.x * s + point.y * c};
}

// From the map to the screen and back, as WearableFramework::ToScreen and FromScreen.
class Camera
{
public:
  Camera(GlidePicture const & picture, GlideScreen const & screen)
    : m_center(picture.m_center)
    , m_heading(picture.m_heading)
    , m_pxPerUnit(screen.m_tileSizePx * std::exp2(picture.m_zoom) / mercator::Bounds::kRangeX)
    , m_anchor(screen.m_sizePx / 2 + picture.m_centerOffsetPx)
    , m_tilt(MakeTilt(picture.m_tilt, screen.m_sizePx.y))
  {}

  m2::PointD ToScreen(m2::PointD const & point) const
  {
    m2::PointD const north((point.x - m_center.x) * m_pxPerUnit, (m_center.y - point.y) * m_pxPerUnit);
    return m_anchor + m_tilt.Project(Turn(north, -m_heading));
  }

  m2::PointD FromScreen(m2::PointD const & px) const
  {
    auto const north = Turn(m_tilt.Unproject(px - m_anchor), m_heading);
    return {m_center.x + north.x / m_pxPerUnit, m_center.y - north.y / m_pxPerUnit};
  }

private:
  m2::PointD m_center;
  double m_heading;
  double m_pxPerUnit;
  m2::PointD m_anchor;
  Tilt m_tilt;
};

std::array<m2::PointD, kEdgePoints> GetEdge(GlideScreen const & screen)
{
  std::array<m2::PointD, kEdgePoints> points;
  auto const half = screen.m_sizePx / 2;
  for (size_t i = 0; i < kEdgePoints; ++i)
  {
    auto const direction = Turn({0, -1}, 360.0 * i / kEdgePoints);
    // The square's points: its corners and the middles of its sides.
    double const reach = screen.m_isRound ? 1 : 1 / std::max(std::abs(direction.x), std::abs(direction.y));
    points[i] = {half.x * (1 + direction.x * reach), half.y * (1 + direction.y * reach)};
  }
  return points;
}

// PositionMark's arrow, its edge around it, on the screen.
std::array<m2::PointD, 3> GetArrow(m2::PointD const & at, GlidePicture const & picture, double pxPerPoint)
{
  auto const & mark = picture.m_mark;
  double const size = mark.m_arrowSize + mark.m_edge;
  std::array<m2::PointD, 3> corners{m2::PointD(0, -1), {0.75, 0.8}, {-0.75, 0.8}};
  for (auto & corner : corners)
  {
    corner = at + Turn({corner.x * size, corner.y * size - mark.m_arrowOffset}, mark.m_angle - picture.m_heading) *
                      pxPerPoint;
  }
  return corners;
}

double GetAccuracyPx(GlidePicture const & picture, GlideScreen const & screen)
{
  auto const lat = mercator::YToLat(picture.m_position->y);
  return GetAccuracyRadius(picture.m_accuracyMeters / GetMetersPerPixel(lat, picture.m_zoom, screen.m_tileSizePx),
                           screen.m_sizePx.x, screen.m_sizePx.y);
}

// Whether the marks are of the same parts, only elsewhere.
bool IsSameMark(GlidePicture const & from, GlidePicture const & to)
{
  auto const & a = from.m_mark;
  auto const & b = to.m_mark;
  return (a.m_dotRadius > 0) == (b.m_dotRadius > 0) && (a.m_arrowSize > 0) == (b.m_arrowSize > 0) &&
         a.m_edge == b.m_edge && (from.m_accuracyMeters > 0) == (to.m_accuracyMeters > 0) &&
         from.m_isDimmed == to.m_isDimmed;
}

double GetMarkShiftPx(GlidePicture const & from, GlidePicture const & to, GlideScreen const & screen)
{
  if (from.m_position.has_value() != to.m_position.has_value() || from.m_latestPosition != to.m_latestPosition)
    return std::numeric_limits<double>::infinity();
  if (!from.m_position)
    return 0;
  if (!IsSameMark(from, to))
    return std::numeric_limits<double>::infinity();

  auto const a = Camera(from, screen).ToScreen(*from.m_position);
  auto const b = Camera(to, screen).ToScreen(*to.m_position);
  double const moved = a.Length(b);
  double shift = moved + std::abs(from.m_mark.m_dotRadius - to.m_mark.m_dotRadius) * screen.m_pxPerPoint;
  if (from.m_accuracyMeters > 0)
    shift = std::max(shift, moved + std::abs(GetAccuracyPx(from, screen) - GetAccuracyPx(to, screen)));
  if (from.m_mark.m_arrowSize > 0)
  {
    auto const before = GetArrow(a, from, screen.m_pxPerPoint);
    auto const after = GetArrow(b, to, screen.m_pxPerPoint);
    for (size_t i = 0; i < before.size(); ++i)
      shift = std::max(shift, before[i].Length(after[i]));
  }
  return shift;
}

double GetMapShiftPx(GlidePicture const & from, GlidePicture const & to, GlideScreen const & screen)
{
  Camera const before(from, screen);
  Camera const after(to, screen);
  double shift = 0;
  for (auto const & point : GetEdge(screen))
    shift = std::max(shift, point.Length(after.ToScreen(before.FromScreen(point))));
  return shift;
}

// A frame of the map and of the position on it, as both apps step them; whether they go on.
bool Glide(GlidePicture & picture, GlideAim const & aim)
{
  bool isGliding = false;
  if (picture.m_position)
  {
    auto & shown = *picture.m_position;
    auto const & latest = *picture.m_latestPosition;
    shown += (latest - shown) * (1 - std::exp(-kFrameSeconds / kPositionGlideSeconds));
    if (mercator::DistanceOnEarth(shown, latest) < kPositionThereMeters)
      shown = latest;
    else
      isGliding = true;
  }
  if (!aim.m_isFollowing)
    return isGliding;
  if (picture.m_position)
    picture.m_center = *picture.m_position;
  double const left = std::remainder(aim.m_mapHeading - picture.m_heading, 360.0);
  if (std::abs(left) <= kMapTurnedDegrees)
  {
    picture.m_heading = aim.m_mapHeading;
    return isGliding;
  }
  picture.m_heading += left * (1 - std::exp(-kFrameSeconds / kMapTurnGlideSeconds));
  return true;
}

struct Courses
{
  double m_way = -1;
  double m_look = -1;
};

// As both apps step the mark at a frame.
Courses StepMarkOnce(PositionMarker & marker, PositionHeading & heading, GlideAim const & aim, double seconds,
                     double step)
{
  heading.Advance(seconds);
  Courses const courses{heading.GetWayCourse(aim.m_routeCourse), heading.GetLook().value_or(-1)};
  marker.Aim(aim.m_isOuting, courses.m_way, courses.m_look, heading.GetLastWay().value_or(-1),
             aim.m_isFollowing && aim.m_isMapTurned);
  marker.Step(step);
  return courses;
}
}  // namespace

double GetShiftPx(GlidePicture const & from, GlidePicture const & to, GlideScreen const & screen)
{
  return std::max(GetMapShiftPx(from, to, screen), GetMarkShiftPx(from, to, screen));
}

bool IsShiftSeen(GlidePicture const & drawn, GlidePicture const & next, GlideScreen const & screen)
{
  return GetShiftPx(drawn, next, screen) >= kSeenShiftPx;
}

double GetGlidePause(GlidePicture const & drawn, GlidePicture const & next, PositionHeading heading,
                     PositionMarker marker, GlideAim const & aim, double seconds, GlideScreen const & screen)
{
  double const look = heading.GetLook().value_or(-1);
  auto picture = next;
  int frame = 1;
  for (; frame <= kMaxPauseFrames; ++frame)
  {
    auto const courses = StepMarkOnce(marker, heading, aim, seconds + frame * kFrameSeconds, kFrameSeconds);
    if (TurnMap(aim.m_turn, aim.m_mapHeading, courses.m_way, courses.m_look, false /* force */) != aim.m_mapHeading ||
        IsMapTurned(aim.m_turn, aim.m_isMapTurned, courses.m_way, courses.m_look) != aim.m_isMapTurned ||
        std::abs(std::remainder(courses.m_look - look, 360.0)) >= kLookDegrees)
    {
      break;
    }
    bool const isGliding = Glide(picture, aim) || !marker.IsSettled() || !heading.IsSettled();
    picture.m_mark = marker.Get(aim.m_view);
    if (!isGliding || IsShiftSeen(drawn, picture, screen))
      break;
  }
  return (frame - 1) * kFrameSeconds;
}

void StepMark(PositionMarker & marker, PositionHeading & heading, GlideAim const & aim, double fromSeconds,
              double toSeconds)
{
  while (fromSeconds < toSeconds)
  {
    double const step = std::min(kFrameSeconds, toSeconds - fromSeconds);
    fromSeconds += step;
    StepMarkOnce(marker, heading, aim, fromSeconds, step);
  }
}
}  // namespace wearable
