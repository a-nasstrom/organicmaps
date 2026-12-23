#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace wearable
{
class WorkoutSession;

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

// The user's rests on an outing, so that the arrival holds on a hike with stops: the time left at the user's pace is
// moving time, the arrival is now + that * (1 + rho), where rho = (rho0 * T0 + T_rest) / (T0 + T_moving) is the
// outing's rests over its moving time, drawn to the prior rho0 until its moving time outweighs T0
// (docs/wearables_review/11_opus_specs.md, V-31). Learned per way of travel and kept between outings beside the pace:
// the prior of an outing is rho0 drawn to the outings before it, as the pace's factor is drawn to 1.
class RestRatio
{
public:
  // The spec's prior (V-31, our own estimate, not a measurement): a tenth of the moving time, weighted as an hour of
  // it.
  static double constexpr kPrior = 0.10;
  static double constexpr kPriorSeconds = 3600;
  // Our choice: a pause counts as a rest up to 15 min. The rests of a walk or a ride recur (a drink, a look at the map,
  // a red light, a rest of 5-15 min an hour or two); a longer pause, a lunch or a visit, is a one-off that does not
  // come again each hour, and counted whole it would stretch all the time left: an hour's lunch after an hour's walk
  // would add half of the way left to the arrival.
  static double constexpr kMaxRestSeconds = 15 * 60;
  // Our choices, as the pace's: an outing of less than 30 min moving teaches the next ones nothing (a walk to the shop,
  // whose one stop would weigh much); at most 10 h of moving time are kept, scaled down so that the recent outings
  // count as much.
  static double constexpr kMinOutingSeconds = 30 * 60;
  static double constexpr kMaxKeptSeconds = 10 * 3600;
  // Our choice: rho is at most 1, resting as long as moving. A hiker resting a third of the time (rho 0.5: photos,
  // children, a long climb taken in short stretches) is real and left as it is; resting more than moving is not a walk
  // or a ride but a recording left on (at home, at a meal), and three times the moving time would make every arrival
  // and sunset warning absurd. An outing over it teaches the next ones nothing; a kept text over it is not read.
  static double constexpr kMaxRatio = 1;
  // Our choice (review 8): the prior weighs T0 plus the moving time of the outings kept, at most 3 h, against the
  // outing under way: a stop of 15 min 5 min into a walk moves the arrival less when the user's rests are known.
  static double constexpr kMaxPriorWeightSeconds = 3 * 3600;

  struct Outing
  {
    // The outing's start (wall milliseconds, as journaled): the same outing again after a recovery.
    int64_t m_id = 0;
    double m_movingSeconds = 0;
    // Its pauses, each counted up to kMaxRestSeconds.
    double m_restSeconds = 0;
    // Not of the rests: the way done before a kill (WorkoutSession::GetDoneBeforeMeters), for the guidance told with
    // it.
    double m_doneMeters = 0;

    bool operator==(Outing const &) const = default;
  };

  // Each pause, from and to, counted up to kMaxRestSeconds.
  static double GetRestSeconds(std::vector<std::pair<double, double>> const & pauses);
  // The outing of a workout so far, from its journaled state (a replay gives the same): the moving time, the pauses
  // auto and by hand, the one under way to now; not one the GPS's silence began while the motion says moving, not
  // settled yet (WorkoutSession::IsPauseProvisional), nor one withdrawn afterwards: no stop after all.
  static Outing GetOuting(WorkoutSession const & session, double monoNow);

  // The outing under way. A new one (another start) ends the last one seen, which then counts for the prior when it
  // was long enough (kMinOutingSeconds moving) with plausible rests (at most kMaxRatio of it); the same one again (each
  // position, after a recovery) only replaces it.
  void SetOuting(Outing const & outing);
  // rho0 drawn to the outings kept, the last one seen among them unless it is under way; at most kMaxRatio.
  double GetPrior() const;
  // rho: the prior, with the outing under way when there is one; at most kMaxRatio.
  double Get() const;
  // Moving seconds with the rests: the time to get there.
  double WithRests(double movingSeconds) const { return movingSeconds * (1 + Get()); }

  // Kept between outings: the outings before and the last one seen, not whether it is under way: after a relaunch it
  // is among those before until the workout tells it again. None for a text that is not one, or whose kept values no
  // outings give (negative, rests over kMaxRatio of the moving time, more than kMaxKeptSeconds): the prior then. A last
  // outing over kMaxRatio (one just begun with a long stop, a recording left on) is read as none.
  std::string ToString() const;
  static std::optional<RestRatio> FromString(std::string_view text);

private:
  struct Totals
  {
    double m_movingSeconds = 0;
    double m_restSeconds = 0;
  };

  void Keep(Outing const & outing);

  // The outings before the last one seen, moving and resting.
  Totals m_kept;
  std::optional<Outing> m_outing;
  bool m_isCurrent = false;
};

std::string DebugPrint(RestRatio::Outing const & outing);

// The pace's bands and the rests of a way of travel, kept between outings in one text: PersonalPace's, then "|" and
// RestRatio's. A pace's text alone, kept before the rests were, has the rests of a first outing.
std::string ToKeptText(PersonalPace::Bands const & bands, RestRatio const & rests);
// None when the pace's part is not one; rests that are not read are those of a first outing.
std::optional<std::pair<PersonalPace::Bands, RestRatio>> FromKeptText(std::string_view text);
}  // namespace wearable
