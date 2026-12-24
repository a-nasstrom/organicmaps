#include "wearable/voice_notices.hpp"

#include "routing/turns_sound_settings.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace wearable
{
using routing::turns::CarDirection;
using routing::turns::PedestrianDirection;
using routing::turns::sound::Notification;

uint32_t VoiceNotices::GetSpokenDistance(double meters, measurement_utils::Units units)
{
  bool const metric = units == measurement_utils::Units::Metric;
  double const value = metric ? meters : measurement_utils::MetersToFeet(meters);
  auto const & spoken =
      metric ? routing::turns::sound::GetAllSoundedDistMeters() : routing::turns::sound::GetAllSoundedDistFeet();
  uint32_t nearest = spoken.front().first;
  double best = std::numeric_limits<double>::max();
  for (auto const & [distance, textId] : spoken)
  {
    if (double const difference = std::abs(value - distance); difference < best)
    {
      best = difference;
      nearest = distance;
    }
  }
  return nearest;
}

std::string VoiceNotices::GetTurnText(CarDirection turn, PedestrianDirection pedestrianTurn, uint8_t exitNum,
                                      uint32_t distanceUnits, bool then) const
{
  Notification notification(distanceUnits, exitNum, then, turn, m_units);
  if (turn == CarDirection::None)
    notification.m_turnDirPedestrian = pedestrianTurn;
  return m_tts.GetTurnNotification(notification);
}

// static
std::string VoiceNotices::GetDirectionText(std::string const & locale, CarDirection turn, uint8_t exitNum)
{
  // No words for these.
  if (turn == CarDirection::None || turn == CarDirection::StayOnRoundAbout || turn == CarDirection::StartAtEndOfStreet)
    return {};
  VoiceNotices voice;
  voice.SetLocale(locale);
  auto const text = [&](CarDirection direction, bool then)
  { return voice.GetTurnText(direction, PedestrianDirection::None, exitNum, 0 /* distance */, then); };
  if (turn == CarDirection::EnterRoundAbout && exitNum > 0)
    return text(turn, false) + " " + text(CarDirection::LeaveRoundAbout, true);
  return text(turn, false);
}

std::string VoiceNotices::GetText(RouteFollower::State const & state, bool followsTrack) const
{
  using Notice = RouteFollower::Notice;
  switch (state.m_notice)
  {
  case Notice::Approaching:
    return GetTurnText(state.m_turn, state.m_pedestrianTurn, static_cast<uint8_t>(state.m_exitNum),
                       GetSpokenDistance(state.m_distanceToTurnMeters, m_units), false /* then */);
  case Notice::Turn:
  {
    // A close turn already told as the last one's "then": a short tap only.
    if (state.m_isBrief)
      return {};
    auto text = GetTurnText(state.m_turn, state.m_pedestrianTurn, static_cast<uint8_t>(state.m_exitNum),
                            0 /* distance */, false /* then */);
    // The turn after it when it follows soon, as the phone says "Then…".
    if (state.m_thenTurn != CarDirection::None || state.m_thenPedestrianTurn != PedestrianDirection::None)
    {
      auto const then =
          GetTurnText(state.m_thenTurn, state.m_thenPedestrianTurn, 0 /* exitNum */, 0 /* distance */, true /* then */);
      if (!then.empty())
        text += (text.empty() ? "" : " ") + then;
    }
    return text;
  }
  case Notice::TurnAround:
    return GetTurnText(CarDirection::UTurnLeft, PedestrianDirection::None, 0 /* exitNum */, 0 /* distance */,
                       false /* then */);
  case Notice::OffRoute: return followsTrack ? m_tts.GetOffTrackNotification() : std::string();
  case Notice::None:
  case Notice::BackOnRoute:
  case Notice::RouteStart: return {};
  }
  UNREACHABLE();
}

std::string VoiceNotices::GetArrivedText() const
{
  return GetTurnText(CarDirection::ReachedYourDestination, PedestrianDirection::None, 0 /* exitNum */, 0 /* distance */,
                     false /* then */);
}
}  // namespace wearable
