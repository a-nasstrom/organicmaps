#pragma once

#include <cstdint>
#include <ctime>
#include <optional>
#include <string>

namespace wearable
{
// Whether a way ends in the daylight, as the outdoor apps' sunset warnings: Garmin's "Til Sunset" warns at a set
// time before the sunset whatever is left of the way; here the arrival, by the route's time left at the user's
// pace with the rests, is weighed against the sunset and the end of civil dusk at the finish, with a margin for the
// estimate's error that grows with the way left.
namespace daylight
{
// The margin before the sunset: max(20 min, 0.1 * the time left), from the V-31 spec
// (docs/wearables_review/11_opus_specs.md, our own choice there, not a measurement). The dark is told only when the
// arrival itself is after the dusk: a long way's margin would otherwise call an arrival before the sunset dark.
double constexpr kMinMarginSeconds = 20 * 60;
double constexpr kMarginShare = 0.1;

enum class Light : uint8_t
{
  // Arriving before the sunset, or already in the dark or the polar day: nothing to warn of.
  Day,
  // Before the sunset, but within the margin of the estimate's error (GetMargin): close to it.
  NearSunset,
  // After the sunset, still in the dusk.
  AfterSunset,
  // After the end of civil dusk (the sun 6 degrees below the horizon): in the dark.
  AfterDark,
};

std::string DebugPrint(Light light);

// Whether the sun is down there: after the sunset until the sunrise, and the whole polar night.
bool IsNight(time_t now, double latitude, double longitude);
// When to ask IsNight again: it does not change before, but for the second of the sunset itself. At the next sunrise or
// sunset, and at the end of the UTC day, by which the polar day and night come and go.
time_t GetNextNightCheck(time_t now, double latitude, double longitude);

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

// How light it is at an arrival, the evening taken at the finish: close to the sunset when the arrival is later than
// the sunset less the margin (GetMargin), after it when later than the sunset, in the dark when later than the end of
// the dusk. Ordered: each later state is worse.
Light GetArrivalLight(time_t now, time_t arrival, double latitude, double longitude);
// The margin of an arrival: max(kMinMarginSeconds, kMarginShare * (arrival - now)).
double GetMargin(time_t now, time_t arrival);

// The days an arrival is after today, in local time (each instant with its offset from UTC, so that a change of the
// clock in between counts as the clock shows it): 0 today, 1 tomorrow; shown as "+1" after the arrival's time. Never
// negative.
int GetDaysAfter(time_t now, int32_t nowUtcOffsetSeconds, time_t arrival, int32_t arrivalUtcOffsetSeconds);
}  // namespace daylight
}  // namespace wearable
