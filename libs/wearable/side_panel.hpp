#pragma once

#include "wearable/look.hpp"
#include "wearable/workout_metrics.hpp"

#include "platform/measurement_utils.hpp"

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wearable::screen
{
// The panel on the left of the map during an outing, in place of the turn's panel and the bottom bars: what it shows
// and in which order, one rule for both watches (docs/WEARABLES_PLAN_H.md, proposal 2). Each app only draws it. The
// values are in meters, m/s, seconds and beats per minute, none when not known; the texts by GetSpeedText and
// GetArrivalText here, the distances by platform::Distance.

// What goes on on the map, in the order of both apps' navigators.
enum class OutingPhase : uint8_t
{
  Idle,
  // A route is built, or shown before the start.
  Building,
  Preview,
  Navigating,
};

struct MapState
{
  OutingPhase m_phase = OutingPhase::Idle;
  // The route built is the phone's, taken over: its guidance is shown until the watch's own begins.
  bool m_isStartingAtOnce = false;
  // A walk or a ride is measured on this watch.
  bool m_isRecording = false;
  // The phone navigates and its route is on the map.
  bool m_isPhoneGuiding = false;
  // A card lies over the map where the panel is: a trail's or a way's to go, a point asked for, a map to download. The
  // place's and that of the phone's route taken over only with the mark: they are beside the usual panel.
  bool m_hasCard = false;
};

enum class PanelShow : uint8_t
{
  Hidden,
  Whole,
  // The minimal one (PanelForm), whatever the user's setting.
  Mark,
};

// The panel stays through the whole outing, also beside a place looked at: a tap on it opens the outing's cards, and
// the position does not move aside and back. But a card over it, or a route built or
// shown before the start, would leave it empty, and what is chosen needs the whole width of the map: the mark tells of
// the outing and of the turn then, until the start or the cross. The phone's route taken over is told on by the panel:
// it starts by itself in a moment.
PanelShow GetPanelShow(MapState const & state);

// How much of the panel there is, the user's setting; never none at all. Both apps keep it by its number.
enum class PanelForm : uint8_t
{
  Usual,
  // A small mark over the map (MinimalPanel).
  Minimal,
};

// The panel's share of the screen's width. The large number takes three digits and the turn's distance "120 m" without
// being drawn smaller from 61 points on (26 and 16 points of the rounded heavy type, 54 points wide at most, and the
// margins): the smallest screens of both, 192 dp round and 162 points wide (SE 40 mm), give just that.
double constexpr kPanelShareRound = 0.32;
double constexpr kPanelShareRectangular = 0.38;

// The minimal one lies over the map and takes none of its width: the position (GetFollowedAnchor) and all that keeps to
// the map's part have the whole screen back.
double GetPanelShare(bool isRound, PanelForm form = PanelForm::Usual);

// What the guidance tells of the route followed, the watch's or the phone's.
struct FollowedRoute
{
  std::optional<double> m_metersToTurn;
  // It is the end of the way: the distance to it is the distance left.
  bool m_isTurnFinish = false;
  // IsTurnPanelDue: near the turn, or just told by the voice.
  bool m_isTurnDue = false;
  bool m_isOffRoute = false;
  // How far the route is, from the first position off it (RouteFollower::State::m_metersToRouteShown); none on it.
  std::optional<double> m_metersToRoute;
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
  bool m_isRoundScreen = false;
  std::optional<double> m_heartRate;
  // What the zones count from; none when not known.
  std::optional<double> m_maxHeartRate;
  std::optional<double> m_metersDone;
  std::optional<double> m_ascent;
  // Over the moving time (Snapshot::m_averageSpeed).
  std::optional<double> m_averageSpeed;
  // No position for a while (Snapshot::m_positionLost).
  bool m_isPositionLost = false;
  // A pause that may be the GPS's (WorkoutSession::IsPauseProvisional).
  bool m_isPauseProvisional = false;
  // A recovered route waits for the first position.
  bool m_isWaitingToResume = false;
  bool m_isPausedByUser = false;
  bool m_isAutoPaused = false;
  // A walk or a ride is measured on this watch: not so along the phone's route alone.
  bool m_isRecording = true;
  std::optional<FollowedRoute> m_route;
};

// Whether the numbers are of now, the first that holds; but for Current, a small sign in the heart rate's place and the
// large number dimmed: it stands still.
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
    // Not within kTurnHereMeters, nor at the finish while the large number is the same distance: the sign alone.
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
  // For its sign's color, 1 to 5 (workout_metrics::GetZone), 0 below the first; none with no maximum known.
  std::optional<size_t> m_heartZone;
  // Notice::PositionLost waits to be told. Not for a pause that may be the GPS's: its sign alone, or each short gap
  // would be told in words.
  bool m_isPositionLostTold = false;
  // Always while a route is followed, but for off it or against it: the next turn is not the one to take then.
  std::optional<Turn> m_turn;
  // Off the route, in the turn's place: the sign of it with the distance back.
  std::optional<double> m_metersToRoute;
  // The large number. It never becomes another one for want of its value, or the glance would be misread: a dash.
  Field m_main;
  // Under it, from the top down: two at most, their values always known.
  std::vector<Field> m_lines;
  // The distance left is to the route's start.
  bool m_isToStart = false;
  // Along the route, from 0 to 1, for the line at the panel's edge; none without a route.
  std::optional<double> m_progress;
  double m_share = 0;
};

