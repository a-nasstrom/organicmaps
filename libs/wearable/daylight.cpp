#include "wearable/daylight.hpp"

#include "base/assert.hpp"
#include "base/sunrise_sunset.hpp"

namespace wearable
{
namespace daylight
{
namespace
{
time_t constexpr kDaySeconds = 24 * 3600;
}  // namespace

std::string DebugPrint(Light light)
{
  switch (light)
  {
  case Light::Day: return "Day";
  case Light::AfterSunset: return "AfterSunset";
  case Light::AfterDark: return "AfterDark";
  }
  UNREACHABLE();
}

std::optional<Evening> GetEvening(time_t now, double latitude, double longitude)
{
  // Only in the day: at night the way has begun in the dark.
  if (GetDayTime(now, latitude, longitude) != DayTimeType::Day)
    return {};
  // The sunsets are of UTC days, and the local day may be the one before or after: the first after now.
  for (time_t day = now - kDaySeconds; day <= now + kDaySeconds; day += kDaySeconds)
  {
    time_t const sunset = GetSunsetTime(day, latitude, longitude);
    if (sunset < 0 || sunset <= now)
      continue;
    time_t const dusk = GetCivilDuskTime(day, latitude, longitude);
    return Evening{sunset, dusk > sunset ? dusk : sunset};
  }
  return {};
}

std::optional<double> GetSecondsToSunset(time_t now, double latitude, double longitude)
{
  auto const evening = GetEvening(now, latitude, longitude);
  if (!evening)
    return {};
  return static_cast<double>(evening->m_sunset - now);
}

Light GetArrivalLight(time_t now, time_t arrival, double latitude, double longitude)
{
  auto const evening = GetEvening(now, latitude, longitude);
  if (!evening || arrival <= evening->m_sunset)
    return Light::Day;
  return arrival <= evening->m_dark ? Light::AfterSunset : Light::AfterDark;
}
}  // namespace daylight
}  // namespace wearable
