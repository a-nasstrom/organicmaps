#pragma once

#include "wearable/workout_metrics.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <utility>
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
  // While the user stands (the GPS's stop, a pause) the climb's reference holds (review 8 P1-1): the change since
  // counts (with the dead band) once larger than weather makes in that time, kWeatherMetersPerHour (a front's 17 m/h
  // with room), and the hold goes on from there; moving again, a change the weather can make is dropped. A slow steep
  // climb, which the stop detector calls stopped, climbs 100 m/h or more.
  static double constexpr kWeatherMetersPerHour = 20;
  // The allowance covers only the stop's last this long (review 8 follow-up): what drifted before goes to the reference
  // as the weather's, so that after a long stop a slow climb is not dropped under an allowance grown with the stop, nor
  // the stop's drift counted with it. 5 min: an allowance of 1.7 m, and in a front at most 1.4 m of drift counted with
  // a climb, both within the dead band.
  static double constexpr kHoldWindowSeconds = 5 * 60;
  // No pressure for this long: the barometer stopped, the heights are the GPS's or the terrain's again until it comes
  // back. A gap is harmless to the height itself: its change across the gap is in the next pressure.
  static double constexpr kStaleSeconds = 60;
  // The heights are kept this long, for the positions that come late, as in a batch (PWR-19): watchOS takes a
  // position's age up to this.
  static double constexpr kKeptSeconds = 10 * 60;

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
  // The first offset only from references this good (V-11: an indoor start's coarse positions tie it to another floor).
  static double constexpr kMaxStartAccuracy = 15;
  // A reference weighs at most this long of the time since the last one (review 8 P1-2: after a gap or a stop one
  // reading carried most of the offset): 0.5% of the way to it.
  static double constexpr kMaxReferenceSeconds = 10;
  // A reference this far off the offset, max(kOutlierSigmas * sigma, kOutlierMeters), is another place's (a bridge, a
  // tunnel, a gondola over the ground, a stale reading) unless it stays so for kOutlierSeconds.
  static double constexpr kOutlierSigmas = 3;
  static double constexpr kOutlierMeters = 15;
  static double constexpr kOutlierSeconds = 10 * 60;

  // Height gained or lost faster than a person climbs, over kClimbSpeedSeconds, is no climb (review 8 P2: a lift, a
  // gondola, a car to the trailhead), while the height shown follows it. Up: on foot and by bicycle 0.6 m/s (2160 m/h),
  // above a vertical kilometre's best pace (some 0.55 m/s) and a professional's climb by bicycle (some 0.5 m/s); a
  // chairlift goes 1-1.5 m/s up, a gondola 2-5. Down: on foot 1.5 m/s, a run down scree or a steep trail (runners
  // record as a walk); by bicycle 3 m/s, a descent at 90 km/h on 12%. Still counted as descent: a lift or a car going
  // down slower than these (a car at 50 km/h on 10% sinks 1.4 m/s).
  static double constexpr kClimbSpeedSeconds = 10;
  static double constexpr kMaxClimbSpeed = 0.6;
  static double constexpr kMaxDescentSpeedOnFoot = 1.5;
  static double constexpr kMaxDescentSpeedByBicycle = 3;

  explicit Barometer(bool isBicycle = false) : m_isBicycle(isBicycle) {}

  // Whose the changes of the height are.
  enum class Moves : uint8_t
  {
    // The user's.
    ByUser,
    // A stop the GPS made by itself: held until moving again, counted only beyond the weather's
    // (kWeatherMetersPerHour).
    Standing,
    // A pause by hand or a vehicle: the user is carried, none of it is climbed (review 9 P1-D).
    Carried,
  };
  // A pressure, Pa, and the air's temperature when measured.
  void AddPressure(double seconds, double pascals, std::optional<double> celsius, Moves moves);
  // The terrain's height under a position (the map's DEM), read for it, with the position's horizontal accuracy
  // (negative: not known). Before the first pressure and while the barometer is stopped: nothing.
  void AddTerrain(double seconds, double meters, double horizontalAccuracy);
  // A position's GPS height with its vertical accuracy: a reference only without the terrain under the user.
  void AddGps(double seconds, std::optional<double> gps, std::optional<double> verticalAccuracy);

  // A pressure within kStaleSeconds before that time.
  bool IsLive(double seconds) const { return GetClimbHeight(seconds).has_value(); }
  // Meters above the sea; none before a reference: then only the change is known.
  std::optional<double> GetAltitude() const;
  // The same at a time not long past; none before the first pressure and while the barometer was stopped.
  std::optional<double> GetAltitude(double seconds) const;
  // The height the climb and the descent are counted on: the pressure's own change since the first pressure. The
  // offset's corrections are never climbed (review 8 P1-2): a front's drift while moving is, as on any barometric
  // watch. None before the first pressure.
  std::optional<double> GetClimbHeight() const;
  std::optional<double> GetClimbHeight(double seconds) const;
  // Counted with kDeadBandMeters while counting; none before two pressures.
  std::optional<workout_metrics::Climbs> GetClimbs() const { return m_climbs.Get(); }
  // Where the climb stands, and back to it: what came since carried the user, told after the fact (a vehicle).
  workout_metrics::ClimbCounter::Mark GetClimbMark() const { return m_climbs.GetMark(GetClimbHeight()); }
  void GoBackClimb(workout_metrics::ClimbCounter::Mark const & mark);

private:
  double GetKelvin(std::optional<double> celsius) const;
  // Over the last kClimbSpeedSeconds the height went faster than a person climbs or descends.
  bool IsTooFast() const;
  void AddReference(double seconds, double height, double sigma, double accuracy);

  bool m_isBicycle;
  std::deque<double> m_window;
  // (seconds, the change of the height) over the last kClimbSpeedSeconds and one before.
  std::deque<std::pair<double, double>> m_recent;
  // The same over the last kKeptSeconds, through the gaps too.
  std::deque<std::pair<double, double>> m_heights;
  std::optional<double> m_median;
  std::optional<double> m_lastPressureSeconds;
  // The change of the height since the first pressure.
  double m_relative = 0;

  std::optional<double> m_offset;
  std::optional<double> m_startSeconds;
  std::vector<double> m_startOffsets;
  std::optional<double> m_lastReferenceSeconds;
  std::optional<double> m_lastTerrainSeconds;
  // Since when the references are all outliers.
  std::optional<double> m_outliersSince;

  workout_metrics::ClimbCounter m_climbs{kDeadBandMeters};
  // The pressure's time the climb's reference has been held since, while not counting.
  std::optional<double> m_holdSince;
  double m_holdHeight = 0;
  // (seconds, height) since m_holdSince while standing, for the window to slide.
  std::deque<std::pair<double, double>> m_held;
  void BeginHold(double seconds, double height);
  void EndHold();
  double m_lastClimbSeconds = 0;
  double m_lastClimbHeight = 0;
};
}  // namespace wearable
