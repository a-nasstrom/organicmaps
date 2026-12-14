#pragma once

#include <cstdint>
#include <ctime>
#include <optional>
#include <string>

namespace wearable
{
// Whether a way ends in the daylight, as the outdoor apps' sunset warnings: Garmin's "Til Sunset" warns at a set
// time before the sunset whatever is left of the way; here the arrival, by the route's time left at the user's
// pace, is weighed against the sunset and the end of civil dusk at the finish.
namespace daylight
{
enum class Light : uint8_t
{
  // Arriving before the sunset, or already in the dark or the polar day: nothing to warn of.
  Day,
  // After the sunset, still in the dusk.
  AfterSunset,
  // After the end of civil dusk (the sun 6 degrees below the horizon): in the dark.
  AfterDark,
};

std::string DebugPrint(Light light);

struct Evening
{
  time_t m_sunset = 0;
  // The end of civil dusk; the sunset itself where the sun does not go that low.
  time_t m_dark = 0;
};

// The next sunset after `now` there and its dusk; none in the polar day or night, or at night (the next one is
// tomorrow's: the way began in the dark).
std::optional<Evening> GetEvening(time_t now, double latitude, double longitude);

// Seconds from `now` to the sunset there; none as GetEvening.
std::optional<double> GetSecondsToSunset(time_t now, double latitude, double longitude);

// How light it is at an arrival, the evening taken at the finish.
Light GetArrivalLight(time_t now, time_t arrival, double latitude, double longitude);
}  // namespace daylight
}  // namespace wearable
