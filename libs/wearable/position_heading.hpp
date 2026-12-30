#pragma once

#include <optional>
#include <vector>

namespace wearable
{
// The directions that turn things on the watch maps (docs/WEARABLES_FEATURES.md, "Compass button and map
// orientation"): the position's mark (where the watch looks, the arrow of the way) and the map's own turn. One core for
// both watches, so that the compass's noise, the wrist's swing and the GPS course's noise are treated alike.
//
// Angles are in degrees clockwise from the north; times in seconds of one monotonic clock.

// One source of directions, smoothed: a time-weighted circular mean, atan2(sum(w * sin), sum(w * cos)), with the
// weight of a direction falling as e^(-age / slow), so that 359 and 1 give 0 and a wild sample only shortens the mean
// instead of pulling it. Between samples the last one holds (a compass that tells only its changes), for at most
// m_maxSampleSeconds (a GPS course is a moment's).
//
// A clear turn goes through faster than noise: when the recent mean (m_recentSeconds) lies m_recentTurnDegrees or more
// off the mean, or two samples in a row m_sampleTurnDegrees or more on the same side, or the recent mean stays
// m_heldDegrees off it on one side for m_heldSeconds, the mean turns toward the recent one with m_turnSeconds instead,
// as an angle (so a half turn glides one way, it does not collapse through nothing), until they are within
// kTurnEndDegrees. 360 for a rule not used.
class HeadingMean
{
public:
  struct Params
  {
    double m_slowSeconds = 0;
    double m_recentSeconds = 0;
    double m_turnSeconds = 0;
    double m_recentTurnDegrees = 360;
    double m_sampleTurnDegrees = 360;
    double m_heldDegrees = 0;
    double m_heldSeconds = 0;
    double m_maxSampleSeconds = 0;
  };

  // The watch's compass: 16 readings a second on Wear OS, the system's steps of the heading filter on watchOS.
  static Params Compass();
  // The GPS course, about one a second, or one per distance filter when the power is saved.
  static Params Course();

  explicit HeadingMean(Params const & params);

  void Add(double degrees, double seconds);
  // A sample that is a turn for sure, not noise: the mean turns to it at once.
  void TurnTo(double degrees, double seconds);
  // The mean at the time; earlier times are ignored. A turn begun goes through, also when no sample comes meanwhile.
  void Advance(double seconds);
  void Reset();

  // In [0, 360); none before the first sample.
  std::optional<double> Get() const;
  // Nothing moves until the next sample: the drawing needs no more steps.
  bool IsSettled() const;
  bool IsTurning() const { return m_turning; }

private:
  struct Vector
  {
    double m_east = 0;
    double m_north = 0;
  };

  void Step(double seconds);

  Params m_params;
  bool m_hasValue = false;
  double m_seconds = 0;
  double m_sampleSeconds = 0;
  Vector m_sample;
  Vector m_mean;
  Vector m_recent;
  bool m_turning = false;
  // Samples in a row off the mean by the turn's angle, and on which side.
  int m_offSamples = 0;
  int m_offSide = 0;
  // How long the recent mean is held off the mean on one side.
  double m_heldSeconds = 0;
  int m_heldSide = 0;
};

// Where the map turns to (docs/WEARABLES_FEATURES.md, "Compass button and map orientation").
enum class MapTurn
{
  // North up: as asked, and off navigation unless asked otherwise.
  NorthUp,
  // Along the compass around the user, by the position button without an outing.
  AlongCompass,
  // Along the way on an outing.
  AlongWay,
};

// How the map asked to turn with the user (isHeadingUp) turns: on an outing, a recording as well as a navigation, the
// way the user goes, however the watch is held (the owner's rule, 2026-12-24); looking at the map without one, along
// the compass.
MapTurn GetMapTurn(bool isOuting, bool isHeadingUp);

// Whether the position button turns the map. With the Compass setting off only on an outing, where the map goes along
// the way (the owner's rule, 2026-12-24); without one there is nothing to turn it by.
bool MayTurnMap(bool isOuting, bool usesCompass);

// The watch's look (the compass) and the user's way (the GPS course, or the course of the last positions when the GPS
// gives none), each smoothed by its HeadingMean. Moving or standing itself is the workout's (WorkoutSession, else the
// map's PositionTracker with the same stop), told by SetMoving: while it says moving, the course is trusted from
// kCourseUntrustedSpeed, so that a slow climb's switchbacks are followed (review 8 P0-1); not moving, only a way set
// off on for sure, which the session tells some 20 s later (FindNewWay). Where nothing says, from kCourseTrustedSpeed
// until below kCourseUntrustedSpeed. Untrusted, the last course is held for kHeldCourseSeconds from the stop itself,
// not the session's (FindStop), then it is gone (no direction for the arrow; the map turns as before a course); without
// any position, for kCourseLifetimeSeconds (review 8 P1-3).
class PositionHeading
{
public:
  PositionHeading();

