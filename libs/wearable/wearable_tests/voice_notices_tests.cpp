#include "testing/testing.hpp"

#include "wearable/voice_notices.hpp"

namespace voice_notices_tests
{
using namespace wearable;
using routing::turns::CarDirection;
using routing::turns::PedestrianDirection;
using Notice = RouteFollower::Notice;
using measurement_utils::Units;

RouteFollower::State Turn(Notice notice, CarDirection turn, double meters)
{
  RouteFollower::State state;
  state.m_notice = notice;
  state.m_turn = turn;
  state.m_distanceToTurnMeters = meters;
  return state;
}

// The nearest distance the voice can say, meters and feet.
UNIT_TEST(VoiceNotices_SpokenDistance)
{
  TEST_EQUAL(VoiceNotices::GetSpokenDistance(220, Units::Metric), 200, ());
  TEST_EQUAL(VoiceNotices::GetSpokenDistance(280, Units::Metric), 300, ());
  TEST_EQUAL(VoiceNotices::GetSpokenDistance(30, Units::Metric), 50, ());
  TEST_EQUAL(VoiceNotices::GetSpokenDistance(1300, Units::Metric), 1500, ());
  // 200 m is some 656 ft, nearer 700 than 600.
  TEST_EQUAL(VoiceNotices::GetSpokenDistance(200, Units::Imperial), 700, ());
}

UNIT_TEST(VoiceNotices_English)
{
  VoiceNotices voice;
  voice.SetLocale("en");
  TEST_EQUAL(voice.GetText(Turn(Notice::Approaching, CarDirection::TurnRight, 220), false),
             "In two hundred meters Turn right.", ());
  TEST_EQUAL(voice.GetText(Turn(Notice::Turn, CarDirection::TurnLeft, 10), false), "Turn left.", ());
  auto withThen = Turn(Notice::Turn, CarDirection::TurnRight, 10);
  withThen.m_thenTurn = CarDirection::TurnLeft;
  TEST_EQUAL(voice.GetText(withThen, false), "Turn right. Then Turn left.", ());
  // A close turn already told as the last one's "then" (Guidance's brief notice): a tap, no voice.
  withThen.m_isBrief = true;
  TEST_EQUAL(voice.GetText(withThen, false), "", ());
  TEST_EQUAL(voice.GetText(Turn(Notice::TurnAround, CarDirection::None, 0), false), "Make a u-turn.", ());
  // Off a route the rebuild says it; off a track, the voice.
  TEST_EQUAL(voice.GetText(Turn(Notice::OffRoute, CarDirection::None, 0), false), "", ());
  TEST_EQUAL(voice.GetText(Turn(Notice::OffRoute, CarDirection::None, 0), true), "You have left the track.", ());
  TEST_EQUAL(voice.GetText(Turn(Notice::None, CarDirection::TurnRight, 100), false), "", ());
  TEST_EQUAL(voice.GetRecalculatingText(), "Recalculating the route", ());
  TEST_EQUAL(voice.GetArrivedText(), "You have arrived.", ());
}

UNIT_TEST(VoiceNotices_DirectionText)
{
  // By the watch's number, which is the direction's: every one has an answer.
  for (int turn = 0; turn < static_cast<int>(CarDirection::Count); ++turn)
    VoiceNotices::GetDirectionText("en", static_cast<CarDirection>(turn), 0);
  TEST_EQUAL(VoiceNotices::GetDirectionText("en", CarDirection::TurnLeft, 0), "Turn left.", ());
  TEST_EQUAL(VoiceNotices::GetDirectionText("en", CarDirection::GoStraight, 0), "Go straight.", ());
  TEST_EQUAL(VoiceNotices::GetDirectionText("en", CarDirection::EnterRoundAbout, 0), "Enter the roundabout.", ());
  TEST_EQUAL(VoiceNotices::GetDirectionText("en", CarDirection::EnterRoundAbout, 2),
             "Enter the roundabout. Then Take the second exit.", ());
  TEST_EQUAL(VoiceNotices::GetDirectionText("ru", CarDirection::TurnRight, 0), "Поверните направо.", ());
  for (auto const silent : {CarDirection::None, CarDirection::StayOnRoundAbout, CarDirection::StartAtEndOfStreet})
    TEST_EQUAL(VoiceNotices::GetDirectionText("en", silent, 0), "", ());
}

// On foot the pedestrian's turns; in feet with imperial units.
UNIT_TEST(VoiceNotices_PedestrianAndFeet)
{
  VoiceNotices voice;
  voice.SetLocale("en");
  voice.SetUnits(Units::Imperial);
  RouteFollower::State state;
  state.m_notice = Notice::Approaching;
  state.m_pedestrianTurn = PedestrianDirection::TurnLeft;
  state.m_distanceToTurnMeters = 200;
  TEST_EQUAL(voice.GetText(state, false), "In seven hundred feet Turn left.", ());
}

// Other languages from data/sound-strings; an unknown one in English.
UNIT_TEST(VoiceNotices_Languages)
{
  VoiceNotices voice;
  voice.SetLocale("ru");
  auto const russian = voice.GetText(Turn(Notice::Approaching, CarDirection::TurnRight, 220), false);
  TEST(!russian.empty(), ());
  TEST_NOT_EQUAL(russian, "In two hundred meters Turn right.", ());
  voice.SetLocale("de");
  TEST(!voice.GetText(Turn(Notice::Turn, CarDirection::TurnLeft, 0), false).empty(), ());
  voice.SetLocale("xx");
  TEST_EQUAL(voice.GetText(Turn(Notice::Turn, CarDirection::TurnLeft, 0), false), "Turn left.", ());
}
}  // namespace voice_notices_tests
