#include "testing/testing.hpp"

#include "wearable/daylight.hpp"

#include "base/sunrise_sunset.hpp"
#include "base/timegm.hpp"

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

UNIT_TEST(Daylight_Arrival)
{
  time_t const now = base::TimeGM(2026, 12, 14, 13, 0, 0);
  auto const evening = *GetEvening(now, kLat, kLon);
  TEST_EQUAL(GetArrivalLight(now, evening.m_sunset - 60, kLat, kLon), Light::Day, ());
  TEST_EQUAL(GetArrivalLight(now, evening.m_sunset + 60, kLat, kLon), Light::AfterSunset, ());
  TEST_EQUAL(GetArrivalLight(now, evening.m_dark + 60, kLat, kLon), Light::AfterDark, ());
  // An arrival on the next day, in its morning, passes the night.
  TEST_EQUAL(GetArrivalLight(now, now + 22 * 3600, kLat, kLon), Light::AfterDark, ());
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
}  // namespace daylight_tests
