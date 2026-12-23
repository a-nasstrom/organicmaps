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

// The accent line is shown from these heights of the screen on. The whole column with it is some 155 points high
// (heart rate 16, turn 28 and 18, number 28 and its unit 13, accent 14 and 18, five gaps of 4), without it 115. In the
// circle the panel's narrow top and bottom leave 123 of 192 dp and 161 of 227 (Wear OS calls a round screen large from
// 225 on); a rectangle leaves all but its corners, 165 of the 197 points of SE 40 mm.
double constexpr kMinAccentHeightRound = 225;
double constexpr kMinAccentHeightRectangular = 190;

// Always and Never are for the screenshots the owner chooses from.
enum class AccentMode : uint8_t
{
  ByScreen,
  Always,
  Never,
};

bool ShowsAccent(ScreenSize const & screen, AccentMode mode);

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
  WorkoutKind m_kind = WorkoutKind::Walk;
  ScreenSize m_screen;
  AccentMode m_accentMode = AccentMode::ByScreen;
  std::optional<double> m_heartRate;
  std::optional<double> m_metersDone;
  std::optional<double> m_ascent;
  std::optional<double> m_speed;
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
  // Its value always known. The first known of the kind's (see GetSidePanel), else no line; none when the screen is
  // too small (ShowsAccent).
  std::optional<Field> m_accent;
  // The distance left is to the route's start.
  bool m_isToStart = false;
  // Along the route, from 0 to 1, for the line at the panel's edge; none without a route.
  std::optional<double> m_progress;
  double m_share = 0;
};

//                 | the large number  | the accent line, the first known
// Walk on a route | distance left     | climb left (not on the approach: it is the route's), arrival
// Ride on a route | speed             | distance left, but with the finish as the turn, which tells it: arrival
// Walk, free      | distance done     | climb done
// Ride, free      | speed             | distance done
// A ride along the phone's route not measured here has no speed: the distance left and no accent line.
SidePanel GetSidePanel(SidePanelInput const & input);

// The speed's number in the panel, without its unit: whole from 10 up, with one decimal below.
std::string GetSpeedText(double metersPerSecond, measurement_utils::Units units);

// The arrival in the accent line: "9:45", the hours and minutes only. "AM" and "PM" or the day after ("+1") make it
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
