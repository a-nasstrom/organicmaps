#include "testing/testing.hpp"

#include "wearable/start_countdown.hpp"

#include <limits>
#include <vector>

namespace start_countdown_tests
{
using namespace wearable::start_countdown;

UNIT_TEST(StartCountdown_OnlyBeforeAnOuting)
{
  TEST(IsNeeded(true /* isOn */, true /* isByUser */, false /* isOutingRunning */), ());
  TEST(!IsNeeded(false, true, false), ("Turned off"));
  TEST(!IsNeeded(true, false, false), ("A route that starts by itself"));
  TEST(!IsNeeded(true, true, true), ("A route taken on the way"));
}

UNIT_TEST(StartCountdown_Numbers)
{
  std::vector<Step> steps;
  int shown = 0;
  for (double seconds = 0; steps.empty() || steps.back().m_number != 0; seconds += steps.back().m_nextSeconds)
  {
    steps.push_back(GetStep(seconds, shown));
    shown = steps.back().m_number;
  }
  TEST_EQUAL(
      steps,
      (std::vector<Step>{
          {3, 1, Tap::Light, 1}, {2, 2.0 / 3, Tap::Light, 1}, {1, 1.0 / 3, Tap::Light, 1}, {0, 0, Tap::Strong, 0}}),
      ());
}

UNIT_TEST(StartCountdown_TimerIsNotExact)
{
  // Early: the same number, not tapped again, for what is left of it.
  TEST_EQUAL(GetStep(0.75, 3), (Step{3, 1, Tap::None, 0.25}), ());
  // Late: a number may be missed, what is left is shorter.
  TEST_EQUAL(GetStep(2.25, 3), (Step{1, 1.0 / 3, Tap::Light, 0.75}), ());
  // After a sleep: the outing begins.
  TEST_EQUAL(GetStep(3, 1), (Step{0, 0, Tap::Strong, 0}), ());
  TEST_EQUAL(GetStep(60, 3), (Step{0, 0, Tap::Strong, 0}), ());
}

UNIT_TEST(StartCountdown_TapStartsAtOnce)
{
  TEST_EQUAL(GetStep(std::numeric_limits<double>::infinity(), 3), (Step{0, 0, Tap::Strong, 0}), ());
}
}  // namespace start_countdown_tests
