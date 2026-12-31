#include "testing/testing.hpp"

#include "wearable/glide_picture.hpp"
#include "wearable/position_heading.hpp"
#include "wearable/tilt.hpp"

#include "geometry/mercator.hpp"

#include "base/math.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <numbers>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace glide_picture_tests
{
using namespace wearable;

double constexpr kFrame = 1.0 / 60;
double constexpr kLat = 46.62;
double constexpr kLon = 14.30;

// The smallest and the largest of both watches.
std::vector<GlideScreen> const kScreens = {
    {.m_sizePx = {324, 394}, .m_isRound = false, .m_pxPerPoint = 2, .m_tileSizePx = 512},
    {.m_sizePx = {422, 514}, .m_isRound = false, .m_pxPerPoint = 2, .m_tileSizePx = 512},
    {.m_sizePx = {384, 384}, .m_isRound = true, .m_pxPerPoint = 2, .m_tileSizePx = 512},
    {.m_sizePx = {480, 480}, .m_isRound = true, .m_pxPerPoint = 2, .m_tileSizePx = 512}};

GlidePicture MakePicture()
{
  GlidePicture picture;
  picture.m_center = mercator::FromLatLon(kLat, kLon);
  picture.m_zoom = 16;
  picture.m_position = picture.m_latestPosition = picture.m_center;
  picture.m_mark.m_arrowSize = 9;
  picture.m_mark.m_angle = 0;
  picture.m_mark.m_edge = 1.5;
  return picture;
}

// Apart from the rule's own geometry: the whole screen by a grid, the arrow's outline as the apps draw it and the
// circles by their radius.
double MeasureShift(GlidePicture const & from, GlidePicture const & to, GlideScreen const & screen)
{
  struct Map
  {
    Map(GlidePicture const & picture, GlideScreen const & screen)
      : m_picture(picture)
      , m_scale(screen.m_tileSizePx * std::pow(2, picture.m_zoom) / 360)
      , m_middle(screen.m_sizePx * 0.5 + picture.m_centerOffsetPx)
      , m_tilt(MakeTilt(picture.m_tilt, screen.m_sizePx.y))
      , m_cos(std::cos(math::DegToRad(picture.m_heading)))
      , m_sin(std::sin(math::DegToRad(picture.m_heading)))
    {}

    m2::PointD To(m2::PointD const & p) const
    {
      double const east = (p.x - m_picture.m_center.x) * m_scale;
      double const north = (p.y - m_picture.m_center.y) * m_scale;
      return m_middle + m_tilt.Project({east * m_cos - north * m_sin, -east * m_sin - north * m_cos});
    }

    m2::PointD From(m2::PointD const & px) const
    {
      auto const d = m_tilt.Unproject(px - m_middle);
      return m_picture.m_center +
             m2::PointD((d.x * m_cos - d.y * m_sin) / m_scale, (-d.x * m_sin - d.y * m_cos) / m_scale);
    }

    GlidePicture const & m_picture;
    double m_scale;
    m2::PointD m_middle;
    Tilt m_tilt;
    double m_cos;
    double m_sin;
  };
  Map const before(from, screen), after(to, screen);

  double shift = 0;
  int constexpr kGrid = 40;
  auto const middle = screen.m_sizePx * 0.5;
  for (int i = 0; i <= kGrid; ++i)
  {
    for (int j = 0; j <= kGrid; ++j)
    {
      m2::PointD const px(screen.m_sizePx.x * i / kGrid, screen.m_sizePx.y * j / kGrid);
      if (!screen.m_isRound || px.Length(middle) <= middle.x)
        shift = std::max(shift, px.Length(after.To(before.From(px))));
    }
  }

  auto const outline = [&](GlidePicture const & picture, Map const & map)
  {
    auto const & mark = picture.m_mark;
    double const angle = math::DegToRad(mark.m_angle - picture.m_heading);
    std::vector<m2::PointD> points;
    for (auto const & p : {m2::PointD(0, -1), {0.75, 0.8}, {0, 0.35}, {-0.75, 0.8}})
    {
      double const x = p.x * mark.m_arrowSize, y = p.y * mark.m_arrowSize - mark.m_arrowOffset;
      points.push_back(map.To(*picture.m_position) + m2::PointD(x * std::cos(angle) - y * std::sin(angle),
                                                                x * std::sin(angle) + y * std::cos(angle)) *
                                                         screen.m_pxPerPoint);
    }
    return points;
  };
  auto const a = outline(from, before), b = outline(to, after);
  for (size_t i = 0; i < a.size(); ++i)
    shift = std::max(shift, a[i].Length(b[i]));
  return std::max(shift, before.To(*from.m_position).Length(after.To(*to.m_position)) +
                             std::abs(from.m_mark.m_dotRadius - to.m_mark.m_dotRadius) * screen.m_pxPerPoint);
}

UNIT_TEST(GlidePicture_EachPartIsMeasured)
{
  auto const picture = MakePicture();
  for (auto const & screen : kScreens)
  {
    auto const shift = [&](std::function<void(GlidePicture &)> const & change)
    {
      auto next = picture;
      change(next);
      double const back = GetShiftPx(next, picture, screen);
      double const there = GetShiftPx(picture, next, screen);
      TEST_ALMOST_EQUAL_ABS(there, back, std::max(0.02, there * 0.1), ());
      TEST_EQUAL(IsShiftSeen(picture, next, screen), there >= kSeenShiftPx, ());
      return there;
    };
    TEST_LESS(shift([](auto &) {}), 1e-9, ());

    // The arrow's far corner, 21 to 23 pixels from its middle.
    TEST_ALMOST_EQUAL_ABS(shift([](auto & p) { p.m_mark.m_angle = 1; }), 0.4, 0.03, ());
    // The map's rim or corner; the arrow stays on it.
    auto const half = screen.m_sizePx / 2;
    double const reach = screen.m_isRound ? half.x : half.Length();
    TEST_ALMOST_EQUAL_ABS(shift([](auto & p) { p.m_heading = 0.5; }), reach * math::DegToRad(0.5), 0.02, ());
    // Turned with the map or not, the arrow looks up: only the map turns.
    TEST_ALMOST_EQUAL_ABS(shift([](auto & p) { p.m_heading = p.m_mark.m_angle = 0.5; }), reach * math::DegToRad(0.5),
                          0.02, ());
    // Around a place low on the screen the top is farther.
    TEST_ALMOST_EQUAL_ABS(shift([](auto & p) { p.m_centerOffsetPx.y = 3; }), 3.0, 1e-6, ());
    TEST_ALMOST_EQUAL_ABS(shift([](auto & p) { p.m_zoom += 0.01; }), reach * (std::exp2(0.01) - 1), 0.02, ());
    TEST_GREATER(shift([](auto & p) { p.m_tilt = 1; }), kSeenShiftPx, ());

    // Two meters east: the position on a still map, and the map under a followed one.
    double const meters =
        2 / mercator::DistanceOnEarth(picture.m_center, picture.m_center + m2::PointD(1e-3, 0)) * 1e-3;
    double const px = meters * 512 * std::exp2(16) / 360;
    TEST_ALMOST_EQUAL_ABS(shift([&](auto & p) { p.m_position->x += meters; }), px, 0.01, ());
    TEST_ALMOST_EQUAL_ABS(shift([&](auto & p) { p.m_center.x = p.m_position->x += meters; }), px, 0.01, ());

    TEST_ALMOST_EQUAL_ABS(shift([](auto & p) { p.m_mark.m_arrowSize += 0.1; }), 0.22, 0.03, ());
    TEST_ALMOST_EQUAL_ABS(shift([](auto & p) { p.m_mark.m_arrowOffset += 0.1; }), 0.2, 0.01, ());
  }
}

UNIT_TEST(GlidePicture_CirclesAndWhatComesAndGoes)
{
  auto const & screen = kScreens.front();
  auto picture = MakePicture();
  picture.m_mark.m_dotRadius = 6;
  picture.m_accuracyMeters = 20;
  auto const shift = [&](std::function<void(GlidePicture &)> const & change)
  {
    auto next = picture;
    change(next);
    return GetShiftPx(picture, next, screen);
  };
  TEST_LESS(shift([](auto &) {}), 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(shift([](auto & p) { p.m_mark.m_dotRadius = 5.9; }), 0.2, 1e-6, ());
  // 0.82 m in a pixel at this zoom and latitude.
  TEST_ALMOST_EQUAL_ABS(shift([](auto & p) { p.m_accuracyMeters = 24; }), 4 / 0.82, 0.05, ());
  // Cut to the same circle.
  auto poor = picture, poorer = picture;
  poor.m_accuracyMeters = 500;
  poorer.m_accuracyMeters = 900;
  TEST_LESS(GetShiftPx(poor, poorer, screen), 1e-9, ());

  double constexpr kInfinity = std::numeric_limits<double>::infinity();
  TEST_EQUAL(shift([](auto & p) { p.m_position.reset(); }), kInfinity, ());
  TEST_EQUAL(shift([](auto & p) { p.m_latestPosition->x += 1e-9; }), kInfinity, ());
  TEST_EQUAL(shift([](auto & p) { p.m_accuracyMeters = 0; }), kInfinity, ());
  TEST_EQUAL(shift([](auto & p) { p.m_mark.m_dotRadius = 0; }), kInfinity, ());
  TEST_EQUAL(shift([](auto & p) { p.m_mark.m_arrowSize = 0; }), kInfinity, ());
  TEST_EQUAL(shift([](auto & p) { p.m_isDimmed = true; }), kInfinity, ());

  // Without a position only the map counts.
  auto empty = picture;
  empty.m_position.reset();
  auto turned = empty;
  TEST_LESS(GetShiftPx(empty, turned, screen), 1e-9, ());
  turned.m_heading = 1;
  TEST_GREATER(GetShiftPx(empty, turned, screen), 4, ());
}

// The points by the edge are the farthest ones, wherever the map turns about and however it is leaned.
UNIT_TEST(GlidePicture_NothingMovesFarther)
{
  double most = 0;
  for (auto const & screen : kScreens)
  {
    for (double const tilt : {0.0, 20.0, 35.0})
    {
      for (m2::PointD const & offset : {m2::PointD(0, 0), m2::PointD(0, 90), m2::PointD(70, 60)})
      {
        for (double const heading : {0.0, 35.0, 200.0})
        {
          auto from = MakePicture();
          from.m_heading = heading;
          from.m_tilt = tilt;
          from.m_centerOffsetPx = offset;
          auto turned = from;
          turned.m_heading += 0.1;
          auto moved = from;
          moved.m_center.x += 2e-6;
          auto zoomed = from;
          zoomed.m_zoom += 0.002;
          for (auto const & to : {turned, moved, zoomed})
          {
            double const missed = MeasureShift(from, to, screen) - GetShiftPx(from, to, screen);
            TEST_LESS(missed, 0.1, (tilt, offset, heading));
            most = std::max(most, missed);
          }
        }
      }
    }
  }
  LOG(LINFO, ("Most missed by the points at the edge:", most, "px"));
}

// Gaussian noise of the same numbers on every platform (std::normal_distribution is not).
class Noise
{
public:
  double operator()(double sigma)
  {
    double const u1 = static_cast<double>(m_random() - m_random.min()) / (m_random.max() - m_random.min() + 1.0);
    double const u2 = static_cast<double>(m_random() - m_random.min()) / (m_random.max() - m_random.min() + 1.0);
    return sigma * std::sqrt(-2 * std::log(std::max(u1, 1e-12))) * std::cos(2 * std::numbers::pi * u2);
  }

private:
  std::mt19937 m_random{20261231};
};

// The glide of both apps (MapModel's stepShown): the core's means, the position, the map's turn and the mark.
class Glide
{
public:
  Glide(MapTurn turn, GlideScreen const & screen) : m_turn(turn), m_screen(screen)
  {
    m_heading.SetCompassFilter(5);
    m_heading.SetOuting(true);
    m_shown = m_latest = mercator::FromLatLon(kLat, kLon);
  }

  bool OnCompass(double degrees, double t) { return m_heading.OnCompass(std::fmod(degrees + 720, 360), t); }

  void OnFix(ms::LatLon const & at, double course, double speed, double t)
  {
    m_heading.OnFix(at.m_lat, at.m_lon, 5, course, speed, t);
    m_marker.SetAccuracy(5, t);
    m_latest = mercator::FromLatLon(at);
  }

  // Whether all is at rest.
  bool Step(double t, double seconds)
  {
    m_heading.Advance(t);
    double const course = m_heading.GetCourse().value_or(-1);
    double const look = m_heading.GetLook().value_or(-1);
    m_map = TurnMap(m_turn, m_map, course, look, false);
    bool const isGliding = GlideMap(seconds);
    m_marker.Aim(true, course, look, m_heading.GetLastWay().value_or(-1), m_turn != MapTurn::NorthUp);
    m_marker.Step(seconds);
    return !isGliding && m_marker.IsSettled() && m_heading.IsSettled();
  }

  double GetPause(GlidePicture const & drawn, double t) const
  {
    return GetGlidePause(drawn, Get(), m_heading, m_marker, GetAim(), t, m_screen);
  }

  void EndPause(double from, double to)
  {
    GlideMap(to - from);
    StepMark(m_marker, m_heading, GetAim(), from, to);
  }

  GlidePicture Get() const
  {
    GlidePicture picture;
    picture.m_center = m_shown;
    picture.m_zoom = 16;
    picture.m_heading = m_shownMap;
    if (m_turn != MapTurn::NorthUp)
      picture.m_centerOffsetPx = {0, m_screen.m_sizePx.y / 6};
    picture.m_position = m_shown;
    picture.m_latestPosition = m_latest;
    picture.m_mark = m_marker.Get(View::Light);
    picture.m_accuracyMeters = picture.m_mark.m_hasAccuracy ? m_marker.GetAccuracyMeters() : 0;
    return picture;
  }

private:
  bool GlideMap(double seconds)
  {
    double const left = std::remainder(m_map - m_shownMap, 360.0);
    bool const isTurned = std::abs(left) <= 0.5;
    m_shownMap = isTurned ? m_map : std::fmod(m_shownMap + left * (1 - std::exp(-seconds / 0.12)) + 360, 360);
    m_shown = m_shown + (m_latest - m_shown) * (1 - std::exp(-seconds / 0.3));
    bool const isThere = mercator::DistanceOnEarth(m_shown, m_latest) < 0.3;
    if (isThere)
      m_shown = m_latest;
    return !isThere || !isTurned;
  }

  GlideAim GetAim() const
  {
    return {.m_turn = m_turn,
            .m_isOuting = true,
            .m_isFollowing = true,
            .m_isMapTurned = m_turn != MapTurn::NorthUp,
            .m_mapHeading = m_map};
  }

  MapTurn m_turn;
  GlideScreen m_screen;
  PositionHeading m_heading;
  PositionMarker m_marker;
  double m_map = 0;
  double m_shownMap = 0;
  m2::PointD m_latest;
  m2::PointD m_shown;
};

// One row of readings: 20 s standing, the wrist turned by ±10° and trembling; 30 s of a walk with a turn to the right,
// the arm swinging; 15 s standing, the wrist turned slowly by 60°, then still.
double constexpr kWalkFrom = 20;
double constexpr kWalkTo = 50;
double constexpr kEnd = 80;

struct Replayed
{
  int m_frames = 0;
  int m_steps = 0;
  int m_drawn = 0;
  // The largest shift between what is on the screen and what the glide stepped and drawn at each frame shows then.
  double m_most = 0;
  double m_atRest = 0;
};

Replayed Replay(MapTurn turn, GlideScreen const & screen)
{
  Glide before(turn, screen), glide(turn, screen);
  Noise noise;
  Replayed result;
  std::optional<GlidePicture> drawn;
  double nextCompass = 0, nextFix = 0;
  double north = 0, east = 0;
  double lastStep = 0, nextStep = 0;
  bool wasResting = false, isResting = false;
  for (int i = 1; i * kFrame < kEnd; ++i)
  {
    double const t = i * kFrame;
    double const way = t < 35 ? 40 : 130;
    // The readings since the last frame.
    std::vector<std::function<bool(Glide &)>> news;
    if (t >= nextCompass)
    {
      double look = way + noise(1.5);
      if (t < kWalkFrom)
        look += 10 * std::sin(std::numbers::pi * t);
      else if (t < kWalkTo)
        look += 20 * std::sin(2 * std::numbers::pi * 0.9 * t);
      else
        look = 130 + std::clamp((t - kWalkTo - 5) / 10, 0.0, 1.0) * 60 + (t < 70 ? noise(1.5) : 0);
      news.push_back([look, t](Glide & glide) { return glide.OnCompass(look, t); });
      nextCompass += 1.0 / 16;
    }
    if (t >= nextFix)
    {
      bool const isWalking = t >= kWalkFrom && t < kWalkTo;
      if (isWalking)
      {
        north += 1.4 * std::cos(math::DegToRad(way));
        east += 1.4 * std::sin(math::DegToRad(way));
      }
      // Standing for long the filter of the distance gives no positions.
      if (t < 3 || isWalking)
      {
        ms::LatLon const at(kLat + (north + noise(0.5)) / 111'320, kLon + (east + noise(0.5)) / 76'480);
        double const course = isWalking ? std::fmod(way + noise(6) + 360, 360) : -1;
        double const speed = isWalking ? 1.4 : 0.1;
        news.push_back([=](Glide & glide)
        {
          glide.OnFix(at, course, speed, t);
          return true;
        });
      }
      nextFix += 1;
    }

    bool isWoken = false;
    for (auto const & tell : news)
      isWoken = tell(before) || isWoken;
    if (!wasResting || isWoken)
    {
      wasResting = before.Step(t, kFrame);
      ++result.m_frames;
    }

    bool const isStep = !isResting && t >= nextStep;
    auto const endPause = [&]
    {
      if (isResting || t - lastStep < 1.5 * kFrame)
        return;
      glide.EndPause(lastStep, t - kFrame);
      lastStep = t - kFrame;
    };
    // The watches tell the compass first (Wear OS, only a reading that is taken ends a pause) or end the pause first.
    if (isStep || (isWoken && !screen.m_isRound))
      endPause();
    for (auto const & tell : news)
      if (tell(glide))
        endPause();
    if (isStep || isWoken)
    {
      isResting = glide.Step(t, kFrame);
      auto const next = glide.Get();
      ++result.m_steps;
      // The last picture of a glide is drawn anyway, as the apps do.
      if (!drawn || isResting || IsShiftSeen(*drawn, next, screen))
      {
        drawn = next;
        ++result.m_drawn;
      }
      lastStep = t;
      nextStep = t + kFrame / 2 + glide.GetPause(*drawn, t);
    }
    double const shift = MeasureShift(*drawn, before.Get(), screen);
    result.m_most = std::max(result.m_most, shift);
    if (isResting && wasResting)
      result.m_atRest = std::max(result.m_atRest, shift);
  }
  TEST(isResting && wasResting, ("The glide ends"));
  return result;
}

UNIT_TEST(GlidePicture_ReplayedRowIsDrawnAsBefore)
{
  for (auto const & screen : kScreens)
  {
    for (auto const & [name, turn] : {std::pair(std::string("north up"), MapTurn::NorthUp),
                                      {"along the way", MapTurn::AlongWay},
                                      {"by the compass", MapTurn::AlongCompass}})
    {
      auto const replayed = Replay(turn, screen);
      LOG(LINFO, (screen.m_sizePx, name, "frames:", replayed.m_frames, "steps:", replayed.m_steps,
                  "pictures:", replayed.m_drawn, "at most", replayed.m_most, "px off, at rest", replayed.m_atRest));
      TEST_LESS(replayed.m_most, kSeenShiftPx + 0.02, (screen.m_sizePx, name));
      TEST_LESS(replayed.m_atRest, 1e-6, (screen.m_sizePx, name));
      TEST_LESS(replayed.m_drawn, replayed.m_frames / 5, (screen.m_sizePx, name));
      TEST_LESS(replayed.m_steps, replayed.m_frames / 3, (screen.m_sizePx, name));
    }
  }
}

// However slow, a movement adds up: it is not compared with the step before.
UNIT_TEST(GlidePicture_SlowMovementAddsUp)
{
  auto const & screen = kScreens.front();
  auto const start = MakePicture();
  auto drawn = start;
  auto next = start;
  int pictures = 0;
  for (int i = 1; i <= 3000; ++i)
  {
    next.m_mark.m_angle = i * 0.01;
    auto last = next;
    last.m_mark.m_angle -= 0.01;
    TEST(!IsShiftSeen(last, next, screen), ());
    if (!IsShiftSeen(drawn, next, screen))
      continue;
    drawn = next;
    ++pictures;
  }
  // 30° by some 1.3° each.
  TEST_GREATER(pictures, 20, ());
  TEST_LESS(pictures, 28, ());
  TEST_LESS(next.m_mark.m_angle - drawn.m_mark.m_angle, 1.4, ());
}
}  // namespace glide_picture_tests