// This near the turn is here: its sign tells to take it, not a distance that ends as "0 m".
double constexpr kTurnHereMeters = 10;

// One panel for a walk and a ride, for now (the owner's choice of 2026-12-23; before, a walk's large number was the
// distance and a ride's the speed now).
//                         | the large number | the lines under it, those known
// On a route              | average speed    | climb left (not on the approach: it is the route's), distance left; with
//                         |                  | the finish as the turn, which tells that distance, the arrival instead
// Free                    | average speed    | climb done, distance done
// Along the phone's route | distance left    | climb left, arrival
//  not measured here      |                  |
SidePanel GetSidePanel(SidePanelInput const & input);

// What the minimal panel's color and sign tell, the first that holds, in the order of the notices: the color alone is
// not seen by everyone, nor in the sun. All but Usual have a sign.
enum class MinimalState : uint8_t
{
  Usual,
  Rerouting,
  PositionLost,
  // Against the route: the sign to turn around.
  WrongWay,
  OffRoute,
  // By the user, who alone ends it; or by itself, ending as the user moves: the signs of OutingState tell them apart.
  Paused,
  AutoPaused,
};

// One number, or the turn as it comes near; the rest is a tap away, in the cards. The state's sign is over the number
// in place of its unit, or beside the turn.
struct MinimalPanel
{
  MinimalState m_state = MinimalState::Usual;
  // The state's sign in place of the number and the turn: to turn around, or when the number is a distance. Under the
  // sign, without its unit, it would be read as the way back to the route.
  bool m_isSignAlone = false;
  // Off the route, in place of the number: how far it is, under the state's sign; none when not known.
  std::optional<double> m_metersToRoute;
  // The usual panel's large number.
  SidePanel::Field m_main;
  // In the number's place while the usual panel emphasises it: the sign with its distance, or alone when it is here.
  std::optional<SidePanel::Turn> m_turn;
  // Along the route, from 0 to 1, for the rim; none without a route.
  std::optional<double> m_progress;
  // Of the screen's width, taken from the map: GetPanelShare of this form.
  double m_share = 0;
};

// isRerouting: Notice::Rerouting waits to be told. The notices are the usual panel's: GetNotice is asked with the turn
// of GetSidePanel, which gives way to a far one too.
MinimalPanel GetMinimalPanel(SidePanelInput const & input, bool isRerouting);

// Of the whole minimal panel, the number, the sign and the rim, in place of their usual colors; none in the usual
// state.
std::optional<Look::Color> GetMinimalColor(Look const & look, MinimalState state);

// The speed's number in the panel, without its unit: whole from 10 up, with one decimal below.
std::string GetSpeedText(double metersPerSecond, measurement_utils::Units units);

// "-48 m", "+4 min", "9:45 +1": in a language from right to left the first sign would go to the other side of its
// number, they are isolated together there.
std::string KeepSign(std::string const & text, std::string_view language);
// In the language of the app.
std::string KeepSign(std::string const & text);

// A height or a climb with its unit, whole meters or feet.
std::string GetHeightText(double meters);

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
  // Of the direction to a point (PointDirection::OnPosition).
  PointReached,
  // The answer to "To here" of a trail the user is on (TrailPoint::IsOnTrail).
  OnTrail,
  Lap,
  // A mark dropped: the answer to the user's press.
  Mark,
  // Of passing: they begin by MayTellPassing.
  Daylight,
  PlaceAhead,
};

// The one to tell of those that wait, with the panel's turn; None when there is none or the turn is not to be
// disturbed. isStopAsked: the card asks whether to skip a stop passed by (MissedStop::IsAsked), what would lead back to
// it (Rerouting, WrongWay, OffRoute) is not told, the rest is as always.
Notice GetNotice(std::vector<Notice> const & waiting, std::optional<SidePanel::Turn> const & turn,
                 bool isStopAsked = false);

// Whether the notice shown tells the mark (WorkoutSession::OnMarkTold): its own, or the lost position's, which says of
// a mark that waits for a position (WorkoutSession::IsMarkWaiting) that it does.
bool TellsMark(Notice notice, bool isMarkWaiting);

std::string DebugPrint(OutingPhase phase);
std::string DebugPrint(PanelShow show);
std::string DebugPrint(OutingState state);
std::string DebugPrint(PanelForm form);
std::string DebugPrint(MinimalState state);
std::string DebugPrint(Notice notice);
}  // namespace wearable::screen
