#include "testing/testing.hpp"

#include "wearable/daylight.hpp"

#include "base/sunrise_sunset.hpp"
#include "base/timegm.hpp"

#include <utility>

namespace daylight_tests
{
using namespace wearable::daylight;

// Klagenfurt.
double constexpr kLat = 46.62;
double constexpr kLon = 14.30;

// A December afternoon: the sunset at about 15:20 UTC, dark some 35 min later.
UNIT_TEST(Daylight_Evening)
{
  time_t const now = base::TimeGM(2026, 12, 14, 13, 0, 0);
  auto const evening = GetEvening(now, kLat, kLon);
  TEST(evening, ());
  TEST_EQUAL(evening->m_sunset, GetSunsetTime(now, kLat, kLon), ());
  TEST_GREATER(evening->m_sunset, base::TimeGM(2026, 12, 14, 15, 0, 0), ());
  TEST_LESS(evening->m_sunset, base::TimeGM(2026, 12, 14, 15, 40, 0), ());
  TEST_GREATER(evening->m_dark - evening->m_sunset, 25 * 60, ());
  TEST_LESS(evening->m_dark - evening->m_sunset, 50 * 60, ());
  TEST_ALMOST_EQUAL_ABS(*GetSecondsToSunset(now, kLat, kLon), static_cast<double>(evening->m_sunset - now), 1e-9, ());
}

// Weighed with the margin of max(20 min, 0.1 * the time left): an arrival a minute before the sunset is close to it, a
// minute after it after it.
UNIT_TEST(Daylight_Arrival)
{
  time_t const now = base::TimeGM(2026, 12, 14, 13, 0, 0);
  auto const evening = *GetEvening(now, kLat, kLon);
  TEST_EQUAL(GetArrivalLight(now, evening.m_sunset - 21 * 60, kLat, kLon), Light::Day, ());
  TEST_EQUAL(GetArrivalLight(now, evening.m_sunset - 60, kLat, kLon), Light::NearSunset, ());
  TEST_EQUAL(GetArrivalLight(now, evening.m_sunset + 60, kLat, kLon), Light::AfterSunset, ());
  // The dark by the arrival itself.
  TEST_EQUAL(GetArrivalLight(now, evening.m_dark - 60, kLat, kLon), Light::AfterSunset, ());
  TEST_EQUAL(GetArrivalLight(now, evening.m_dark + 60, kLat, kLon), Light::AfterDark, ());
  // An arrival on the next day, in its morning, passes the night.
  TEST_EQUAL(GetArrivalLight(now, now + 22 * 3600, kLat, kLon), Light::AfterDark, ());
}

// The margin: 20 min for a short way, a tenth of the time left for a long one.
UNIT_TEST(Daylight_Margin)
{
  TEST_EQUAL(GetMargin(0, 0), 20.0 * 60, ());
  TEST_EQUAL(GetMargin(0, 3 * 3600), 20.0 * 60, ());
  TEST_EQUAL(GetMargin(0, 5 * 3600), 30.0 * 60, ());
  TEST_EQUAL(GetMargin(100, 50), 20.0 * 60, ("an arrival in the past"));

  // Short: an hour before the sunset, 20 min.
  time_t const evening = GetEvening(base::TimeGM(2026, 12, 14, 13, 0, 0), kLat, kLon)->m_sunset;
  time_t const late = evening - 3600;
  TEST_EQUAL(GetArrivalLight(late, evening - 20 * 60 - 30, kLat, kLon), Light::Day, ());
  TEST_EQUAL(GetArrivalLight(late, evening - 20 * 60 + 30, kLat, kLon), Light::NearSunset, ());
  // Long: from the morning, some 7 h ahead, about 40 min.
  time_t const morning = base::TimeGM(2026, 12, 14, 8, 0, 0);
  TEST_EQUAL(GetArrivalLight(morning, evening - 45 * 60, kLat, kLon), Light::Day, ());
  TEST_EQUAL(GetArrivalLight(morning, evening - 35 * 60, kLat, kLon), Light::NearSunset, ());
}

// Other dates and latitudes: a southern summer, a northern summer with a late sunset, a Tokyo morning of the day before
// in UTC whose arrival is weighed against the local day's sunset.
UNIT_TEST(Daylight_MarginElsewhere)
{
  auto const check = [](time_t now, double lat, double lon)
  {
    auto const evening = GetEvening(now, lat, lon);
    TEST(evening, (now, lat, lon));
    for (time_t const arrival : {evening->m_sunset - 2 * 3600, evening->m_sunset - 600, evening->m_sunset + 600,
                                 evening->m_dark - 60, evening->m_dark + 3600})
    {
      double const margin = GetMargin(now, arrival);
      Light const expected = arrival <= evening->m_sunset - margin ? Light::Day
                           : arrival <= evening->m_sunset          ? Light::NearSunset
                           : arrival <= evening->m_dark            ? Light::AfterSunset
                                                                   : Light::AfterDark;
      TEST_EQUAL(GetArrivalLight(now, arrival, lat, lon), expected, (now, lat, lon, arrival));
    }
    TEST_EQUAL(GetArrivalLight(now, evening->m_sunset - 600, lat, lon), Light::NearSunset, (now, lat, lon));
  };
  // Cape Town in December, Tromsø in August, Tokyo at 08:00 local (23:00 UTC the day before).
  check(base::TimeGM(2026, 12, 21, 12, 0, 0), -33.92, 18.42);
  check(base::TimeGM(2026, 8, 15, 12, 0, 0), 69.65, 18.96);
  check(base::TimeGM(2026, 6, 20, 23, 0, 0), 35.68, 139.69);
  // Tokyo: 10 h ahead, 30 min before the sunset, within its hour's margin.
  time_t const morning = base::TimeGM(2026, 6, 20, 23, 0, 0);
  time_t const sunset = GetEvening(morning, 35.68, 139.69)->m_sunset;
  TEST_EQUAL(GetArrivalLight(morning, sunset - 30 * 60, 35.68, 139.69), Light::NearSunset, ());
  TEST_EQUAL(GetArrivalLight(morning, sunset - 3 * 3600, 35.68, 139.69), Light::Day, ());
}

// Begun at night: nothing to warn of, the user knows it is dark.
UNIT_TEST(Daylight_Night)
{
  time_t const night = base::TimeGM(2026, 12, 14, 20, 0, 0);
  TEST(!GetEvening(night, kLat, kLon), ());
  TEST(!GetSecondsToSunset(night, kLat, kLon), ());
  TEST_EQUAL(GetArrivalLight(night, night + 3 * 3600, kLat, kLon), Light::Day, ());
}

// The polar day has no sunset, the polar night no day.
UNIT_TEST(Daylight_Polar)
{
  time_t const june = base::TimeGM(2026, 6, 21, 12, 0, 0);
  TEST(!GetEvening(june, 69.65, 18.96), ());
  TEST_EQUAL(GetArrivalLight(june, june + 10 * 3600, 69.65, 18.96), Light::Day, ());
  time_t const december = base::TimeGM(2026, 12, 21, 12, 0, 0);
  TEST(!GetEvening(december, 78.22, 15.65), ());
  TEST_EQUAL(GetArrivalLight(december, december + 3600, 78.22, 15.65), Light::Day, ());
}

// Far east, a morning whose UTC day is the day before: the sunset is of the local day, hours ahead.
UNIT_TEST(Daylight_LocalDay)
{
  // Tokyo at 08:00 local (23:00 UTC the day before).
  time_t const morning = base::TimeGM(2026, 6, 20, 23, 0, 0);
  auto const toSunset = GetSecondsToSunset(morning, 35.68, 139.69);
  TEST(toSunset, ());
  // The sunset at about 19:00 local: some 11 h ahead.
  TEST_GREATER(*toSunset, 10 * 3600, (*toSunset));
  TEST_LESS(*toSunset, 12 * 3600, (*toSunset));
}
// The days after today of an arrival, in local time: tomorrow after the local midnight, not the UTC one.
UNIT_TEST(Daylight_DaysAfter)
{
  int32_t constexpr kVienna = 3600;
  int32_t constexpr kTokyo = 9 * 3600;
  int32_t constexpr kNewYork = -5 * 3600;
  // 21:00 in Vienna (20:00 UTC): 23:50 is today, 00:20 tomorrow, two days on +2.
  time_t const evening = base::TimeGM(2026, 12, 14, 20, 0, 0);
  TEST_EQUAL(GetDaysAfter(evening, kVienna, evening + 170 * 60, kVienna), 0, ());
  TEST_EQUAL(GetDaysAfter(evening, kVienna, evening + 200 * 60, kVienna), 1, ());
  TEST_EQUAL(GetDaysAfter(evening, kVienna, evening + 47 * 3600, kVienna), 2, ());
  // Tokyo at 08:00 (23:00 UTC the day before): the evening is still today.
  time_t const morning = base::TimeGM(2026, 6, 20, 23, 0, 0);
  TEST_EQUAL(GetDaysAfter(morning, kTokyo, morning + 14 * 3600, kTokyo), 0, ());
  TEST_EQUAL(GetDaysAfter(morning, kTokyo, morning + 17 * 3600, kTokyo), 1, ());
  // New York at 22:00 (03:00 UTC the next day): 23:30 is today though its UTC day is the same, 00:30 tomorrow.
  time_t const night = base::TimeGM(2026, 12, 15, 3, 0, 0);
  TEST_EQUAL(GetDaysAfter(night, kNewYork, night + 90 * 60, kNewYork), 0, ());
  TEST_EQUAL(GetDaysAfter(night, kNewYork, night + 150 * 60, kNewYork), 1, ());
  // Each instant by its own offset: 23:00 in summer time (+2), the arrival 1:45 later is 00:45 by the same clock but
  // 23:45 by the clock set back an hour in between (+1): today.
  time_t const october = base::TimeGM(2026, 10, 24, 21, 0, 0);
  TEST_EQUAL(GetDaysAfter(october, 2 * 3600, october + 105 * 60, 2 * 3600), 1, ());
  TEST_EQUAL(GetDaysAfter(october, 2 * 3600, october + 105 * 60, kVienna), 0, ());
  // Before now (a finish passed): 0.
  TEST_EQUAL(GetDaysAfter(evening, kVienna, evening - 3600 * 30, kVienna), 0, ());
}

// The night is asked again only when told: nowhere it changes before, in the days around the equinox, the solstices and
// where the polar day and night begin and end.
UNIT_TEST(Daylight_NextNightCheck)
{
  time_t constexpr kStep = 60;
  // Klagenfurt, Quito, Cape Town, Tokyo, Anchorage, Auckland, Tromsø, Longyearbyen, the pole.
  std::pair<double, double> constexpr kPlaces[] = {{kLat, kLon},    {-0.18, -78.47},  {-33.92, 18.42},
                                                   {35.68, 139.69}, {61.22, -149.90}, {-36.85, 174.76},
                                                   {69.65, 18.96},  {78.22, 15.65},   {90, 0}};
  time_t const starts[] = {base::TimeGM(2026, 3, 19, 0, 0, 0),  base::TimeGM(2026, 5, 17, 0, 0, 0),
                           base::TimeGM(2026, 6, 20, 0, 0, 0),  base::TimeGM(2026, 7, 25, 0, 0, 0),
                           base::TimeGM(2026, 11, 25, 0, 0, 0), base::TimeGM(2027, 1, 14, 0, 0, 0)};
  for (auto const & [lat, lon] : kPlaces)
  {
    for (time_t const start : starts)
    {
      bool isNight = IsNight(start, lat, lon);
      time_t next = GetNextNightCheck(start, lat, lon);
      int checks = 0;
      for (time_t now = start; now < start + 4 * 24 * 3600; now += kStep)
      {
        TEST_GREATER(next, now - kStep, (lat, lon));
        if (now >= next)
        {
          isNight = IsNight(now, lat, lon);
          next = GetNextNightCheck(now, lat, lon);
          ++checks;
        }
        // Not at the second of the sunset itself.
        if (now + 1 != next)
          TEST_EQUAL(isNight, IsNight(now, lat, lon), (lat, lon, now));
      }
      // The sunrise, the sunset and the end of the UTC day.
      TEST_LESS_OR_EQUAL(checks, 4 * 3, (lat, lon, start));
    }
  }
}

// To the second: at the sunset's own the sun is up still, at the next one it is night, and it was to be asked then.
UNIT_TEST(Daylight_NightBySeconds)
{
  time_t const noon = base::TimeGM(2026, 12, 14, 11, 0, 0);
  time_t const sunset = GetSunsetTime(noon, kLat, kLon);
  TEST_EQUAL(GetNextNightCheck(noon, kLat, kLon), sunset + 1, ());
  TEST(!IsNight(sunset, kLat, kLon), ());
  TEST(IsNight(sunset + 1, kLat, kLon), ());
  time_t const midnight = base::TimeGM(2026, 12, 15, 0, 0, 0);
  TEST_EQUAL(GetNextNightCheck(sunset + 1, kLat, kLon), midnight, ());
  time_t const sunrise = GetSunriseTime(midnight, kLat, kLon);
  TEST_EQUAL(GetNextNightCheck(midnight, kLat, kLon), sunrise, ());
  TEST(IsNight(sunrise - 1, kLat, kLon), ());
  TEST(!IsNight(sunrise, kLat, kLon), ());
}
}  // namespace daylight_tests
