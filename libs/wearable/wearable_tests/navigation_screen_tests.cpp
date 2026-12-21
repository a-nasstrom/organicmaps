#include "testing/testing.hpp"

#include "wearable/navigation_screen.hpp"

namespace navigation_screen_tests
{
using namespace wearable::screen;

UNIT_TEST(NavigationScreen_TurnPanel)
{
  // Far from the turn only its sign: the 220 m of watchos F12 on foot, also by bicycle.
  TEST(!IsTurnPanelDue(220, false /* isBicycle */, -1), ());
  TEST(!IsTurnPanelDue(220, true /* isBicycle */, -1), ());
  // Shortly before it the panel, sooner by bicycle.
  TEST(IsTurnPanelDue(60, false, -1), ());
  TEST(!IsTurnPanelDue(61, false, -1), ());
  TEST(IsTurnPanelDue(150, true, -1), ());
  TEST(!IsTurnPanelDue(151, true, -1), ());
  TEST(IsTurnPanelDue(0, false, -1), ());

  // The voice told it far away: the panel for a few seconds, then the sign again.
  TEST(IsTurnPanelDue(300, false, 0), ());
  TEST(IsTurnPanelDue(300, false, kTurnToldSeconds - 0.1), ());
  TEST(!IsTurnPanelDue(300, false, kTurnToldSeconds), ());
  // Told long ago and close now: the panel by the distance.
  TEST(IsTurnPanelDue(40, false, 100), ());

  TEST_EQUAL(GetCloseTurnMeters(false), kCloseTurnWalkMeters, ());
  TEST_EQUAL(GetCloseTurnMeters(true), kCloseTurnBicycleMeters, ());
}

UNIT_TEST(NavigationScreen_NoticeOverTurn)
{
  TEST(MayNoticeOverTurn(151), ());
  TEST(!MayNoticeOverTurn(150), ());
  TEST(!MayNoticeOverTurn(20), ());
  // No turn known: nothing to cover.
  TEST(MayNoticeOverTurn(-1), ());
}
}  // namespace navigation_screen_tests
