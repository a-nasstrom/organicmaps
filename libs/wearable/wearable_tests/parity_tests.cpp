#include "testing/testing.hpp"

#include "wearable/wearable_tests/parity_fixtures.hpp"

#include "wearable/activity_journal.hpp"
#include "wearable/route_follower.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>

// The core's side of the parity harness: each recorded outing replays to exactly what is committed beside it, and the
// same outing run live through today's core gives the same. Set WEARABLE_REGENERATE_FIXTURE and run from the
// repository's root to write the fixtures anew after a deliberate change of the rules (README.md in this folder).
namespace parity_tests
{
using namespace parity;
using wearable::activity_journal::Read;

Lines Expected(std::string const & name)
{
  return Parse(ReadFile(FixturePath(name, ".expected")));
}

size_t Count(Lines const & lines, std::string const & key, std::string const & text = {},
             std::optional<double> first = {})
{
  return std::count_if(lines.begin(), lines.end(), [&](Line const & line)
  {
    return line.m_key == key && (text.empty() || line.m_text == text) &&
           (!first || (!line.m_values.empty() && line.m_values[0] == first));
  });
}

UNIT_TEST(Parity_FixturesReplayToTheirExpectation)
{
  for (auto const & name : FixtureNames())
  {
    if (IsRegenerating())
    {
      auto const path = WritablePath(name, ".journal");
      Generate(name, path);
      auto const contents = Read(path);
      TEST(contents, (name));
      WriteFile(WritablePath(name, ".expected"), "# " + name + ": what replaying " + name +
                                                     ".journal gives (parity_tests.cpp)\n" +
                                                     ToText(Describe(name, *contents)));
      continue;
    }
    auto const contents = Read(FixturePath(name, ".journal"));
    TEST(contents, (name));
    TEST_EQUAL(Compare(Expected(name), Describe(name, *contents)), "", (name));
  }
}

UNIT_TEST(Parity_FixturesAreTodaysCoreLive)
{
  if (IsRegenerating())
    return;
  for (auto const & name : FixtureNames())
  {
    auto const path = (std::filesystem::temp_directory_path() / ("wearable_parity_" + name + ".journal")).string();
    Generate(name, path);
    auto const contents = Read(path);
    TEST(contents, (name));
    TEST_EQUAL(Compare(Expected(name), Describe(name, *contents)), "", (name));
    std::filesystem::remove(path);
  }
}

// Each fixture holds what it is for, so that a regeneration cannot quietly lose it.
UNIT_TEST(Parity_FixturesShowWhatTheyAreFor)
{
  // wearable::WorkoutSession::Event::Type: Paused, Resumed, Lap, BackAtStart; m_values[2] by the user.
  auto const walk = Expected("walk_stops");
  TEST_GREATER_OR_EQUAL(Count(walk, "event", {}, 0.0), 3, ("auto-pauses and the user's pause"));
  TEST_GREATER_OR_EQUAL(Count(walk, "event", {}, 2.0), 2, ("laps by distance and by hand"));
  TEST_EQUAL(Count(walk, "hand_lap"), 1, ());
  TEST_GREATER_OR_EQUAL(Count(walk, "pause"), 2, ());

  auto const ride = Expected("ride");
  TEST_GREATER_OR_EQUAL(Count(ride, "event", {}, 2.0), 3, ("laps of a kilometer"));
  TEST_GREATER_OR_EQUAL(Count(ride, "pause"), 1, ("the red light"));

  auto const route = Expected("route_walk");
  auto const notices = [&](wearable::RouteFollower::Notice notice)
  {
    return std::count_if(route.begin(), route.end(), [&](Line const & line)
    { return line.m_text == "notice" && line.m_values[1] == static_cast<double>(notice); });
  };
  // Off the approach (rebuilt) and off the route's track (its way back shown, not rebuilt), back each time.
  TEST_EQUAL(Count(route, "guidance", "off_route"), 4, ());
  TEST_EQUAL(Count(route, "guidance", "rebuild"), 1, ());
  TEST_EQUAL(Count(route, "guidance", "rebuilt"), 1, ("a new approach"));
  TEST_EQUAL(notices(wearable::RouteFollower::Notice::RouteStart), 1, ());
  TEST_EQUAL(notices(wearable::RouteFollower::Notice::BackOnRoute), 1, ());
  TEST_GREATER_OR_EQUAL(notices(wearable::RouteFollower::Notice::Turn), 2, ());
  TEST_EQUAL(Count(route, "guidance", "finished"), 1, ());
  TEST(Select(route, "passed").front().m_values.front(), ("the progress journaled"));

  auto const recovered = Expected("kill_recover");
  // The relaunch's gap is a pause (kRelaunchGapIsPause), ended by the user's Continue.
  TEST_GREATER_OR_EQUAL(Count(recovered, "pause"), 1, ());
  TEST_GREATER_OR_EQUAL(Count(recovered, "event", {}, 1.0), 1, ());

  auto const stand = Expected("saving_stand");
  TEST_GREATER_OR_EQUAL(Count(stand, "pause"), 1, ("the stand"));

  auto const lost = Expected("gps_lost");
  TEST(!Select(lost, "snapshot").empty(), ());
}

// Findings: what the fixtures show the core does wrong, as tests of the right behaviour. They fail today, so they run
// only with WEARABLE_FINDINGS set; without it they tell the finding in the log. The fix belongs to the NAV lane.
bool CheckFindings()
{
  return std::getenv("WEARABLE_FINDINGS") != nullptr;
}

// Finding P-1 (gps_lost): the GPS silent for 4 min while the motion says moving (review 2 R3-6: then the position is
// lost, not a stop). The workout auto-pauses 15 s into the silence, the moving time stands at 398.6 s for 4 min, and
// when positions come back the pause is dated back and the moving time jumps to 643.7 s at once. The summary ends
// right (the time counted as moving); the screens and the pause events do not.
UNIT_TEST(Finding_GpsLostWhileMovingIsNoStop)
{
  auto contents = *wearable::activity_journal::Read(FixturePath("gps_lost", ".journal"));
  auto const all = contents.m_records;
  contents.m_records.clear();
  for (auto const & record : all)
    if (record.m_timeMs <= 500'000)
      contents.m_records.push_back(record);
  auto const snapshot = wearable::WorkoutSession::Replay(contents)->GetSnapshot(500);
  bool const isRight = snapshot.m_state == wearable::WorkoutSession::State::Running && snapshot.m_positionLost;
  if (!CheckFindings())
  {
    if (!isRight)
      LOG(LWARNING, ("Finding P-1: a GPS lost while moving is taken for a stop:", snapshot));
    return;
  }
  TEST(isRight, (snapshot));
  TEST_GREATER(snapshot.m_movingSeconds, 495.0, (snapshot));
}
}  // namespace parity_tests
