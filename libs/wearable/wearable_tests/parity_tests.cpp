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
    TEST_EQUAL(Compare(SessionLines(expected), Drive(*target, *contents, path, KillSeconds(expected))), "", (name));
    std::filesystem::remove(path);

    // The guidance fed the journal's positions as the watches feed theirs.
    if (auto walk = GuidedWalk::Make(name))
    {
      for (auto const & record : contents->m_records)
        if (auto const * fix = std::get_if<wearable::activity_journal::Fix>(&record.m_data))
          walk->OnFix(record.m_timeMs / 1000.0, *fix);
      Lines guidance = Select(expected, "nav");
      auto const rebuilds = Select(expected, "guidance");
      Lines actual = Select(walk->GetLines(), "nav");
      TEST_EQUAL(Compare(guidance, actual), "", (name));
      TEST_EQUAL(Compare(rebuilds, Select(walk->GetLines(), "guidance")), "", (name));
    }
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
      // The moving time shown is finding R-1's (Finding_ShownTimeOfAReplay).
      Untold const shown = {{}, {{"snapshot", {3}}}};
      TEST_EQUAL(Compare({probe}, {SnapshotLine(seconds, replay->GetSnapshot(seconds))}, shown), "", (name, seconds));
    }
    std::vector<WorkoutSession::Event> events;
    auto const replay = WorkoutSession::Replay(*contents, &events);
    Lines replayed;
    for (auto const & event : events)
      replayed.push_back(EventLine(event));
    // The pause of a relaunch is finding R-2's (Finding_RelaunchPauseIsTold).
    bool const relaunched = std::any_of(contents->m_records.begin(), contents->m_records.end(), [](auto const & record)
    {
      auto const * anchor = std::get_if<wearable::activity_journal::Anchor>(&record.m_data);
      return anchor && anchor->m_isRelaunch;
    });
    if (auto const kill = KillSeconds(expected); kill && relaunched)
    {
      replayed.erase(std::remove_if(replayed.begin(), replayed.end(), [&](Line const & line)
      { return line.m_values[0] == 0.0 && *line.m_values[1] <= *kill + 1; }),
                     replayed.end());
      if (std::count_if(events.begin(), events.end(),
                        [](auto const & e) { return e.m_type == WorkoutSession::Event::Type::Paused; }) == 0)
        TEST(false, (name, "no pause in the replay of a relaunch"));
    }
    // A pause the silence began and the positions withdrew is finding R-3's: told live, never journaled.
    auto liveEvents = Select(expected, "event");
    auto const pauses = Select(expected, "pause");
    liveEvents.erase(std::remove_if(liveEvents.begin(), liveEvents.end(),
                                    [&](Line const & event)
    {
      return event.m_values[0] == 0.0 && std::none_of(pauses.begin(), pauses.end(), [&](Line const & pause)
      { return pause.m_values[0] == event.m_values[1]; });
    }),
                     liveEvents.end());
    TEST_EQUAL(Compare(liveEvents, replayed), "", (name));
    Lines final;
    for (auto const & line : SessionLines(expected))
      if (line.m_key != "kill" && line.m_key != "snapshot" && line.m_key != "event")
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
}

// Findings: tests of the right behaviour that fail today, run with WEARABLE_FINDINGS set; without it they only log.
// The fix belongs to the NAV lane.
bool CheckFindings()
{
  return std::getenv("WEARABLE_FINDINGS") != nullptr;
}

// Finding R-1 (walk_stops, 620 s): the moving time shown live is latched each second, the replay's (a recovery's) only
// at the records. After a stop told late and dated back, the live screen kept 614 s while the replay of the same
// journal shows 610 s: after a kill the shown moving time steps back by up to the records' spacing (kAliveSeconds).
UNIT_TEST(Finding_ShownTimeOfAReplay)
{
  size_t differences = 0;
  std::string first;
  for (auto const & name : FixtureNames())
  {
    auto const contents = Read(FixturePath(name, ".journal"));
    for (auto const & probe : Select(Expected(name), "snapshot"))
    {
      double const seconds = *probe.m_values[0];
      auto truncated = *contents;
      truncated.m_records.clear();
      for (auto const & record : contents->m_records)
        if (record.m_timeMs <= seconds * 1000 && !IsEnd(record))
          truncated.m_records.push_back(record);
      auto const error =
          Compare({probe}, {SnapshotLine(seconds, WorkoutSession::Replay(truncated)->GetSnapshot(seconds))});
      if (!error.empty() && differences++ == 0)
        first = name + " at " + std::to_string(seconds) + " s: " + error;
    }
  }
  if (!CheckFindings())
  {
    if (differences > 0)
      LOG(LWARNING, ("Finding R-1:", differences, "probes show another moving time after a replay; first", first));
    return;
  }
  TEST_EQUAL(differences, 0, (first));
}

// Finding R-2 (kill_recover): the gap of a relaunch is a pause (kRelaunchGapIsPause), and a replay of the journal tells
// it as a Paused event at the kill; the recovered session does not (Replay drops its events), so the app hears only
// the user's Resume of a pause it was never told of.
UNIT_TEST(Finding_RelaunchPauseIsTold)
{
  auto const expected = Expected("kill_recover");
  auto const kill = *KillSeconds(expected);
  auto const events = Select(expected, "event");
  bool const told = std::any_of(events.begin(), events.end(), [&](Line const & line)
  { return line.m_values[0] == 0.0 && std::abs(*line.m_values[1] - kill) < 1; });
  if (!CheckFindings())
  {
    if (!told)
      LOG(LWARNING, ("Finding R-2: the pause of a relaunch is never told as an event"));
    return;
  }
  TEST(told, (ToText(events)));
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

// Finding R-3 (gps_lost): the pause the silence began is withdrawn when positions come back, but the watches were told
// it (a Paused event at 398.6 s, taken at 413 s) and are told nothing when it goes: no Resumed, no withdrawal. A watch
// that acts on the events (a Health session paused, a tap) stays paused by them while the snapshot runs. The pause is
// never journaled either: a replay (a recovery in the gap) lists no such event.
UNIT_TEST(Finding_WithdrawnPauseIsTold)
{
  auto const expected = Expected("gps_lost");
  size_t paused = 0, resumed = 0;
  for (auto const & event : Select(expected, "event"))
  {
    paused += event.m_values[0] == 0.0 ? 1 : 0;
    resumed += event.m_values[0] == 1.0 ? 1 : 0;
  }
  bool const isRight = paused == resumed;
  if (!CheckFindings())
  {
    if (!isRight)
      LOG(LWARNING, ("Finding R-3:", paused, "pauses told and", resumed, "resumes, none withdrawn"));
    return;
  }
  TEST(isRight, (ToText(Select(expected, "event"))));
}
}  // namespace parity_tests
