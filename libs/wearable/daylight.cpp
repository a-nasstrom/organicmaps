#include "wearable/daylight.hpp"

#include "base/assert.hpp"
#include "base/sunrise_sunset.hpp"

#include <algorithm>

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
  case Light::NearSunset: return "NearSunset";
  case Light::AfterSunset: return "AfterSunset";
  case Light::AfterDark: return "AfterDark";
  }
  UNREACHABLE();
}

bool IsNight(time_t now, double latitude, double longitude)
{
  auto const type = GetDayTime(now, latitude, longitude);
  return type == DayTimeType::Night || type == DayTimeType::PolarNight;
}

time_t GetNextNightCheck(time_t now, double latitude, double longitude)
{
  time_t next = (now / kDaySeconds + 1) * kDaySeconds;
  // The times are of UTC days, and the local day may be the one before or after.
  for (time_t day = now - kDaySeconds; day <= now + kDaySeconds; day += kDaySeconds)
  {
    // The second of the sunset itself is of the day still where the sunset is of the same UTC day.
    for (time_t const time : {GetSunriseTime(day, latitude, longitude), GetSunsetTime(day, latitude, longitude) + 1})
      if (time > now)
        next = std::min(next, time);
  }
  return next;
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
  if (!evening || static_cast<double>(arrival) <= evening->m_sunset - GetMargin(now, arrival))
    return Light::Day;
  if (arrival <= evening->m_sunset)
    return Light::NearSunset;
  return arrival <= evening->m_dark ? Light::AfterSunset : Light::AfterDark;
}

int GetDaysAfter(time_t now, int32_t nowUtcOffsetSeconds, time_t arrival, int32_t arrivalUtcOffsetSeconds)
{
  auto const day = [](time_t t, int32_t offset)
  {
    int64_t const local = static_cast<int64_t>(t) + offset;
    return local >= 0 ? local / kDaySeconds : (local - kDaySeconds + 1) / kDaySeconds;
  };
  return static_cast<int>(std::max<int64_t>(day(arrival, arrivalUtcOffsetSeconds) - day(now, nowUtcOffsetSeconds), 0));
}

double GetMargin(time_t now, time_t arrival)
{
  return std::max(kMinMarginSeconds, kMarginShare * std::max(static_cast<double>(arrival - now), 0.0));
}
}  // namespace daylight
}  // namespace wearable
