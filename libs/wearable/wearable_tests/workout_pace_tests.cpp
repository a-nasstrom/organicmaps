#include "testing/testing.hpp"

#include "wearable/workout_session.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// The way and the moving time of a workout go together (run report wearos-2, P2-2: an average of 5:57 a mile for a
// real 8:56): whatever way is counted has its time counted, whatever is dropped has its time dropped.
namespace workout_pace_tests
{
using namespace wearable;

struct Leg
{
  enum class Kind
  {
    Move,
    Stand,
    // The GPS silent, on the move or standing.
    SilentMove,
    SilentStand,
    // Walking on, the positions stuck where the user stood last.
    Stuck,
    // Walking on, its positions given all at once at its end, each with its own time.
    Late,
    // The positions a way off from here on, meters.
    Jump,
    // A pause by hand: standing, walked on, or standing, the GPS silent from its middle on and a jump at its end.
    Hand,
    HandMove,
    HandJump,
    // Faster than the kind goes.
    Vehicle,
    // Positions too inaccurate for the way.
    Inaccurate,
  };
  Kind m_kind;
  double m_value;
};

struct Setup
{
  double m_speed = 1.46;
  double m_filterMeters = 5;
  // The GPS's own speed and the motion coprocessor.
  bool m_hasSensors = false;
  bool m_autoPause = true;
  bool m_isBicycle = false;
};

struct Outing
{
  WorkoutSession::Summary m_summary;
  double m_meters = 0;
  double m_seconds = 0;
};

Outing Go(Setup const & setup, std::vector<Leg> const & legs)
{
  WorkoutSession::Config config;
  if (setup.m_isBicycle)
  {
    config.m_kind = WorkoutKind::Ride;
    config.m_vehicle = routing::VehicleType::Bicycle;
  }
  config.m_autoPause = setup.m_autoPause;
  config.m_distanceFilterMeters = setup.m_filterMeters;
  WorkoutSession session(config, "", 0, 0);

  Outing outing;
  double east = 0;
  std::optional<double> lastEast;
  std::optional<bool> isStill;
  int t = 0;
  enum class Gps
  {
    On,
    Off,
    Stuck,
    Late,
    Inaccurate,
  };
  std::vector<std::pair<double, activity_journal::Fix>> late;
  auto const step = [&](double speed, Gps gps, bool isWay)
  {
    ++t;
    east += speed;
    if (setup.m_hasSensors && isStill != (speed == 0))
      session.OnMotion(t, *(isStill = speed == 0));
    bool const isStuck = gps == Gps::Stuck && lastEast;
    if (gps != Gps::Off && (isStuck || !lastEast || std::abs(east - *lastEast) >= setup.m_filterMeters))
    {
      if (!isStuck)
        lastEast = east;
      activity_journal::Fix fix;
      fix.m_lat = 46.62;
      fix.m_lon = 14.3 + *lastEast / (111'320.0 * std::cos(46.62 * M_PI / 180));
      fix.m_horizontalAccuracy = gps == Gps::Inaccurate ? 60 : 5;
      if (setup.m_hasSensors && !isStuck)
      {
        fix.m_speed = speed;
        fix.m_speedAccuracy = 0.3;
      }
      if (gps == Gps::Late)
        late.emplace_back(t, fix);
      else
        session.OnFix(t, fix);
    }
    session.Tick(t, t * 1000);
    if (isWay && speed > 0)
    {
      outing.m_meters += speed;
      outing.m_seconds += 1;
    }
  };
  for (auto const & leg : legs)
  {
    if (leg.m_kind == Leg::Kind::Jump)
    {
      east += leg.m_value;
      continue;
    }
    bool const isHand =
        leg.m_kind == Leg::Kind::Hand || leg.m_kind == Leg::Kind::HandMove || leg.m_kind == Leg::Kind::HandJump;
    if (isHand)
      session.SetPaused(t, true);
    int seconds = static_cast<int>(leg.m_value);
    if (leg.m_kind == Leg::Kind::HandJump)
      seconds = 40;
    for (int i = 0; i < seconds; ++i)
    {
      switch (leg.m_kind)
      {
      case Leg::Kind::Move: step(setup.m_speed, Gps::On, true); break;
      case Leg::Kind::Stand: step(0, Gps::On, false); break;
      case Leg::Kind::SilentMove: step(setup.m_speed, Gps::Off, true); break;
      case Leg::Kind::SilentStand: step(0, Gps::Off, false); break;
      case Leg::Kind::Stuck: step(setup.m_speed, Gps::Stuck, true); break;
      case Leg::Kind::Late: step(setup.m_speed, Gps::Late, true); break;
      case Leg::Kind::Hand: step(0, Gps::On, false); break;
      case Leg::Kind::HandMove: step(setup.m_speed, Gps::On, false); break;
      case Leg::Kind::HandJump: step(0, i < 20 ? Gps::On : Gps::Off, false); break;
      case Leg::Kind::Vehicle: step(setup.m_isBicycle ? 35 : 11, Gps::On, false); break;
      case Leg::Kind::Inaccurate: step(setup.m_speed, Gps::Inaccurate, true); break;
      case Leg::Kind::Jump: break;
      }
    }
    if (leg.m_kind == Leg::Kind::HandJump)
      east += leg.m_value;
    if (isHand)
      session.SetPaused(t, false);
    for (auto const & [seconds, fix] : late)
      session.OnFix(seconds, fix);
    late.clear();
  }
  session.End(t, t * 1000);
  outing.m_summary = session.GetSummary();
  return outing;
}

double GetMovingBetween(WorkoutSession::Summary const & summary, double from, double to)
{
  double moving = to - from;
  for (auto const & [pausedAt, resumedAt] : summary.m_pauses)
    moving -= std::max(std::min(to, resumedAt) - std::max(from, pausedAt), 0.0);
  return moving;
}

std::string DebugPrint(Setup const & setup)
{
  return "Setup(" + std::to_string(setup.m_speed) + " m/s, filter " + std::to_string(setup.m_filterMeters) +
         (setup.m_hasSensors ? ", sensors" : "") + (setup.m_autoPause ? ", auto-pause" : "") +
         (setup.m_isBicycle ? ", bicycle)" : ")");
}

std::string DebugPrint(Leg const & leg)
{
  static char const * const kNames[] = {"Move", "Stand", "SilentMove", "SilentStand", "Stuck",   "Late",
                                        "Jump", "Hand",  "HandMove",   "HandJump",    "Vehicle", "Inaccurate"};
  return std::string(kNames[static_cast<size_t>(leg.m_kind)]) + " " + std::to_string(static_cast<int>(leg.m_value));
}

// The second case of the report: a hand pause soon after the start, the position 160 m back at Continue,
// then 45 s at 3 m/s. The gap of the GPS was dated in the pause and taken off twice.
UNIT_TEST(WorkoutPace_JumpInAPauseByHand)
{
  using enum Leg::Kind;
  Setup setup;
  setup.m_speed = 3;
  setup.m_filterMeters = 0;
  auto const outing = Go(setup, {{Move, 15}, {HandJump, -160}, {Move, 45}});
  TEST_ALMOST_EQUAL_ABS(outing.m_summary.m_movingSeconds, 60.0, 3.0, (outing.m_summary));
  TEST_ALMOST_EQUAL_ABS(outing.m_summary.m_meters, 180.0, 15.0, (outing.m_summary));
}

// Without auto-pause a subway's minutes ran in the time shown until the first position after it: they are taken out in
// one step, the time shown does not stand for as long while the way goes on.
UNIT_TEST(WorkoutPace_ShownAfterAGap)
{
  WorkoutSession::Config config;
  config.m_autoPause = false;
  WorkoutSession session(config, "", 0, 0);
  auto const walk = [&session](int from, int to, double lon)
  {
    for (int t = from; t < to; ++t)
    {
      activity_journal::Fix fix;
      fix.m_lat = 46.62;
      fix.m_lon = lon + (t - from) * 1.5 / (111'320.0 * std::cos(46.62 * M_PI / 180));
      fix.m_horizontalAccuracy = 5;
      session.OnFix(t, fix);
      session.GetSnapshot(t);
    }
  };
  walk(0, 60, 14.3);
  TEST_ALMOST_EQUAL_ABS(session.GetSnapshot(359).m_shownMovingSeconds, 359.0, 1.0, ());
  walk(360, 420, 14.4);
  auto const snapshot = session.GetSnapshot(420);
  TEST_ALMOST_EQUAL_ABS(snapshot.m_shownMovingSeconds, 120.0, 2.0, ());
  TEST_ALMOST_EQUAL_ABS(snapshot.m_movingSeconds, 120.0, 2.0, ());
  TEST_ALMOST_EQUAL_ABS(snapshot.m_meters, 2 * 59 * 1.5, 8.0, ());
}

// The first case: after a stop the positions stay at it while the user walks on, then come from 100 m farther. The way
// was counted with the seconds since the last position at the stop. Late, they are dated when the stop was told.
UNIT_TEST(WorkoutPace_StuckAtAStop)
{
  using enum Leg::Kind;
  for (auto const kind : {Stuck, Late})
    for (double const filter : {5.0, 20.0})
    {
      Setup setup;
      setup.m_filterMeters = filter;
      auto const outing = Go(setup, {{Move, 75}, {Stand, 100}, {kind, 60}, {SilentMove, 12}, {Move, 80}});
      double const speed = outing.m_summary.m_meters / outing.m_summary.m_movingSeconds;
      TEST_ALMOST_EQUAL_ABS(speed, setup.m_speed, 0.15 * setup.m_speed, (kind == Late, setup, outing.m_summary));
      TEST_ALMOST_EQUAL_ABS(outing.m_summary.m_meters, outing.m_meters, 15.0 + filter, (setup, outing.m_summary));
    }
}

// The current speed after each pause and gap, of positions without the GPS's speed: the way and the time it is of go
// together too (run reports watchos-3 and wearos-3: 83:20 /km after Continue, 2:02 after a gap, for a real 5:33).
UNIT_TEST(WorkoutPace_CurrentSpeed)
{
  struct Case
  {
    std::string m_name;
    // Seconds walked, stood with a pause by hand, stood, walked with the GPS silent and with it inaccurate, in turn.
    std::vector<std::pair<char, int>> m_legs;
  };
  std::vector<Case> const cases = {
      {"pause by hand", {{'w', 120}, {'h', 120}, {'w', 60}}},
      {"gap", {{'w', 120}, {'g', 50}, {'w', 60}}},
      {"short gap", {{'w', 120}, {'g', 12}, {'w', 60}}},
      {"pause by hand, gap", {{'w', 120}, {'h', 60}, {'g', 60}, {'w', 60}}},
      {"pause by hand, walk, gap", {{'w', 120}, {'h', 60}, {'w', 5}, {'g', 60}, {'w', 60}}},
      {"stop", {{'w', 120}, {'s', 120}, {'w', 60}}},
      {"stop, gap", {{'w', 120}, {'s', 120}, {'w', 20}, {'g', 50}, {'w', 60}}},
      {"inaccurate positions", {{'w', 120}, {'i', 40}, {'w', 60}}},
      {"two pauses by hand", {{'w', 120}, {'h', 30}, {'w', 12}, {'h', 30}, {'w', 60}}},
      {"soon after the start", {{'w', 8}, {'h', 30}, {'w', 60}}},
  };
  for (bool const isBicycle : {false, true})
  {
    for (double const filter : {0.0, 5.0, 20.0})
    {
      for (bool const autoPause : {true, false})
      {
        for (auto const & test : cases)
        {
          double const speed = isBicycle ? 6 : 3;
          WorkoutSession::Config config;
          if (isBicycle)
          {
            config.m_kind = WorkoutKind::Ride;
            config.m_vehicle = routing::VehicleType::Bicycle;
          }
          config.m_autoPause = autoPause;
          config.m_distanceFilterMeters = filter;
          WorkoutSession session(config, "", 0, 0);

          int t = 0;
          double east = 0;
          std::optional<double> lastEast;
          for (size_t i = 0; i < test.m_legs.size(); ++i)
          {
            auto const [kind, seconds] = test.m_legs[i];
            if (kind == 'h')
              session.SetPaused(t, true);
            bool const isMoving = kind == 'w' || kind == 'g' || kind == 'i';
            for (int end = t + seconds, start = t; t < end;)
            {
              ++t;
              if (isMoving)
                east += speed;
              if (kind != 'g' && (!lastEast || std::abs(east - *lastEast) >= filter))
              {
                lastEast = east;
                activity_journal::Fix fix;
                fix.m_lat = 46.62;
                fix.m_lon = 14.3 + east / (111'320.0 * std::cos(46.62 * M_PI / 180));
                fix.m_horizontalAccuracy = kind == 'i' ? 60 : 5;
                session.OnFix(t, fix);
              }
              session.Tick(t, t * 1000);
              if (i == 0 || kind != 'w')
                continue;
              auto const current = session.GetSnapshot(t).m_currentSpeed;
              if (current)
              {
                // The way stands between two positions 20 m apart, at a steady walk too.
                TEST_ALMOST_EQUAL_ABS(*current, speed, (filter == 20 && !isBicycle ? 0.23 : 0.15) * speed,
                                      (test.m_name, isBicycle, filter, autoPause, t - start));
              }
              // Not for long.
              if (t - start >= 30 + 2 * filter / speed)
                TEST(current, (test.m_name, isBicycle, filter, autoPause, t - start));
            }
            if (kind == 'h')
              session.SetPaused(t, false);
          }
        }
      }
    }
  }
}

// Every kind of pause and gap, and each two of them after one another.
UNIT_TEST(WorkoutPace_WayAndTimeGoTogether)
{
  using enum Leg::Kind;
  std::vector<Leg> const events = {{Stand, 100},   {SilentMove, 12}, {SilentMove, 75}, {SilentStand, 75}, {Stuck, 60},
                                   {Late, 60},     {Jump, 80},       {Jump, -160},     {Jump, 800},       {Hand, 30},
                                   {HandMove, 60}, {HandJump, -160}, {Vehicle, 90},    {Inaccurate, 40}};
  std::vector<Setup> setups;
  for (double const filter : {0.0, 5.0, 20.0})
    for (bool const hasSensors : {false, true})
      for (bool const autoPause : {false, true})
      {
        setups.push_back({1.46, filter, hasSensors, autoPause, false});
        setups.push_back({6, filter, hasSensors, autoPause, true});
        if (filter == 5)
          setups.push_back({3, filter, hasSensors, autoPause, false});
      }
  auto const isStop = [](Leg const & leg)
  { return leg.m_kind == Stand || leg.m_kind == SilentStand || leg.m_kind == Stuck; };
  for (auto const & setup : setups)
  {
    // The fastest way a workout counts, across a gap and between two positions.
    double const gapSpeed = std::max(kGapSpeedShare * setup.m_speed, setup.m_isBicycle ? 15.0 : 3.0);
    double const maxSpeed = setup.m_isBicycle ? 30 : 12;
    for (auto const & first : events)
    {
      for (auto const & second : events)
      {
        std::vector<Leg> const legs = {{Move, 75}, first, {Move, 15}, second, {Move, 60}};
        auto const summary = Go(setup, legs).m_summary;

        // The pauses one after another.
        double pausedSeconds = 0;
        double end = 0;
        for (auto const & [from, to] : summary.m_pauses)
        {
          TEST_LESS_OR_EQUAL(end, from, (setup, legs, summary.m_pauses));
          TEST_LESS_OR_EQUAL(from, to, (setup, legs, summary.m_pauses));
          pausedSeconds += to - from;
          end = to;
        }
        TEST_ALMOST_EQUAL_ABS(summary.m_movingSeconds, summary.m_totalSeconds - pausedSeconds, 0.01, (setup, legs));

        double way = 0;
        for (size_t i = 1; i < summary.m_track.size(); ++i)
        {
          auto const & from = summary.m_track[i - 1];
          auto const & to = summary.m_track[i];
          double const moving = GetMovingBetween(summary, from.m_seconds, to.m_seconds);
          double const meters = mercator::DistanceOnEarth(mercator::FromLatLon(from.m_lat, from.m_lon),
                                                          mercator::FromLatLon(to.m_lat, to.m_lon));
          if (!to.m_startsStretch)
          {
            // Counted with its time, but for a step.
            way += meters;
            TEST_LESS(meters, (moving < kGapSeconds ? maxSpeed : gapSpeed) * moving + 10,
                      (setup, legs, from.m_seconds, to.m_seconds, summary.m_pauses));
          }
          else if (setup.m_autoPause || !(isStop(first) || isStop(second)))
          {
            // Dropped with its time, but for the wait for a position or for a jump's next ones. A stop's time counts
            // without auto-pause.
            TEST_LESS(moving, std::max(30.0, 20 + 1.5 * setup.m_filterMeters / setup.m_speed),
                      (setup, legs, from.m_seconds, to.m_seconds, summary.m_pauses));
          }
        }
        // The track is the distance.
        TEST_ALMOST_EQUAL_ABS(way, summary.m_meters, 1.0, (setup, legs));
        // A jump of 80 m within the workout's fastest way still counts.
        TEST_LESS(summary.m_meters / summary.m_movingSeconds, 1.3 * setup.m_speed, (setup, legs, summary));
      }
    }
  }
}
}  // namespace workout_pace_tests
