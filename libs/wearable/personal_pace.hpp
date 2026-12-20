#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wearable
{
// The user's own time on a route: the router's time on each stretch (on foot by Tobler's hiking function, by
// bicycle with its climbing penalty) times the user's factor for the stretch's grade, learned from the moving
// time against the router's on the way done and kept for the next routes. People differ more than the
// formulas do (one trail walked in 1.9 to 5.6 h, generic estimates up to 26% too long: Medicina 2025);
// Garmin's ClimbPro keeps such a speed-by-grade table for a climb, this one is for the whole route.
class PersonalPace
{
public:
  // Grade bands (rise over run): steep down, down, gently down, flat, gently up, up, steep up.
  static size_t constexpr kBandCount = 7;
  static constexpr std::array<double, kBandCount - 1> kBandBounds = {-0.15, -0.08, -0.03, 0.03, 0.08, 0.15};

  // Our choices: the factor is trusted after 10 min of the router's time on the way done, drawn to 1 before;
  // a band's after 5 min, drawn to the whole one before; at most 4 h are kept, scaled down so that the recent
  // way counts as much; factors stay within 0.4 to 3.
  static double constexpr kPriorSeconds = 600;
  static double constexpr kBandPriorSeconds = 300;
  static double constexpr kMaxSeconds = 4 * 3600;
  static double constexpr kMinFactor = 0.4;
  static double constexpr kMaxFactor = 3;
  // A stretch's grade over 100 m around it, as the terrain's heights wobble.
  static double constexpr kGradeMeters = 100;
  // Our choices: below this speed the user stands; a gap longer, a jump faster or a time far from the
  // router's is not learned from (a lost signal, a jump of the position, a ride on a bus).
  static double constexpr kMovingSpeed = 0.3;
  static double constexpr kMaxGapSeconds = 60;
  static double constexpr kMaxSpeed = 30;
  static double constexpr kMinRatio = 0.25;
  static double constexpr kMaxRatio = 4;

  // The router's seconds over a band's stretches and the user's moving seconds over them.
  struct Band
  {
    double m_routeSeconds = 0;
    double m_seconds = 0;
  };
  using Bands = std::array<Band, kBandCount>;

  static size_t GetBand(double grade);

  // The route: its elevation profile's distances and heights, and the router's time at each distance.
  void SetRoute(std::vector<double> const & distances, std::vector<double> const & altitudes,
                std::vector<double> const & routeSeconds);

  void SetBands(Bands const & bands) { m_bands = bands; }
  Bands const & GetBands() const { return m_bands; }

  // The user's time over the router's on a band.
  double GetFactor(size_t band) const;
  // The user's seconds between two distances along the route.
  double GetSeconds(double fromMeters, double toMeters) const;
  // The user's seconds a meter on flat ground: the router's on the route's flat stretches times the user's factor
  // there; without flat stretches, the route's average times the user's overall factor; 0 without a route.
  double GetFlatSecondsPerMeter() const;

  // A position along the route at a time, moving or standing: learns from the way since the last one.
  void Update(double routeMeters, double timestampSeconds, bool moving);
  // Off the route, on the approach, paused: the next position starts anew.
  void Interrupt() { m_last.reset(); }

  static std::string ToString(Bands const & bands);
  static std::optional<Bands> FromString(std::string_view text);

private:
  struct Stretch
  {
    double m_from = 0;
    double m_to = 0;
    double m_routeSeconds = 0;
    size_t m_band = 0;
  };
  struct Position
  {
    double m_meters = 0;
    double m_timestamp = 0;
  };

  // The router's seconds of each band between two distances.
  std::array<double, kBandCount> GetRouteSeconds(double fromMeters, double toMeters) const;
  double GetOverallFactor() const;

  std::vector<Stretch> m_stretches;
  Bands m_bands;
  std::optional<Position> m_last;
};

std::string DebugPrint(PersonalPace::Band const & band);
}  // namespace wearable