  // The power plan's heading filter (PowerPlan::m_headingFilterDegrees): smaller changes of the compass are not taken,
  // as watchOS's own headingFilter does before they come.
  void SetCompassFilter(double degrees) { m_compassFilterDegrees = degrees; }
  // The power plan's distance filter in meters: with one a user standing gets no positions. 0 without one, and while
  // the app rests the GPS itself.
  void SetDistanceFilter(double meters) { m_distanceFilterMeters = meters; }
  // A reading from the true north; one the system calls invalid or unreliable is not passed. False when it is not
  // taken, a change under the filter: nothing new is to be drawn.
  bool OnCompass(double degrees, double seconds);
  // The compass stopped: an old look would point wrong.
  void StopCompass();
  // Whether the user moves, by the session; none where nothing says.
  void SetMoving(std::optional<bool> isMoving, double seconds);
  // An outing goes on: a route followed or a recording. It begins without a course: the one still held is the last
  // outing's or of the way before it, and would be taken for its own (PositionMarker keeps it). GetLastWay goes on.
  void SetOuting(bool isOuting);
  // A position, with the GPS's course and speed when it has them (negative when not).
  void OnFix(double lat, double lon, double accuracy, double course, double speed, double seconds);
  // The time goes on: the means glide toward their last samples.
  void Advance(double seconds);

  // Where the watch looks, for the position's mark and the compass on the button.
  std::optional<double> GetLook() const { return m_look.Get(); }
  // The last trusted course, held for a while when slower; none before the first and once it is too old.
  std::optional<double> GetCourse() const;
  // The last way known at all, however old: also of before the outing, and the GPS's course that the session does not
  // trust yet. Only for an outing's mark that knows nothing better (PositionMarker::Aim).
  std::optional<double> GetLastWay() const { return m_lastWay; }
  // Where the user goes: on the route along it, as the phone's arrow, so that the course's noise does not turn it; not
  // when going across or against it (within a quarter turn). The course lags the route's turns, by two steps of the
  // positions when the GPS gives none: until it is of positions after them, along the route as it went before is along
  // it still, else two turns close by swing the map there, back and there again. Straight on past a turn it is the
  // course again some meters later, told by the positions, which do not lag. `routeCourse`: the way the user goes
  // along the route (RouteFollower::State::m_routeBearing), negative off it; negative without a course.
  double GetWayCourse(double routeCourse);
  // Whether the user still goes the way the route went where the guidance matched it last, or stands: until it matches
  // the next position the correction onto the route's line is good for that way alone. False without `routeCourse`.
  bool IsStillAlong(double routeCourse) const;
  bool IsCourseTrusted() const { return m_isCourseTrusted; }
  // The GPS's speed, else the speed of the last positions while their course is fresh; negative when not known.
  double GetSpeed() const;
  bool IsSettled() const { return m_look.IsSettled() && m_course.IsSettled(); }

private:
  // The course of the positions since then; isNewWay by FindNewWay, also while the session does not say moving yet.
  void OnCourse(double course, double speed, double fromSeconds, double seconds, bool isNewWay = false);
  bool IsCourseGone(double seconds) const;
  struct Anchor;
  // For FindNewWay and FindStop.
  void KeepFix(Anchor const & fix);
  // Where the user turned back, or set off from a stop the session still tells: the last positions are of an even way
  // from there, by much more than of having stood since some time, as noise makes them. None while going on or
  // standing.
  std::optional<Anchor> FindNewWay();
  // The user stands since then, long before the session tells it: the course is held from there. By the last positions,
  // hardly farther along in kHeldCourseSeconds or more than their noise; by none for twice the time one was due in.
  std::optional<double> FindStop() const;
  std::optional<double> GetSilentStop(double seconds) const;
  void StandSince(double since);
  // The user went straight on where the route turned last.
  bool IsTurnPassed() const;

