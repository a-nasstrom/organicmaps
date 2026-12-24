#pragma once

#include "wearable/route_follower.hpp"

#include "routing/turns_tts_text.hpp"

#include "platform/measurement_utils.hpp"

#include <string>

namespace wearable
{
// Spoken turn instructions in the phone's words: its phrases (data/sound-strings, routing::turns::sound::
// GetTtsText) for the watch's notices, so that the voice comes with the taps on the wrist: "In 200 meters
// turn right" some hundreds of meters before a turn, "Turn right. Then turn left." at it, "Make a u-turn"
// going the wrong way, "You have left the track" off a track, "Recalculating the route", "You have arrived".
class VoiceNotices
{
public:
  // A locale of data/sound-strings ("en", "ru", "zh-Hant"…); English without one.
  void SetLocale(std::string const & locale) { m_tts.SetLocale(locale); }
  std::string GetLocale() const { return m_tts.GetLocale(); }
  void SetUnits(measurement_utils::Units units) { m_units = units; }

  // The words of a follower's notice; empty when it says nothing. `followsTrack`: off the way is off a track,
  // which is followed, not rebuilt (a route's rebuild says "Recalculating" instead).
  std::string GetText(RouteFollower::State const & state, bool followsTrack) const;
  std::string GetRecalculatingText() const { return m_tts.GetRecalculatingNotification(); }
  std::string GetArrivedText() const;

  // A turn alone, for a screen reader: "Turn left."
  static std::string GetDirectionText(std::string const & locale, routing::turns::CarDirection turn, uint8_t exitNum);

  // The distance spoken for one to a turn: the nearest the voice can say, in meters or feet (our choice:
  // nearest, the phone rounds up as it speaks ahead of its point).
  static uint32_t GetSpokenDistance(double meters, measurement_utils::Units units);

private:
  std::string GetTurnText(routing::turns::CarDirection turn, routing::turns::PedestrianDirection pedestrianTurn,
                          uint8_t exitNum, uint32_t distanceUnits, bool then) const;

  routing::turns::sound::GetTtsText m_tts;
  measurement_utils::Units m_units = measurement_utils::Units::Metric;
};
}  // namespace wearable
