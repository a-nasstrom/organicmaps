#pragma once

#include "wearable/route_ends.hpp"

#include "routing/vehicle_mask.hpp"

#include "geometry/point2d.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace wearable
{
class RouteBuilder;

// A line of a route by points on the map: the points tapped one after another (docs/WEARABLES_FEATURES.md, "A route by
// points").
struct DraftLine
{
  std::vector<m2::PointD> m_points;
  // Of a point not accepted yet, a leg still looked for or a way over the ground.
  bool m_isDashed = false;
};

// A route the user makes of points on the map, before it is built: the points accepted, the pin of the one that is not,
// the point tapped, and the legs between them, each found by itself. It starts at the user, whose way to the first
// point is a leg as any other, or at that point. What a touch does and what the card tells is decided here for both
// watches; they draw it, find the legs asked for and give them back. Not thread safe.
class RouteDraft
{
public:
  // A to Z.
  static size_t constexpr kMaxPoints = 26;
  // After the card's button became another one under the finger, a second quick tap does nothing this long.
  static double constexpr kButtonGuardSeconds = 0.5;

  using Point = RoutePoint;

  // The point the route is made from is the first one, accepted.
  explicit RouteDraft(Point const & start);

  // The user's position, mercator, at every fix. False when nothing changes: the way from there is looked for again
  // only once they are RouteBuilder::kApproachMeters away from where it began, and not before it is found.
  bool SetUser(m2::PointD const & user);
  // Whether a position is to come at all: without the location access, or with the location off, the route starts at
  // the first point.
  void SetCanLocate(bool canLocate);
  // The user's own choice, for the whole draft: at them, as by default, or at the first point.
  void SetStartsAtUser(bool startsAtUser);
  // Also while their position is waited for: the way from there comes with it.
  bool StartsAtUser() const { return m_startsAtUser && m_canLocate; }

  // A tap on the map: on an accepted point, within the radius, mercator, it is chosen, one chosen already is let go;
  // elsewhere the pin comes to the target, the map's object under the finger or the point tapped. While there is a pin,
  // every tap moves it.
  void Tap(m2::PointD const & finger, double radius, Point const & target);
  // The pin comes there: of the point chosen, moved so, or of a new one.
  void Put(Point const & target);
  bool CanPut() const { return m_pin || m_chosen || m_points.size() < kMaxPoints; }
  // The pin becomes a point of the route.
  void Accept();
  // The point chosen goes, the letters after it close up. Without points there is no route to make any more.
  void Remove();
  bool IsEmpty() const { return m_points.empty(); }

  // What the cross does, one step at a time.
  enum class Cross : uint8_t
  {
    // The pin goes, a point moved is where it was, or the point chosen is let go.
    Back,
    // Two points or more: the user is asked first.
    Ask,
    End,
  };
  Cross GetCross() const;
  void Back();

  // The points in their order as checkpoints of the route, without the user's; a round one ends at the first of them.
  std::vector<Point> GetRoute(bool isRound) const;

  // The route is to start at the user, and their position is not known: before it is made they are asked whether to
  // start at the first point or to wait.
  bool AsksForStart() const { return StartsAtUser() && !m_user; }
  // The position is waited for, the points as they are. Any touch of the points or the cross ends that, and so does
  // no way between them or a lost location access; the platform too, for what is not told here.
  void WaitForUser(bool isRound);
  void StopWaiting() { m_awaitedRound.reset(); }
  bool IsWaiting() const { return m_awaitedRound.has_value(); }
  bool IsRoundAwaited() const { return m_awaitedRound.value_or(false); }
  // Once the position is there: the route waited for is to be made now, true for a round one. Told once.
  std::optional<bool> TakeAwaited();
  // To be planned: from the user, or from the first point; that by the answer to the question is for this route only,
  // the points start at the user as before.
  RoutePoints MakeRoute(bool isRound, bool isFromFirstPoint);
  // Back from the route planned of them, its points changed there or not: they are the draft's now, the finish the last
  // one. The legs between those that stay are kept. A round route of GetRoute as it was leaves the draft as it is.
  void SetRoute(RoutePoints const & route);

  struct Mark
  {
    m2::PointD m_point;
    std::string m_letter;
    bool m_isChosen = false;
  };
  // Without the pin.
  std::vector<Mark> GetMarks() const;
  std::optional<Mark> GetPin() const;
  // The legs, the dashed ones under the others. A stretch gone twice is one line.
  std::vector<DraftLine> GetLines() const;
  // All that is to be seen of the route whole, the pin too.
  std::vector<m2::PointD> GetOutline() const;

  enum class LegResult : uint8_t
  {
    Found,
    NoWay,
    // A map there is not on the watch.
    NoMap,
    // Not known why: the way of the whole route tells.
    Failed,
  };

  struct LegToFind
  {
    uint32_t m_id = 0;
    m2::PointD m_from;
    m2::PointD m_to;
  };

  struct Leg
  {
    LegResult m_result = LegResult::Failed;
    // Of a leg found.
    double m_meters = 0;
    std::vector<m2::PointD> m_line;
    // Its segments off any way (GetGroundSegments).
    std::vector<uint32_t> m_ground;
    // Of the map that is missing.
    std::string m_mapId;
  };

  // The next leg without an answer, those of the pin first.
  std::optional<LegToFind> GetLegToFind() const;
  // Its answer is still waited for: not after its point moved on.
  bool IsAwaited(uint32_t id) const;
  // False for one not awaited any more: it is dropped.
  bool SetLeg(uint32_t id, Leg && leg);
  // For another way of travel, or other maps.
  void ForgetLegs();

  struct Card
  {
    enum class Title : uint8_t
    {
      // "Point B".
      Point,
      // m_length.
      Length,
    };
    enum class Details : uint8_t
    {
      // "Tap the map".
      TapMap,
      // m_text as it is.
      Text,
      // No way to the point of m_letter.
      NoWay,
      // The map of the id m_text there is not on the watch.
      NoMap,
    };
    enum class Button : uint8_t
    {
      Search,
      Accept,
      Build,
      Remove,
      // Of the first point: m_otherStart, back here, and Remove.
      OfStart,
      // No way or no map from the user, all else is there: the route starts at the first point instead.
      FromFirstPoint,
      // While the position is waited for: the route is made from the first point after all.
      BuildFromFirstPoint,
    };
    // Where the route could start instead.
    enum class OtherStart : uint8_t
    {
      None,
      User,
      FirstPoint,
    };

    Title m_title = Title::Point;
    Details m_details = Details::TapMap;
    Button m_button = Button::Search;
    // Of the button; of "back here" of OfStart.
    bool m_isEnabled = true;
    // Of OfStart.
    OtherStart m_otherStart = OtherStart::None;
    bool m_canGoBack = false;
    // Before m_text: "from me". Not while their position is not known: the length is without the way from there.
    bool m_isFromUser = false;
    // In its place: the position is waited for (IsWaiting).
    bool m_isLocating = false;
    std::string m_letter;
    // Of the whole route, "≈" while a leg is only a straight line.
    std::string m_length;
    std::string m_text;
  };
  Card GetCard() const;

private:
  struct Pin
  {
    // Of the point, m_points.size() of a new one.
    size_t m_index = 0;
    Point m_point;
  };

  struct KeptLeg
  {
    uint32_t m_id = 0;
    m2::PointD m_from;
    m2::PointD m_to;
    std::optional<Leg> m_leg;
  };

  struct Length
  {
    double m_meters = 0;
    bool m_isExact = true;
  };

  // What the legs go through.
  struct Way
  {
    std::vector<m2::PointD> m_points;
    // The index of the first point there: the user is before it when the route starts there.
    size_t m_first = 0;
  };

  // With the pin in its place.
  Way GetShownWay() const;
  Way GetAcceptedWay() const;
  Way MakeWay(std::vector<m2::PointD> && points) const;
  KeptLeg const & GetLeg(m2::PointD const & from, m2::PointD const & to) const;
  // Whether the leg from this point of the way to the next one is the pin's.
  bool IsOfPin(Way const & way, size_t from) const;
  Length GetLength(std::vector<m2::PointD> const & points) const;
  // The first shown leg between the points with this answer, by the index of its end in the way; only the pin's while
  // there is one.
  std::optional<size_t> FindLeg(Way const & way, LegResult result) const;
  // The answer of the leg from the user, if they are in the way.
  std::optional<Leg> const & GetUserLeg(Way const & way) const;
  // Kept are the legs shown and those to go back to.
  void UpdateLegs();

  std::vector<Point> m_points;
  std::optional<Pin> m_pin;
  std::optional<size_t> m_chosen;
  // Where the way from the user begins.
  std::optional<m2::PointD> m_user;
  bool m_canLocate = false;
  bool m_startsAtUser = true;
  // The route waited for is a round one.
  std::optional<bool> m_awaitedRound;
  // The route made last starts at the first point only for want of a position (MakeRoute).
  bool m_isMadeWithoutUser = false;
  std::vector<KeptLeg> m_legs;
  uint32_t m_lastId = 0;
};

// Looks for a leg by the ways of travel, straight without one, as the ruler. Takes up to seconds: off the UI thread, as
// the builder's own calls. None when cancelled.
std::optional<RouteDraft::Leg> FindDraftLeg(RouteBuilder & builder, std::optional<routing::VehicleType> type,
                                            m2::PointD const & from, m2::PointD const & to);

std::string DebugPrint(RouteDraft::Cross cross);
std::string DebugPrint(RouteDraft::LegResult result);
std::string DebugPrint(RouteDraft::Card::Title title);
std::string DebugPrint(RouteDraft::Card::Details details);
std::string DebugPrint(RouteDraft::Card::Button button);
std::string DebugPrint(RouteDraft::Card::OtherStart start);
std::string DebugPrint(RouteDraft::Card const & card);
}  // namespace wearable
