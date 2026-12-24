#pragma once

#include "wearable/activity_journal.hpp"
#include "wearable/personal_pace.hpp"
#include "wearable/route_follower.hpp"
#include "wearable/screen_lists.hpp"
#include "wearable/way_back.hpp"
#include "wearable/workout_session.hpp"

#include "geometry/point2d.hpp"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

// The parity harness (docs/WEARABLES_PLAN_C.md, 3B; README.md in this folder). Each fixture is an outing run live
// through the core into a journal, kept with what the core showed live: the snapshot each 10 s, every event, the
// summary, every pause, lap, sample and point of the way, and on a guided outing the guidance at every position. The
// core's replay of the journal must show the same (parity_tests.cpp); so must each watch's bridge when the journal is
// driven through its real input calls, record by record, as the app makes them (wear_bridge_tests.cpp,
// watch_bridge_tests.mm). A field log of a watch is the same file.
namespace parity
{
// One line of an expectation: a key and its values, a value "none" for one not known; a text for route_id and the
// guidance's events.
struct Line
{
  std::string m_key;
  std::vector<std::optional<double>> m_values;
  std::string m_text;
};
using Lines = std::vector<Line>;

std::string ToText(Lines const & lines);
// A "nan" or "inf" in the text is no number: the parse fails the test.
Lines Parse(std::string const & text);
std::string ReadFile(std::string const & path);
void WriteFile(std::string const & path, std::string const & text);

// The lines with this key, in order.
Lines Select(Lines const & lines, std::string const & key);
// What a bridge does not tell, left out on both sides: whole keys, or values of a key by their index.
struct Untold
{
  std::set<std::string> m_keys;
  std::map<std::string, std::set<size_t>> m_values;
};
// Equal within the numbers' noise (1e-6 relative, wall times to the millisecond); the first difference as text, empty
// when equal. A NaN anywhere is a difference.
std::string Compare(Lines const & expected, Lines const & actual, Untold const & untold = {});

// The fixtures, in data/test_data/wearable/parity: <name>.journal and <name>.expected; <name>.wear what the Wear OS
// bridge returned, read by the Kotlin tests. A name with no outing in RunLive is a field log.
std::vector<std::string> const & FixtureNames();
std::string FixturePath(std::string const & name, std::string const & extension);
// A path of its own under the temporary folder: tests of several agents run at once.
std::string TempPath(std::string const & name);
// Set WEARABLE_REGENERATE_FIXTURE to the repository's root to write the fixtures anew there; nothing is written
// otherwise.
std::optional<std::string> RegenerationFolder();

// Runs the outing live through the core into the journal at `path` and tells what it showed. A field log: none.
std::optional<Lines> RunLive(std::string const & name, std::string const & path);

// The guidance of a guided fixture, fed the journal's positions as both watches feed theirs, the progress and the
// rebuilds as both do (a build takes 3 s). `onState` sees each state; the lines are "nav" for each position and
// "guidance" for the rebuilds; with the workout's outing at each position, as both watches pass it to their routers
// (RestRatio, a first walk's), also "arrival": the seconds to the finish with the rests. None for a fixture that is
// not guided.
class GuidedWalk
{
public:
  using OnState = std::function<void(double seconds, wearable::RouteFollower::State const & state)>;
  static std::unique_ptr<GuidedWalk> Make(std::string const & name, OnState onState = {});
  virtual ~GuidedWalk() = default;
  // The progress to journal, when on the line followed.
  virtual std::optional<double> OnFix(double seconds, wearable::activity_journal::Fix const & fix,
                                      std::optional<wearable::RestRatio::Outing> const & outing = {}) = 0;
  virtual Lines const & GetLines() const = 0;
};
// The "nav" line of a state at a time: the notice, the flags in the order of WearRouter::Update, the distances.
Line NavLine(double seconds, wearable::RouteFollower::State const & state);
// The "arrival" line: the seconds to the finish with the rests (State::m_arrivalSeconds).
Line ArrivalLine(double seconds, double arrivalSeconds);
// The "outing" line each 10 s: the outing's moving and rests' seconds (RestRatio::GetOuting; its start is the
// header's).
Line OutingLine(double seconds, wearable::RestRatio::Outing const & outing);
// The line the track_walk fixture follows (the Wear OS router follows it as its app does).
std::vector<m2::PointD> TrackWalkPoints();

// What the core, or a watch's bridge, is driven through: the app's calls, each at its monotonic time.
class Target
{
public:
  virtual ~Target() = default;
  virtual void Start(wearable::activity_journal::Header const & header, std::string const & path, double mono,
                     int64_t wallMs) = 0;
  // The app killed: no End, the journal as the writer left it.
  virtual void Kill() = 0;
  virtual void Recover(std::string const & path, double mono, int64_t wallMs) = 0;
  virtual void Fix(double mono, wearable::activity_journal::Fix const & fix) = 0;
  virtual void HeartRate(double mono, double bpm) = 0;
  // The barometer's, Pa; no watch gives the air's temperature.
  virtual void Pressure(double mono, double pascals) = 0;
  // The terrain's height read for the position at these coordinates.
  virtual void Terrain(double mono, double lat, double lon, double meters) = 0;
  virtual void Plan(double mono, wearable::activity_journal::Plan const & plan) = 0;
  virtual void Motion(double mono, std::optional<bool> isStill) = 0;
  virtual void Progress(double mono, double passedMeters) = 0;
  virtual void SetPaused(double mono, bool paused) = 0;
  virtual void Lap(double mono) = 0;
  virtual void Mark(double mono, double lat, double lon) = 0;
  virtual void End(double mono, int64_t wallMs) = 0;
  virtual void Tick(double mono, int64_t wallMs) = 0;
  // What the screens read each second, as now (the shown moving time is latched): a "snapshot" line of the seconds
  // and the values in wearable::WorkoutSession::Snapshot's order.
  virtual Line Snapshot(double seconds, double mono) = 0;
  // "event" lines: type, seconds, by the user, the lap's number, meters and seconds.
  virtual Lines TakeEvents() = 0;
  // The outing so far, as the app reads it for the arrival's rests.
  virtual wearable::RestRatio::Outing Outing(double mono) = 0;
  // "header", "route_id", "summary", "pause", "hand_lap", "sample", "track" and "passed" lines; of an outing with
  // marks also "mark" lines and the ways back (WayBackLines).
  virtual Lines Final() = 0;
};

// The core's own target: the platform's calls straight on a WorkoutSession.
std::unique_ptr<Target> MakeCoreTarget();
// The lines of a session as the core tells them: Final() of the core's target.
Lines FinalLines(wearable::WorkoutSession const & session);
// What Back offers and the ways back, asked from a target: for each setting its "back_choice" lines (the setting, the
// mark or 0, the mode), then the way to the start and to each of the `marks` along the track, and the shortest one to
// the start: a "way_back" line (the mark, the mode, the target) and a "way_back_point" for each point of its line (the
// mark, latitude, longitude, 1 where the way to it is not known).
Lines WayBackLines(int marks, std::function<std::vector<wearable::BackChoice>(wearable::BackSetting)> const & choices,
                   std::function<std::optional<wearable::WayBack>(wearable::BackChoice const &)> const & wayBack);
// The cards a target's bridge tells of its session along a short walk: Back disabled near the start, enabled away from
// it, Continue after the user's pause (wearable::screen::GetCards).
void TestCards(
    Target & target,
    std::function<std::vector<wearable::screen::CardItem>(wearable::BackSetting, bool countsLaps)> const & cards);
// The body the fixtures' energy is estimated for (wearable::WorkoutEnergy, without the heart-rate path).
double constexpr kEnergyWeightKg = 75;
// The "energy" line's value: the samples' active energy for that body, as the watchOS app estimates it when Health
// measures none (Wear OS tells only Health Services' own).
std::optional<double> GetEnergy(wearable::WorkoutKind kind, std::vector<wearable::WorkoutPoint> const & samples);
Line SnapshotLine(double seconds, wearable::WorkoutSession::Snapshot const & snapshot);
Line EventLine(wearable::WorkoutSession::Event const & event);

// The monotonic time a fixture starts at; its seconds are added to it.
double constexpr kMonoStart = 10'000;

// Drives the journal through the target as an app makes its calls: each record at its time, a tick and a snapshot each
// second (kept each 10 s, with the outing), the events taken each second; a relaunch anchor is the app killed after
// `kill` (from the expectation, else the last record before it) and recovered from the journal the target writes at
// `path`. `onFix` sees each position after the target took it, as the apps guide by it then.
Lines Drive(Target & target, wearable::activity_journal::Contents const & journal, std::string const & path,
            std::optional<double> killSeconds,
            std::function<void(double seconds, wearable::activity_journal::Fix const & fix)> const & onFix = {});
// The kill of an expectation, when its outing had one.
std::optional<double> KillSeconds(Lines const & expected);
// The session's lines: all but the guidance's.
Lines SessionLines(Lines const & lines);
}  // namespace parity
