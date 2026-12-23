#pragma once

#include "wearable/workout_metrics.hpp"

#include "platform/measurement_utils.hpp"

#include <cstdint>
#include <ctime>
#include <optional>
#include <string>
#include <vector>

namespace wearable::screen
{
// The panel on the left of the map during an outing, in place of the turn's panel and the bottom bars: what it shows
// and in which order, one rule for both watches (docs/WEARABLES_PLAN_H.md, proposal 2). Each app only draws it. The
// values are in meters, m/s, seconds and beats per minute, none when not known; the texts by GetSpeedText and
// GetArrivalText here, the distances by platform::Distance.

// The screen in points (watchOS) or dp (Wear OS).
struct ScreenSize
{
  double m_width = 0;
  double m_height = 0;
  bool m_isRound = false;
};

// The panel's share of the screen's width. The large number takes three digits and the turn's distance "120 m" without
// being drawn smaller from 61 points on (26 and 16 points of the rounded heavy type, 54 points wide at most, and the
// margins): the smallest screens of both, 192 dp round and 162 points wide (SE 40 mm), give just that.
double constexpr kPanelShareRound = 0.32;
double constexpr kPanelShareRectangular = 0.38;

double GetPanelShare(bool isRound);

// Under the large number are two lines, the climb and the distance, from these heights of the screen on (Wear OS calls
// a round screen large from 225 on). On a smaller one their digits would be some 7 points high: the last line alone,
// larger.
double constexpr kMinTwoLinesHeightRound = 225;
double constexpr kMinTwoLinesHeightRectangular = 190;

// Always: both lines, Never: the last one alone, whatever the screen; for the screenshots the owner chooses from.
enum class AccentMode : uint8_t
{
  ByScreen,
  Always,
  Never,
};

bool HasTwoLines(ScreenSize const & screen, AccentMode mode);

// What the guidance tells of the route followed, the watch's or the phone's.
struct FollowedRoute
{
  std::optional<double> m_metersToTurn;
  // It is the end of the way: the distance to it is the distance left.
  bool m_isTurnFinish = false;
  // IsTurnPanelDue: near the turn, or just told by the voice.
  bool m_isTurnDue = false;
  bool m_isOffRoute = false;
  bool m_isWrongWay = false;
  // On the way to the route's start: the distance left is to it.
  bool m_isOnApproach = false;
  std::optional<double> m_metersLeft;
  // None when the route has no heights.
  std::optional<double> m_ascentLeft;
  // To the finish, with the user's rests.
  std::optional<double> m_arrivalSeconds;
  // Of the route passed, from 0 to 1.
  std::optional<double> m_completion;
};

struct SidePanelInput
{
  // Not looked at for now (see GetSidePanel).
  WorkoutKind m_kind = WorkoutKind::Walk;
  ScreenSize m_screen;
  AccentMode m_accentMode = AccentMode::ByScreen;
  std::optional<double> m_heartRate;
  std::optional<double> m_metersDone;
  std::optional<double> m_ascent;
  // Over the moving time (Snapshot::m_averageSpeed).
  std::optional<double> m_averageSpeed;
  // No position for a while, or a pause that may be the GPS's.
  bool m_isPositionLost = false;
  bool m_isPausedByUser = false;
  bool m_isAutoPaused = false;
  // A walk or a ride is measured on this watch: not so along the phone's route alone.
  bool m_isRecording = true;
  std::optional<FollowedRoute> m_route;
};

// Whether the numbers are of now, the first that holds; but for Current, a small sign in the heart rate's place.
enum class OutingState : uint8_t
{
  Current,
  // The numbers are the last position's.
  PositionLost,
  Paused,
  AutoPaused,
};

// From the top down.
struct SidePanel
{
  struct Turn
  {
    double m_meters = 0;
    // Near, or just told: drawn to be noticed.
    bool m_isEmphasised = false;
    // Not at the finish while the large number is the same distance: the sign alone.
    bool m_isDistanceShown = true;
  };

  struct Field
  {
    Metric m_metric = Metric::Distance;
    std::optional<double> m_value;
  };

  OutingState m_state = OutingState::Current;
  // None while the state's sign is in its place.
  std::optional<double> m_heartRate;
  // Always while a route is followed, but for off it or against it: the next turn is not the one to take then.
  std::optional<Turn> m_turn;
  // The large number. It never becomes another one for want of its value, or the glance would be misread: a dash.
  Field m_main;
  // Paused, by the user or by itself: the number stands still.
  bool m_isMainDimmed = false;
  // Under it, from the top down: two at most, their values always known.
  std::vector<Field> m_lines;
  // The distance left is to the route's start.
  bool m_isToStart = false;
  // Along the route, from 0 to 1, for the line at the panel's edge; none without a route.
  std::optional<double> m_progress;
  double m_share = 0;
};

// One panel for a walk and a ride, for now (the owner's choice of 2026-12-23; before, a walk's large number was the
// distance and a ride's the speed now).
//                         | the large number | the lines under it, those known
// On a route              | average speed    | climb left (not on the approach: it is the route's), distance left; with
//                         |                  | the finish as the turn, which tells that distance, the arrival instead
// Free                    | average speed    | climb done, distance done
// Along the phone's route | distance left    | climb left, arrival
//  not measured here      |                  |
SidePanel GetSidePanel(SidePanelInput const & input);

// The speed's number in the panel, without its unit: whole from 10 up, with one decimal below.
std::string GetSpeedText(double metersPerSecond, measurement_utils::Units units);

// The arrival in its line: "9:45", the hours and minutes only. "AM" and "PM" or the day after ("+1") make it
// wider than the narrowest panel (65 points of 61 at the line's size); the pages tell them.
std::string GetArrivalText(time_t arrival, int32_t utcOffsetSeconds, bool is24Hours);

// What is told for a while, or while it lasts, beside the panel, the most important first.
enum class Notice : uint8_t
{
  None,
  // The guidance does not guide as the user thinks.
  RouteNotRestored,
  Rerouting,
  PositionLost,
  WrongWay,
  OffRoute,
  // An emphasised turn comes here: nothing below is told over it.
  // The guidance's milestones.
  RouteStart,
  StopReached,
  Lap,
  // Of passing: not over a turn within kNoticeTurnMeters either.
  Daylight,
  PlaceAhead,
};

// The one to tell of those that wait, with the panel's turn; None when there is none or the turn is not to be
// disturbed.
Notice GetNotice(std::vector<Notice> const & waiting, std::optional<SidePanel::Turn> const & turn);

std::string DebugPrint(AccentMode mode);
std::string DebugPrint(OutingState state);
std::string DebugPrint(Notice notice);
}  // namespace wearable::screen