  HeadingMean m_look;
  HeadingMean m_course;
  double m_compassFilterDegrees = 0;
  double m_distanceFilterMeters = 0;
  std::optional<double> m_lastCompass;
  bool m_isCourseTrusted = false;
  std::optional<bool> m_isMoving;
  // Told by the positions (FindStop, GetSilentStop), until a new way or the session's next moving.
  bool m_isStanding = false;
  // The last trusted course is of a way set off on before the session told the moving.
  bool m_isSetOff = false;
  bool m_isOuting = false;
  // Since when no trusted course came while slower or standing.
  std::optional<double> m_untrustedSince;
  double m_trustedSeconds = 0;
  double m_seconds = 0;

  // The course of the last positions when the GPS gives none (positions from the phone, or ten meters apart): from two
  // steps in a row the same way, each beyond the fixes' accuracies, never from one jump (review 8 P1-4); trusted by
  // the GPS's speed when it has one. Turned back, the steps begun before the turn took up to 40 m more, and setting off
  // the session tells the moving 15 to 30 m late: there the way itself is told from standing (FindNewWay).
  struct Anchor
  {
    double m_lat = 0;
    double m_lon = 0;
    double m_seconds = 0;
    double m_accuracy = -1;
  };
  struct Step
  {
    double m_course = 0;
    double m_fromSeconds = 0;
    double m_seconds = 0;
  };
  // The last trusted course as it came, not smoothed, and since when the positions it is of are.
  double m_lastCourse = 0;
  double m_lastCourseSpeed = 0;
  std::optional<double> m_lastWay;
  double m_courseFromSeconds = 0;
  // The route's directions the user went along that the course may still be of, and until when; the last one the
  // latest.
  struct RouteCourse
  {
    double m_course = 0;
    // When the route turned to it, and the position then.
    double m_fromCourse = 0;
    double m_seconds = 0;
    Anchor m_from;
  };
  std::vector<RouteCourse> m_routeCourses;
  Anchor m_lastFix;
  std::optional<Anchor> m_anchor;
  // The last positions, with the GPS's course only while the session tells no moving, for FindNewWay, and how far they
  // are off the ways they are of.
  std::vector<Anchor> m_lastFixes;
  double m_noiseMeters = 0;
  std::optional<Step> m_lastStep;
  double m_fixSpeed = -1;
  double m_fixSeconds = 0;
  double m_derivedSpeed = -1;
  double m_derivedSeconds = 0;
};

// The map's heading after a change: 0 north up; along the compass, else the way; along the way, else the compass (the
// course is held a while when standing, so the wrist's turns do not turn the map at each stop; the compass before the
// first course and once it is gone).
// `wayCourse` and `look` negative when not known; the map is kept as it is when neither is. It turns only by
// kMapTurnDegrees or more (fewer frames), unless forced.
double TurnMap(MapTurn turn, double current, double wayCourse, double look, bool force);
// Whether the map is turned along a direction: not before the first one is known, the map still north up. Then it stays
// turned as it was.
bool IsMapTurned(MapTurn turn, bool wasTurned, double wayCourse, double look);

// The position button of a turned map is a compass: a letter in the middle, the needle's two ends by the rim. Both are
// of one number, where the north is on the screen, degrees clockwise from its top, so that the letter never tells
// another side than the red end; asked at each change of it with what is shown now, -1 at first.
// The side of the world the top of the watch looks at: 0 the north, then clockwise by 45°, 7 the northwest. Changed
// only kCompassSideMarginDegrees beyond its edge: on it the letter would jump to and fro.
int GetCompassSide(double north, int shownSide);
// The turn of the ends, [0, 360): by steps of kCompassStepDegrees, the shown one kept until a whole step off.
int GetCompassTurn(double north, int shownTurn);

int constexpr kCompassSides = 8;
double constexpr kCompassSideMarginDegrees = 5;
int constexpr kCompassStepDegrees = 5;

// The map turns only by this much or more: its frame is composed again at rest when turned.
double constexpr kMapTurnDegrees = 5;
double constexpr kCourseTrustedSpeed = 1.0;
double constexpr kCourseUntrustedSpeed = 0.5;
// Slower or standing, the last course is held this long: a hairpin's slowest steps, not a stop (review 8).
double constexpr kHeldCourseSeconds = 8;
// Without any position, longer than the rarest ones take (the power saved: 20 m at 0.5 m/s, 40 s).
double constexpr kCourseLifetimeSeconds = 60;
double constexpr kTurnEndDegrees = 2;
}  // namespace wearable
