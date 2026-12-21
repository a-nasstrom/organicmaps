#include "testing/testing.hpp"

#include "wearable/wearable_tests/parity_fixtures.hpp"

#include "wearable/activity_journal.hpp"
#include "wearable/route_follower.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>

// The core's side of the parity harness. The expectation of each fixture is what its outing showed live; the journal
// it wrote must give the same when it is replayed (as a recovery does, at every probe of the outing and at its end)
// and when it is driven through the core's calls again (as the bridges' tests drive theirs). Set
// WEARABLE_REGENERATE_FIXTURE to the repository's root to write the fixtures anew after a deliberate change of the
// core's rules (README.md in this folder).
namespace parity_tests
{
using namespace parity;
using wearable::WorkoutSession;
using wearable::activity_journal::Read;

Lines Expected(std::string const & name)
{
  return Parse(ReadFile(FixturePath(name, ".expected")));
}

size_t Count(Lines const & lines, std::string const & key, std::string const & text = {})
{
  return std::count_if(lines.begin(), lines.end(),
                       [&](Line const & line) { return line.m_key == key && (text.empty() || line.m_text == text); });
}

// The live probe of a second is taken before an End of the same second.
bool IsEnd(wearable::activity_journal::Record const & record)
{
  auto const * action = std::get_if<wearable::activity_journal::UserAction>(&record.m_data);
  return action && *action == wearable::activity_journal::UserAction::End;
}

// The committed expectations are what today's core shows live; a regeneration writes them, from the live run.
UNIT_TEST(Parity_ExpectationsAreTheLiveRun)
{
  auto const folder = RegenerationFolder();
  for (auto const & name : FixtureNames())
  {
    auto const path = TempPath(name + ".journal");
    auto const live = RunLive(name, path);
    if (!live)
    {
      // A field log: no live run of it here; its expectation is its journal driven through the core's calls, to be
      // checked against what the watch showed before it is committed (README.md).
      if (folder)
      {
        auto const contents = Read(*folder + name + ".journal");
        TEST(contents, (name));
        auto const target = MakeCoreTarget();
        WriteFile(*folder + name + ".expected", "# " + name +
                                                    ": a field log driven through the core (parity_tests.cpp)\n" +
                                                    ToText(Drive(*target, *contents, path, {})));
      }
      continue;
    }
    if (folder)
    {
      std::filesystem::copy_file(path, *folder + name + ".journal", std::filesystem::copy_options::overwrite_existing);
      WriteFile(*folder + name + ".expected",
                "# " + name + ": what the outing showed live (parity_fixtures.cpp)\n" + ToText(*live));
    }
    else
    {
      TEST_EQUAL(Compare(Expected(name), *live), "", (name));
    }
    std::filesystem::remove(path);
  }
}

// The journal driven through the core's calls, as the apps make them, shows what the outing showed live.
UNIT_TEST(Parity_JournalDrivenThroughTheCoreIsTheLiveRun)
{
  if (RegenerationFolder())
    return;
  for (auto const & name : FixtureNames())
  {
    auto const expected = Expected(name);
    auto const contents = Read(FixturePath(name, ".journal"));
    TEST(contents, (name));
    auto const path = TempPath(name + ".journal");
    auto const target = MakeCoreTarget();
    // The guidance fed the journal's positions as the watches feed theirs, with the outing of the driven workout.
    auto walk = GuidedWalk::Make(name);
    auto const onFix = [&](double seconds, wearable::activity_journal::Fix const & fix)
    {
      if (walk)
        walk->OnFix(seconds, fix, target->Outing(kMonoStart + seconds));
    };
    TEST_EQUAL(Compare(SessionLines(expected), Drive(*target, *contents, path, KillSeconds(expected), onFix)), "",
               (name));
    std::filesystem::remove(path);
    if (walk)
      for (auto const * key : {"nav", "guidance", "arrival"})
        TEST_EQUAL(Compare(Select(expected, key), Select(walk->GetLines(), key)), "", (name, key));
  }
}

// Replayed as a recovery replays it, at every probe of the outing and at its end, the journal shows what the outing
// showed live then: the snapshot, every event, the summary, every pause, lap, sample, point of the way, the progress.
UNIT_TEST(Parity_ReplayIsTheLiveRun)
{
  if (RegenerationFolder())
    return;
  for (auto const & name : FixtureNames())
  {
    auto const expected = Expected(name);
    auto const contents = Read(FixturePath(name, ".journal"));
    TEST(contents, (name));
    for (auto const & probe : Select(expected, "snapshot"))
    {
      double const seconds = *probe.m_values[0];
      auto truncated = *contents;
      truncated.m_records.clear();
      for (auto const & record : contents->m_records)
        if (record.m_timeMs <= seconds * 1000 && !IsEnd(record))
          truncated.m_records.push_back(record);
      auto const replay = WorkoutSession::Replay(truncated);
      TEST_EQUAL(Compare({probe}, {SnapshotLine(seconds, replay->GetSnapshot(seconds))}), "", (name, seconds));
      // The outing a recovery there gives the arrival.
      auto const outing = std::find_if(expected.begin(), expected.end(), [&](Line const & line)
      { return line.m_key == "outing" && line.m_values[0] == seconds; });
      TEST(outing != expected.end(), (name, seconds));
      TEST_EQUAL(Compare({*outing}, {OutingLine(seconds, wearable::RestRatio::GetOuting(*replay, seconds))}), "",
                 (name, seconds));
    }
    std::vector<WorkoutSession::Event> events;
    auto const replay = WorkoutSession::Replay(*contents, &events);
    Lines replayed;
    for (auto const & event : events)
      replayed.push_back(EventLine(event));
    TEST_EQUAL(Compare(Select(expected, "event"), replayed), "", (name));
    Lines final;
    for (auto const & line : SessionLines(expected))
      if (line.m_key != "kill" && line.m_key != "snapshot" && line.m_key != "outing" && line.m_key != "event")
        final.push_back(line);
    TEST_EQUAL(Compare(final, FinalLines(*replay)), "", (name));
  }
}

// A journal killed in the middle of a record: the reader drops the torn record, a recovery cuts it off and goes on.
UNIT_TEST(Parity_TornTailIsCutOff)
{
  auto const contents = Read(FixturePath("torn_tail", ".journal"));
  TEST(contents, ());
  TEST_GREATER(std::filesystem::file_size(FixturePath("torn_tail", ".journal")), contents->m_validBytes, ());
  auto const path = TempPath("torn.journal");
  std::filesystem::copy_file(FixturePath("torn_tail", ".journal"), path);
  auto const recovered = WorkoutSession::Recover(path, 50'000, 1'766'300'500'000);
  TEST(recovered, ());
  TEST_EQUAL(recovered->GetState(), WorkoutSession::State::ManuallyPaused, ());
  recovered->End(50'001, 1'766'300'501'000);
  auto const again = Read(path);
  TEST(again, ());
  TEST_EQUAL(again->m_validBytes, std::filesystem::file_size(path), ("the torn bytes cut off"));
  std::filesystem::remove(path);
}

// Each fixture holds what it is for, so that a regeneration cannot quietly lose it.
UNIT_TEST(Parity_FixturesShowWhatTheyAreFor)
{
  // wearable::WorkoutSession::Event::Type: Paused, Resumed, Lap, BackAtStart; value 2 by the user.
  auto const events = [](Lines const & lines, double type, std::optional<bool> byUser = {})
  {
    auto const all = Select(lines, "event");
    return std::count_if(all.begin(), all.end(), [&](Line const & line)
    { return line.m_values[0] == type && (!byUser || line.m_values[2] == (*byUser ? 1.0 : 0.0)); });
  };
  auto const notices = [](Lines const & lines, wearable::RouteFollower::Notice notice)
  {
    auto const all = Select(lines, "nav");
    return std::count_if(all.begin(), all.end(),
                         [&](Line const & line) { return line.m_values[1] == static_cast<double>(notice); });
  };
  using Notice = wearable::RouteFollower::Notice;

  auto const walk = Expected("walk_stops");
  TEST_GREATER_OR_EQUAL(events(walk, 0, false), 2, ("auto-pauses"));
  TEST_EQUAL(events(walk, 0, true), 1, ("the user's pause"));
  TEST_GREATER_OR_EQUAL(events(walk, 2), 3, ("laps by distance and by hand"));
  TEST_EQUAL(Count(walk, "hand_lap"), 1, ());

  auto const ride = Expected("ride");
  TEST_GREATER_OR_EQUAL(events(ride, 2), 3, ("laps of a kilometer"));
  TEST_GREATER_OR_EQUAL(Count(ride, "pause"), 1, ("the red light"));

  auto const route = Expected("route_walk");
  TEST_EQUAL(Count(route, "guidance", "rebuilt"), 1, ("a new approach"));
  TEST_EQUAL(notices(route, Notice::RouteStart), 1, ());
  TEST_GREATER_OR_EQUAL(notices(route, Notice::OffRoute), 2, ("off the approach and off the track"));
  TEST_EQUAL(notices(route, Notice::BackOnRoute), 1, ());

  auto const road = Expected("road_reroute");
  // The walker keeps to the way walked, not to the new route: rebuilt again while off it, 10 s after each.
  TEST_GREATER_OR_EQUAL(Count(road, "guidance", "rebuilt"), 1, ("a new route by the roads"));
  TEST(std::any_of(Select(road, "nav").begin(), Select(road, "nav").end(),
                   [](Line const & line) { return line.m_values[3] == 1.0; }),
       ("finished"));
  TEST_GREATER_OR_EQUAL(notices(road, Notice::Turn), 2, ());

  auto const track = Expected("track_walk");
  TEST_EQUAL(Count(track, "guidance", "rebuilt"), 0, ("a track is not rebuilt"));
  TEST_GREATER_OR_EQUAL(notices(track, Notice::OffRoute), 1, ());
  TEST_EQUAL(notices(track, Notice::BackOnRoute), 1, ());

  auto const recovered = Expected("kill_recover");
  TEST(KillSeconds(recovered), ());
  // The relaunch's gap is a pause (kRelaunchGapIsPause), ended by the user's Continue.
  TEST_GREATER_OR_EQUAL(Count(recovered, "pause"), 1, ());
  TEST_EQUAL(events(recovered, 1, true), 1, ());

  TEST(KillSeconds(Expected("torn_tail")), ());
  TEST_GREATER_OR_EQUAL(Count(Expected("saving_stand"), "pause"), 1, ("the stand"));

  // A walk with 15 kg: journaled; its energy is the samples' with the load, more than without it by Pandolf's cost.
  auto const load = Expected("walk_load");
  TEST_EQUAL(Select(load, "load").front().m_values[0], 15.0, ());
  std::vector<wearable::WorkoutPoint> samples;
  for (auto const & line : Select(load, "sample"))
    samples.push_back({*line.m_values[0], *line.m_values[1], line.m_values[2], line.m_values[3]});
  double const energy = *Select(load, "energy").front().m_values[0];
  auto const bodyOnly = GetEnergy(wearable::WorkoutKind::Walk, 0, samples);
  TEST(bodyOnly, ());
  TEST_ALMOST_EQUAL_ABS(energy, *GetEnergy(wearable::WorkoutKind::Walk, 15, samples), 1e-6, ());
  LOG(LINFO, ("walk_load: 2 km up and down 8% in", samples.back().m_time / 60, "min:", energy, "kcal with 15 kg,",
              *bodyOnly, "without"));
  TEST_GREATER(energy, *bodyOnly + 20, ());
  for (auto const * name : {"walk_stops", "ride", "kill_recover"})
    TEST_EQUAL(Select(Expected(name), "load").front().m_values[0], 0.0, (name));

  // Each fixture's energy is that of its own samples: an expectation merged from two branches (new samples, an energy
  // recorded on older ones) is caught here, not only by the live run.
  for (auto const & name : FixtureNames())
  {
    auto const expected = Expected(name);
    std::vector<wearable::WorkoutPoint> points;
    for (auto const & line : Select(expected, "sample"))
      points.push_back({*line.m_values[0], *line.m_values[1], line.m_values[2], line.m_values[3]});
    auto const kind = static_cast<wearable::WorkoutKind>(*Select(expected, "header").front().m_values[0]);
    auto const energy = GetEnergy(kind, *Select(expected, "load").front().m_values[0], points);
    TEST_EQUAL(Compare(Select(expected, "energy"), {Line{"energy", {energy}, {}}}), "", (name));
  }

  // The rests: two pauses by hand (5 min, a lunch of 20 counted 15) and a stop at a corner; the arrival counts them,
  // more of them as the walk goes on; the GPS lost while moving is no rest.
  auto const rests = Expected("walk_rests");
  TEST_EQUAL(events(rests, 0, true), 2, ("the user's pauses"));
  TEST_GREATER_OR_EQUAL(events(rests, 0, false), 1, ("the stop"));
  auto const outings = Select(rests, "outing");
  double const restSeconds = *outings.back().m_values[2];
  TEST_GREATER(restSeconds, 300 + wearable::RestRatio::kMaxRestSeconds, ());
  TEST_LESS(restSeconds, 300 + wearable::RestRatio::kMaxRestSeconds + 300, ("the lunch counted 15 min"));
  auto const nav = Select(rests, "nav");
  auto const arrivals = Select(rests, "arrival");
  TEST_EQUAL(nav.size(), arrivals.size(), ());
  double first = 0, last = 0;
  for (size_t i = 0; i < nav.size(); ++i)
  {
    // The moving time left: after the time, the notice, 11 flags, the meters to the turn and left.
    double const left = *nav[i].m_values[15];
    if (left <= 60)
      continue;
    double const share = *arrivals[i].m_values[1] / left - 1;
    if (first == 0)
      first = share;
    last = share;
  }
  TEST_ALMOST_EQUAL_ABS(first, wearable::RestRatio::kPrior, 1e-3, ("a first walk"));
  TEST_GREATER(last, 0.3, ());
  for (auto const & outing : Select(Expected("gps_lost"), "outing"))
    TEST_EQUAL(outing.m_values[2], 0.0, ("withdrawn: no rest"));
}

// A walk with a backpack killed in the middle and recovered from its journal: the same load, the same energy; a ride
// journals none.
UNIT_TEST(Parity_LoadSurvivesARecovery)
{
  auto const path = TempPath("load_recovery.journal");
  WorkoutSession::Config config;
  config.m_autoPause = true;
  config.m_isFree = true;
  config.m_distanceFilterMeters = 5;
  config.m_loadKg = 20;
  std::optional<double> live;
  {
    WorkoutSession session(config, path, kMonoStart, 1'766'000'000'000);
    for (int t = 0; t <= 900; ++t)
    {
      wearable::activity_journal::Fix fix;
      fix.m_lat = 46.62 + 1.2 * t / 111'320.0;
      fix.m_lon = 14.30;
      fix.m_horizontalAccuracy = 5;
      fix.m_altitude = 500 + 0.1 * 1.2 * t;
      fix.m_verticalAccuracy = 5;
      fix.m_speed = 1.2;
      fix.m_speedAccuracy = 0.3;
      session.OnFix(kMonoStart + t, fix);
    }
    TEST_EQUAL(session.GetHeader().m_loadKg, 20.0, ());
    live = GetEnergy(wearable::WorkoutKind::Walk, session.GetHeader().m_loadKg, session.GetSamples());
    TEST(live, ());
  }
  auto const recovered = WorkoutSession::Recover(path, kMonoStart + 960, 1'766'000'960'000);
  TEST(recovered, ());
  TEST_EQUAL(recovered->GetHeader().m_loadKg, 20.0, ());
  TEST_EQUAL(GetEnergy(wearable::WorkoutKind::Walk, recovered->GetHeader().m_loadKg, recovered->GetSamples()), live,
             ());
  std::filesystem::remove(path);

  config.m_kind = wearable::WorkoutKind::Ride;
  config.m_vehicle = routing::VehicleType::Bicycle;
  TEST_EQUAL(WorkoutSession(config, "", kMonoStart, 1'766'000'000'000).GetHeader().m_loadKg, 0.0, ("a ride"));
}

// Findings: tests of the right behaviour that fail today, run with WEARABLE_FINDINGS set; without it they only log.
// The fix belongs to the NAV lane.
bool CheckFindings()
{
  return std::getenv("WEARABLE_FINDINGS") != nullptr;
}

// Fixed finding R-1: the moving time shown live is latched each second, a replay's (a recovery's) at the records; a
// stop told late, dated back, is preceded in the journal by the time shown until then (activity_journal::Shown), so
// that a replay cut anywhere shows what was shown (Parity_ReplayIsTheLiveRun compares every probe with nothing left
// out). After a kill, the time shown since the last record (at most kAliveSeconds) is the only part not journaled.

// Fixed finding R-2 (kill_recover): the gap of a relaunch is a pause (kRelaunchGapIsPause), told to the app as a Paused
// event at the kill, as the replay of the journal tells it.
UNIT_TEST(Parity_RelaunchPauseIsTold)
{
  auto const expected = Expected("kill_recover");
  auto const kill = *KillSeconds(expected);
  auto const events = Select(expected, "event");
  TEST(std::any_of(events.begin(), events.end(), [&](Line const & line)
  { return line.m_values[0] == 0.0 && std::abs(*line.m_values[1] - kill) < 1; }),
       (ToText(events)));
}

// Fixed finding P-1 (gps_lost): the GPS silent for 4 min while the motion says moving (review 2 R3-6). The silence
// pauses the workout 15 s in, as any silence (a short stop with the motion lagging is a stop, review 6 P1-1); when
// positions come back 336 m on, the motion having said moving all through, that pause is withdrawn: none is left, the
// moving time and the way take the gap in.
UNIT_TEST(Parity_GpsLostWhileMovingIsNoStop)
{
  auto const expected = Expected("gps_lost");
  TEST_EQUAL(Count(expected, "pause"), 0, ());
  auto const summary = Select(expected, "summary").front().m_values;
  TEST_ALMOST_EQUAL_ABS(*summary[2], *summary[3], 1.0, ("moving through the gap", ToText(Select(expected, "summary"))));
  // Auto-paused in the gap, the moving time held; running again with it all counted once positions come back.
  bool paused = false, back = false;
  for (auto const & snapshot : Select(expected, "snapshot"))
  {
    double const seconds = *snapshot.m_values[0];
    bool const isRunning = snapshot.m_values[1] == static_cast<double>(WorkoutSession::State::Running);
    paused |= seconds > 420 && seconds < 640 && !isRunning;
    back |= seconds >= 650 && isRunning && *snapshot.m_values[2] > seconds - 1;
  }
  TEST(paused && back, ());
}

// Fixed finding R-3 (gps_lost): the pause the silence began is withdrawn when positions come back, and the watches are
// told so by an event of its own (Withdrawn), after the Paused they took: each pause told is resumed or withdrawn. The
// replay tells the same (Parity_ReplayIsTheLiveRun, with nothing left out).
UNIT_TEST(Parity_WithdrawnPauseIsTold)
{
  auto const expected = Expected("gps_lost");
  size_t paused = 0, ended = 0, withdrawn = 0;
  for (auto const & event : Select(expected, "event"))
  {
    paused += event.m_values[0] == 0.0 ? 1 : 0;
    ended += event.m_values[0] == 1.0 || event.m_values[0] == 4.0 ? 1 : 0;
    withdrawn += event.m_values[0] == 4.0 ? 1 : 0;
  }
  TEST_EQUAL(paused, ended, (ToText(Select(expected, "event"))));
  TEST_EQUAL(withdrawn, 1, (ToText(Select(expected, "event"))));
}
}  // namespace parity_tests
