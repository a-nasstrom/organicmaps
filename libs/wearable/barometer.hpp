#pragma once

#include "wearable/workout_metrics.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

namespace wearable
{
// The height from the watch's barometer (D-C; docs/wearables_review/11_opus_specs.md, "Altitude and ascent"). The air
// pressure gives the change of the height well (decimeters) but not the height itself, and the weather moves it by
// about 8 m per hPa; the terrain under the user, or the GPS, gives the height itself but coarsely. So the shown height
// is the barometer's change plus an offset that follows the terrain slowly: the weather's drift over hours goes, the
// steps of the terrain's grid and the GPS's noise do not show. Pure: the session feeds it the journal's records, so a
// replay gives the same heights. Seconds are the session's.
class Barometer
{
public:
  // The hypsometric equation, dh = R_d / g0 * T * ln(p1 / p2): R_d = 287.05 J/(kg K), g0 = 9.80665 m/s^2.
  static double constexpr kMetersPerKelvin = 29.27;
  // Without a measured temperature, the ICAO standard atmosphere's (ISO 2533): 15 °C at the sea, 6.5 K less a
  // kilometer up. The scale of every height change is off by 1/288 (0.35%) per kelvin the air differs from it.
  static double constexpr kSeaLevelKelvin = 288.15;
  static double constexpr kLapseKelvinPerMeter = 0.0065;
  // A median of this many samples, against a gust or the arm's swing; at one a second it lags 2 s.
  static size_t constexpr kMedianSamples = 5;
  // Changes of the height within this are noise for the climb and the descent (the barometer's noise is a few
  // decimeters; the GPS's and the terrain's need 5 m, workout_analysis::kClimbThreshold).
  static double constexpr kDeadBandMeters = 2;
  // No pressure for this long: the barometer stopped, the heights are the GPS's or the terrain's again until it comes
  // back. A gap is harmless to the height itself: its change across the gap is in the next pressure.
  static double constexpr kStaleSeconds = 60;

  // The offset to the height above the sea. First the median of what the references tell over kStartSeconds from the
  // first one, then a slow correction with the time constant kOffsetTauSeconds, the long end of the spec's 20-30 min:
  // the terrain's error (DEM: about 5 m, 16 m at 90% by SRTM's specification) is on every walk and is averaged over
  // 30 min of it, some 2.5 km, so that its steps move the height by centimeters a second and add no climb on the flat;
  // a usual day's weather, 1 hPa in 3 h (3 m/h), is followed with a lag of 1.5 m, a front's 2 hPa an hour (17 m/h)
  // with 8.5 m, which only few outings meet.
  static double constexpr kStartSeconds = 30;
  static double constexpr kOffsetTauSeconds = 30 * 60;
  // A reference by the terrain: its height's error, and how a position's horizontal error becomes a vertical one on a
  // slope of 1 in 4 (the map tells no slope). Beyond kMaxTerrainAccuracy the terrain is at another place.
  static double constexpr kTerrainSigmaMeters = 5;
  static double constexpr kSlope = 0.25;
  static double constexpr kMaxTerrainAccuracy = 30;
  // The GPS's height is a reference only with its vertical accuracy within this (as WorkoutSession shows it) and with
  // no terrain under the user for kTerrainHoldSeconds: its own errors last minutes.
  static double constexpr kMaxVerticalAccuracy = 20;
  static double constexpr kTerrainHoldSeconds = 120;

  // A pressure, Pa, and the air's temperature when measured. `counts`: the change is climbed or descended (the user
  // moves); standing, paused or stopped the weather's drift is no climb.
  void AddPressure(double seconds, double pascals, std::optional<double> celsius, bool counts);
  // A position's heights: the terrain's under it (the map's DEM) with the position's horizontal accuracy, the GPS's
  // with its vertical accuracy. Before the first pressure and while the barometer is stopped: nothing.
  void AddReference(double seconds, std::optional<double> terrain, std::optional<double> horizontalAccuracy,
                    std::optional<double> gps, std::optional<double> verticalAccuracy);

  // A pressure within kStaleSeconds.
  bool IsLive(double seconds) const;
  // Meters above the sea; none before a reference: then only the change is known.
  std::optional<double> GetAltitude() const;
  // The height the climb and the descent are counted on: the change since the first pressure, with the offset's
  // corrections since its start (the weather's drift goes from the climb too). Continuous: never steps when the offset
  // becomes known. None before the first pressure.
  std::optional<double> GetClimbHeight() const;
  // Counted with kDeadBandMeters while counting; none before two pressures.
  std::optional<workout_metrics::Climbs> GetClimbs() const { return m_climbs.Get(); }

private:
  double GetKelvin(std::optional<double> celsius) const;

  std::deque<double> m_window;
  std::optional<double> m_median;
  std::optional<double> m_lastPressureSeconds;
  // The change of the height since the first pressure.
  double m_relative = 0;

  std::optional<double> m_offset;
  std::optional<double> m_startSeconds;
  std::vector<double> m_startOffsets;
  // The offset when its start ended: the corrections since count for the climb.
  std::optional<double> m_startOffset;
  std::optional<double> m_lastReferenceSeconds;
  std::optional<double> m_lastTerrainSeconds;

  workout_metrics::ClimbCounter m_climbs{kDeadBandMeters};
};
}  // namespace wearable
