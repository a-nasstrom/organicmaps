#include "testing/testing.hpp"

#include "wearable/route_builder.hpp"
#include "wearable/route_draft.hpp"
#include "wearable/wearable_framework.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"
#include "base/string_utils.hpp"

#include <cstdlib>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace route_draft_tests
{
using namespace wearable;
using Points = std::vector<m2::PointD>;

double constexpr kRadius = 1e-4;

// About 110 m apart to the east.
m2::PointD At(int east, int north = 0)
{
  return mercator::FromLatLon(north * 0.001, east * 0.001);
}

RouteDraft::Point Place(int east, int north = 0)
{
  return {At(east, north), "P" + std::to_string(east)};
}

RouteDraft::Leg Found(double meters, Points line)
{
  return {RouteDraft::LegResult::Found, meters, std::move(line), {}, {}};
}

void Tap(RouteDraft & draft, int east, int north = 0)
{
  draft.Tap(At(east, north), kRadius, Place(east, north));
}

// Straight, 100 m for each step.
void FindLegs(RouteDraft & draft)
{
  while (auto const leg = draft.GetLegToFind())
  {
    double const steps = mercator::DistanceOnEarth(leg->m_from, leg->m_to) / mercator::DistanceOnEarth(At(0), At(1));
    TEST(draft.SetLeg(leg->m_id, Found(100 * steps, {leg->m_from, leg->m_to})), ());
  }
}

RouteDraft Make(int count)
{
  RouteDraft draft(Place(0));
  for (int i = 1; i < count; ++i)
  {
    Tap(draft, i);
    draft.Accept();
  }
  FindLegs(draft);
  return draft;
}

// The card, with plain spaces before the units.
std::string Tell(RouteDraft const & draft)
{
  auto text = DebugPrint(draft.GetCard());
  while (strings::ReplaceFirst(text, platform::kNarrowNonBreakingSpace, " "))
    ;
  return text;
}

std::string Letters(RouteDraft const & draft)
{
  std::string letters;
  for (auto const & mark : draft.GetMarks())
    letters += mark.m_letter + (mark.m_isChosen ? "!" : "");
  if (auto const pin = draft.GetPin())
    letters += "?" + pin->m_letter;
  return letters;
}

Points GetPlaces(RouteDraft const & draft, bool isRound = false)
{
  Points places;
  for (auto const & point : draft.GetRoute(isRound))
    places.push_back(point.m_point);
  return places;
}

// The table of docs/WEARABLES_FEATURES.md, row by row.
UNIT_TEST(RouteDraft_CardSteps)
{
  RouteDraft draft(Place(0));
  TEST_EQUAL(Tell(draft), "Point B | TapMap | Search", ());
  TEST_EQUAL(Letters(draft), "A", ());
  TEST(!draft.GetLegToFind(), ());

  // Put: usable at once, the length straight until the way is found.
  Tap(draft, 1);
  TEST_EQUAL(Letters(draft), "A?B", ());
  TEST_EQUAL(Tell(draft), "≈ 110 m | B • ≈ +110 m | Accept", ());
  FindLegs(draft);
  TEST_EQUAL(Tell(draft), "100 m | B • +100 m | Accept", ());
  // Another tap moves it.
  Tap(draft, 3);
  TEST_EQUAL(Letters(draft), "A?B", ());
  FindLegs(draft);
  TEST_EQUAL(Tell(draft), "300 m | B • +300 m | Accept", ());
  draft.Accept();
  TEST_EQUAL(Letters(draft), "AB", ());
  TEST_EQUAL(Tell(draft), "300 m | A–B | Build", ());

  Tap(draft, 5);
  FindLegs(draft);
  TEST_EQUAL(Tell(draft), "500 m | C • +200 m | Accept", ());
  draft.Accept();
  TEST_EQUAL(Tell(draft), "500 m | A–C | Build", ());

  // Tapped points; the first one has two things to do.
  Tap(draft, 3);
  TEST_EQUAL(Letters(draft), "AB!C", ());
  TEST_EQUAL(Tell(draft), "Point B | TapMap | Remove", ());
  Tap(draft, 0);
  TEST_EQUAL(Letters(draft), "A!BC", ());
  TEST_EQUAL(Tell(draft), "Point A | TapMap | OfStart Back", ());
  // Tapped again it is let go.
  Tap(draft, 0);
  TEST_EQUAL(Letters(draft), "ABC", ());
  // Alone there is nowhere to go back from.
  RouteDraft alone(Place(0));
  Tap(alone, 0);
  TEST_EQUAL(Tell(alone), "Point A | TapMap | Remove", ());
  Tap(alone, 4);
  TEST_EQUAL(Tell(alone), "Point A | TapMap | Accept", ());
}

// Which point a tap means: the nearest one in reach of the finger, before what lies on the map there.
UNIT_TEST(RouteDraft_TapOnAPoint)
{
  auto draft = Make(3);
  double const near = At(1).x - At(0).x;
  draft.Tap(At(1) + m2::PointD(0.4 * near, 0), 0.7 * near, {At(9), "Object"});
  TEST_EQUAL(Letters(draft), "AB!C", ());
  draft.Back();
  draft.Tap(At(1) + m2::PointD(0.4 * near, 0), 0.3 * near, {At(9), "Object"});
  TEST_EQUAL(Letters(draft), "ABC?D", ());
  TEST_EQUAL(draft.GetPin()->m_point, At(9), ("The object under the finger"));
  // While there is a pin a tap on a point moves the pin onto it: a way there and back.
  Tap(draft, 0);
  TEST_EQUAL(Letters(draft), "ABC?D", ());
  TEST_EQUAL(draft.GetPin()->m_point, At(0), ());
  draft.Accept();
  TEST_EQUAL(GetPlaces(draft), (Points{At(0), At(1), At(2), At(0)}), ());
}

UNIT_TEST(RouteDraft_Cross)
{
  using enum RouteDraft::Cross;
  RouteDraft draft(Place(0));
  TEST_EQUAL(draft.GetCross(), End, ());
  Tap(draft, 1);
  TEST_EQUAL(draft.GetCross(), Back, ());
  draft.Back();
  TEST_EQUAL(Letters(draft), "A", ());
  TEST_EQUAL(draft.GetCross(), End, ());

  draft = Make(2);
  TEST_EQUAL(draft.GetCross(), Ask, ("Two points are work done"));
  Tap(draft, 1);
  TEST_EQUAL(draft.GetCross(), Back, ());
  draft.Back();
  TEST_EQUAL(Letters(draft), "AB", ());
  TEST_EQUAL(draft.GetCross(), Ask, ());
}

UNIT_TEST(RouteDraft_Remove)
{
  // At the start, in the middle, at the end: the letters close up.
  std::vector<std::pair<int, Points>> const cases = {
      {0, {At(1), At(2), At(3)}}, {1, {At(0), At(2), At(3)}}, {3, {At(0), At(1), At(2)}}};
  for (auto const & [index, left] : cases)
  {
    auto draft = Make(4);
    Tap(draft, index);
    draft.Remove();
    TEST_EQUAL(Letters(draft), "ABC", (index));
    TEST_EQUAL(GetPlaces(draft), left, (index));
    // Only the leg over the one removed in the middle is new.
    auto const leg = draft.GetLegToFind();
    TEST_EQUAL(leg.has_value(), index == 1, (index));
    if (leg)
      TEST(leg->m_from == At(0) && leg->m_to == At(2), ());
  }

  auto draft = Make(3);
  for (std::string const letters : {"AB", "A", ""})
  {
    draft.Tap(draft.GetMarks().front().m_point, kRadius, Place(9));
    draft.Remove();
    TEST_EQUAL(Letters(draft), letters, ());
  }
  TEST(draft.IsEmpty(), ());
  // Nothing chosen, nothing removed.
  draft = Make(2);
  draft.Remove();
  TEST_EQUAL(Letters(draft), "AB", ());
}

UNIT_TEST(RouteDraft_MoveAndPutBack)
{
  auto draft = Make(3);
  Tap(draft, 1);
  Tap(draft, 1, 1);
  // The same letter, both its legs looked for and dashed.
  TEST_EQUAL(Letters(draft), "AC?B", ());
  TEST_EQUAL(draft.GetLines().size(), 2, ("From A to the pin, on to C"));
  TEST(draft.GetLines().front().m_isDashed, ());
  FindLegs(draft);
  TEST_EQUAL(Tell(draft), "280 m | B • +83 m | Accept", ());
  draft.Back();
  TEST_EQUAL(GetPlaces(draft), (Points{At(0), At(1), At(2)}), ());
  TEST(!draft.GetLegToFind(), ("The legs of its place were kept"));
  TEST_EQUAL(Tell(draft), "200 m | A–C | Build", ());

  // A shorter way after the move.
  draft = Make(3);
  Tap(draft, 2);
  Tap(draft, 1, 0);
  // The tap fell on B: with a chosen point another one is chosen instead.
  TEST_EQUAL(Letters(draft), "AB!C", ());
  Tap(draft, 2);
  draft.Put({At(1) + (At(2) - At(1)) * 0.5, ""});
  FindLegs(draft);
  TEST_EQUAL(Tell(draft), "150 m | C • −50 m | Accept", ());
  draft.Accept();
  TEST_EQUAL(Letters(draft), "ABC", ());
  TEST_EQUAL(Tell(draft), "150 m | A–C | Build", ());
}

// Asked for once each, the pin's first; an answer that comes after its point moved on is dropped.
UNIT_TEST(RouteDraft_LegsToFind)
{
  RouteDraft draft(Place(0));
  Tap(draft, 1);
  draft.Accept();
  Tap(draft, 3);
  auto const ofPin = draft.GetLegToFind();
  TEST(ofPin && ofPin->m_from == At(1) && ofPin->m_to == At(3), ());
  Tap(draft, 2);
  TEST(!draft.IsAwaited(ofPin->m_id), ());
  TEST(!draft.SetLeg(ofPin->m_id, Found(1, {At(1), At(3)})), ());
  auto const moved = draft.GetLegToFind();
  TEST(moved && moved->m_to == At(2), ());
  TEST(draft.IsAwaited(moved->m_id), ());
  TEST(draft.SetLeg(moved->m_id, Found(150, {At(1), At(2)})), ());
  TEST(!draft.SetLeg(moved->m_id, Found(1, {At(1), At(2)})), ("Once"));

  // One leg still missing.
  TEST_EQUAL(Tell(draft), "≈ 260 m | C • +150 m | Accept", ());
  draft.Accept();
  TEST_EQUAL(Tell(draft), "≈ 260 m | A–C | Build", ());
  auto const first = draft.GetLegToFind();
  TEST(first && first->m_from == At(0) && first->m_to == At(1), ());
  TEST(draft.SetLeg(first->m_id, Found(120, {At(0), At(1)})), ());
  TEST_EQUAL(Tell(draft), "270 m | A–C | Build", ());
  TEST(!draft.GetLegToFind(), ());

  // By another way of travel all of them again.
  draft.ForgetLegs();
  TEST(!draft.SetLeg(first->m_id, Found(1, {At(0), At(1)})), ());
  FindLegs(draft);
  TEST_EQUAL(Tell(draft), "200 m | A–C | Build", ());
}

UNIT_TEST(RouteDraft_NoWayAndNoMap)
{
  auto draft = Make(2);
  Tap(draft, 2);
  TEST(draft.SetLeg(draft.GetLegToFind()->m_id, {RouteDraft::LegResult::NoWay}), ());
  TEST_EQUAL(Tell(draft), "≈ 210 m | NoWay C | Accept off", ());
  TEST_EQUAL(draft.GetLines().size(), 1, ("No line where there is no way"));
  // Elsewhere there is one.
  Tap(draft, 3);
  FindLegs(draft);
  TEST_EQUAL(Tell(draft), "300 m | C • +200 m | Accept", ());

  Tap(draft, 4);
  TEST(draft.SetLeg(draft.GetLegToFind()->m_id, {RouteDraft::LegResult::NoMap, 0, {}, {}, "Slovenia_West"}), ());
  TEST_EQUAL(Tell(draft), "≈ 430 m | NoMap C Slovenia_West | Accept", ());
  TEST(draft.GetLines().front().m_isDashed, ("Straight to it"));
  draft.Accept();
  TEST_EQUAL(Tell(draft), "≈ 430 m | A–C | Build", ("Its overview tells the maps"));

  // The way of the whole route tells what is not known here.
  Tap(draft, 5);
  TEST(draft.SetLeg(draft.GetLegToFind()->m_id, {RouteDraft::LegResult::Failed}), ());
  TEST_EQUAL(Tell(draft), "≈ 550 m | D • ≈ +110 m | Accept", ());

  // Without a point between them two others may have no way: nothing to build, but the points to change.
  draft = Make(3);
  Tap(draft, 1);
  draft.Remove();
  TEST(draft.SetLeg(draft.GetLegToFind()->m_id, {RouteDraft::LegResult::NoWay}), ());
  TEST_EQUAL(Tell(draft), "≈ 220 m | NoWay B | Build off", ());
  Tap(draft, 0);
  TEST_EQUAL(Tell(draft), "Point A | TapMap | OfStart Back off", ());
  // The pin's own legs count while there is one.
  Tap(draft, 0, 1);
  FindLegs(draft);
  TEST(draft.GetCard().m_isEnabled, ());
}

UNIT_TEST(RouteDraft_AToZ)
{
  auto draft = Make(26);
  TEST_EQUAL(Letters(draft), "ABCDEFGHIJKLMNOPQRSTUVWXYZ", ());
  TEST_EQUAL(draft.GetCard().m_text, "A–Z", ());
  TEST(!draft.CanPut(), ());
  Tap(draft, 30);
  TEST(!draft.GetPin(), ());
  TEST_EQUAL(draft.GetRoute(true /* isRound */).size(), 27, ());
  // One of them still moves, and with one less there is room.
  Tap(draft, 25);
  TEST(draft.CanPut(), ());
  Tap(draft, 30);
  TEST_EQUAL(draft.GetPin()->m_letter, "Z", ());
  draft.Back();
  Tap(draft, 3);
  draft.Remove();
  Tap(draft, 30);
  TEST_EQUAL(draft.GetPin()->m_letter, "Z", ());
}

UNIT_TEST(RouteDraft_Route)
{
  auto draft = Make(3);
  TEST_EQUAL(GetPlaces(draft), (Points{At(0), At(1), At(2)}), ());
  TEST_EQUAL(GetPlaces(draft, true /* isRound */), (Points{At(0), At(1), At(2), At(0)}), ());
  TEST_EQUAL(draft.GetRoute(false)[1].m_name, "P1", ());
  // The pin is not of the route until accepted.
  Tap(draft, 5);
  TEST_EQUAL(GetPlaces(draft).size(), 3, ());
}

// Back from the overview.
UNIT_TEST(RouteDraft_SetRoute)
{
  // As the platforms give the points back.
  auto const place = [](int east)
  {
    auto place = Place(east);
    place.m_point += m2::PointD(1e-10, -1e-10);
    return place;
  };
  auto const make = [](bool startsAtUser = true)
  {
    auto draft = Make(3);
    draft.SetUser(At(0, 5));
    draft.SetStartsAtUser(startsAtUser);
    FindLegs(draft);
    return draft;
  };
  auto const from = [](std::optional<RouteDraft::LegToFind> const & leg) { return leg ? leg->m_from : m2::PointD(); };

  {
    // As it was, round or not: the point chosen stays so too.
    auto draft = make();
    Tap(draft, 0);
    draft.SetRoute({{}, {place(0), place(1)}, place(2)});
    TEST_EQUAL(Letters(draft), "A!BC", ());
    draft.SetRoute({{}, {place(0), place(1), place(2)}, place(0)});
    TEST_EQUAL(Letters(draft), "A!BC", ());
    TEST(!draft.GetLegToFind(), ());
  }
  {
    // One more: only its leg is looked for.
    auto draft = make();
    draft.SetRoute({{}, {place(0), place(1), place(2)}, place(4)});
    TEST_EQUAL(GetPlaces(draft), (Points{At(0), At(1), At(2), place(4).m_point}), ());
    TEST_EQUAL(from(draft.GetLegToFind()), At(2), ());
    FindLegs(draft);
    TEST_EQUAL(Tell(draft), "900 m | from me • A–D | Build", ());
    TEST(draft.StartsAtUser(), ());
  }
  {
    // One less.
    auto draft = make();
    draft.SetRoute({{}, {place(0)}, place(2)});
    TEST_EQUAL(GetPlaces(draft), (Points{At(0), At(2)}), ());
    TEST_EQUAL(from(draft.GetLegToFind()), At(0), ());
    draft.SetRoute({{}, {place(0)}, {}});
    TEST_EQUAL(GetPlaces(draft), (Points{At(0)}), ("Without its finish"));
    draft.SetRoute({});
    TEST(draft.IsEmpty(), ());
  }
  {
    // To the user's place: a point there.
    auto draft = make();
    draft.SetRoute({{}, {place(0), place(1), place(2)}, RouteDraft::Point{At(0, 5), "me"}});
    TEST_EQUAL(GetPlaces(draft), (Points{At(0), At(1), At(2), At(0, 5)}), ());
  }
  {
    // The start changed there, both ways.
    auto draft = make();
    draft.SetRoute({place(0), {place(1)}, place(2)});
    TEST(!draft.StartsAtUser(), ());
    TEST_EQUAL(GetPlaces(draft), (Points{At(0), At(1), At(2)}), ());
    TEST(!draft.GetLegToFind(), ());
    draft.SetRoute({{}, {place(1)}, place(2)});
    TEST(draft.StartsAtUser(), ());
    TEST_EQUAL(GetPlaces(draft), (Points{At(1), At(2)}), ());
  }
  {
    // Without the location access the start is the first point; the user's choice is still what it was.
    auto draft = make();
    draft.SetCanLocate(false);
    draft.SetRoute({place(0), {place(1), place(2)}, place(6)});
    TEST(!draft.StartsAtUser(), ());
    draft.SetCanLocate(true);
    TEST(draft.StartsAtUser(), ());
  }
}

// A way there and back is one line, solid where any leg of it is.
UNIT_TEST(RouteDraft_NoLineOverALine)
{
  RouteDraft draft(Place(0));
  auto const answer = [&draft](Points const & line)
  { TEST(draft.SetLeg(draft.GetLegToFind()->m_id, Found(100, Points(line))), ()); };
  Tap(draft, 3);
  answer({At(0), At(1), At(2), At(3)});
  auto lines = draft.GetLines();
  TEST_EQUAL(lines.size(), 1, ());
  TEST(lines[0].m_isDashed, ());
  draft.Accept();
  lines = draft.GetLines();
  TEST_EQUAL(lines.size(), 1, ());
  TEST(!lines[0].m_isDashed, ());

  // Back to the second and aside: only what is new is dashed.
  Tap(draft, 1, 1);
  answer({At(3), At(2), At(1), At(1, 1)});
  lines = draft.GetLines();
  TEST_EQUAL(lines.size(), 2, ());
  TEST(lines[0].m_isDashed && lines[0].m_points == (Points{At(1), At(1, 1)}), (lines[0].m_points));
  TEST(!lines[1].m_isDashed && lines[1].m_points == (Points{At(0), At(1), At(2), At(3)}), ());
  TEST_GREATER(draft.GetOutline().size(), 6, ());

  // Over the ground dashed, in its place along the way.
  RouteDraft ground(Place(0));
  Tap(ground, 3);
  auto leg = Found(100, {At(0), At(1), At(2), At(3)});
  leg.m_ground = {1};
  TEST(ground.SetLeg(ground.GetLegToFind()->m_id, std::move(leg)), ());
  ground.Accept();
  lines = ground.GetLines();
  TEST_EQUAL(lines.size(), 3, ());
  TEST(lines[0].m_isDashed && lines[0].m_points == (Points{At(1), At(2)}), ());
  TEST(!lines[1].m_isDashed && lines[1].m_points == (Points{At(0), At(1)}), ());
  TEST(!lines[2].m_isDashed && lines[2].m_points == (Points{At(2), At(3)}), ());
}

// Two points at one place are allowed: a leg of no length.
UNIT_TEST(RouteDraft_PointsAtOnePlace)
{
  auto draft = Make(2);
  Tap(draft, 5);
  Tap(draft, 1);
  FindLegs(draft);
  draft.Accept();
  TEST_EQUAL(Letters(draft), "ABC", ());
  TEST_EQUAL(draft.GetLines().size(), 1, ());
  TEST(draft.GetCard().m_isEnabled, ());
}

// The owner's case: from where the user is, not from the first point.
UNIT_TEST(RouteDraft_FromTheUser)
{
  RouteDraft draft(Place(0));
  TEST(draft.SetUser(At(-2)), ());
  TEST(draft.StartsAtUser(), ());
  // The way to the first point is there with it alone.
  auto const first = draft.GetLegToFind();
  TEST(first && first->m_from == At(-2) && first->m_to == At(0), ());
  TEST_EQUAL(Tell(draft), "Point B | TapMap | Search", ());
  TEST_EQUAL(Letters(draft), "A", ("The user is no point of it"));
  FindLegs(draft);
  TEST_EQUAL(draft.GetLines().size(), 1, ());
  TEST(!draft.GetLines().front().m_isDashed, ());

  Tap(draft, 1);
  FindLegs(draft);
  TEST_EQUAL(Letters(draft), "A?B", ());
  TEST_EQUAL(Tell(draft), "300 m | B • +100 m | Accept", ());
  auto lines = draft.GetLines();
  TEST_EQUAL(lines.size(), 2, ());
  TEST(lines[0].m_isDashed && lines[0].m_points == (Points{At(0), At(1)}), ("Only the pin's"));
  draft.Accept();
  TEST_EQUAL(Tell(draft), "300 m | from me • A–B | Build", ());
  // The route's own points, for the way built from the position as it is then.
  TEST_EQUAL(GetPlaces(draft), (Points{At(0), At(1)}), ());
  TEST_EQUAL(GetPlaces(draft, true /* isRound */), (Points{At(0), At(1), At(0)}), ());
  TEST_EQUAL(draft.GetOutline().front(), At(-2), ());

  // The first point moved: both its legs.
  Tap(draft, 0);
  Tap(draft, 0, 1);
  TEST(draft.GetLines()[0].m_isDashed && draft.GetLines()[1].m_isDashed, ());
  FindLegs(draft);
  TEST_EQUAL(Tell(draft), "370 m | A • +65 m | Accept", ());
  draft.Back();
  // Removed: the way goes to the one that is the first now.
  Tap(draft, 0);
  draft.Remove();
  TEST_EQUAL(Letters(draft), "A", ());
  auto const next = draft.GetLegToFind();
  TEST(next && next->m_from == At(-2) && next->m_to == At(1), ());
  FindLegs(draft);
  // Alone it moves too, with its way.
  Tap(draft, 1);
  Tap(draft, 2);
  FindLegs(draft);
  TEST_EQUAL(Tell(draft), "400 m | A • +100 m | Accept", ());
}

// From the first point: without the location access or by its buttons.
UNIT_TEST(RouteDraft_FromTheFirstPoint)
{
  auto draft = Make(2);
  TEST(!draft.StartsAtUser(), ());
  TEST_EQUAL(Tell(draft), "100 m | A–B | Build", ());
  Tap(draft, 0);
  TEST_EQUAL(Tell(draft), "Point A | TapMap | OfStart Back", ("No position to start from"));
  Tap(draft, 0);
  // The access is there, the position comes later.
  draft.SetCanLocate(true);
  TEST(draft.StartsAtUser(), ());
  TEST_EQUAL(Tell(draft), "100 m | A–B | Build", ());
  TEST(!draft.GetLegToFind(), ());
  TEST(draft.SetUser(At(-2)), ());
  FindLegs(draft);
  TEST_EQUAL(Tell(draft), "300 m | from me • A–B | Build", ());

  // By its button, kept while the user moves and the points change.
  Tap(draft, 0);
  TEST_EQUAL(Tell(draft), "Point A | TapMap | OfStart FirstPoint Back", ());
  draft.SetStartsAtUser(false);
  TEST_EQUAL(Tell(draft), "100 m | A–B | Build", ("The point is let go"));
  draft.SetUser(At(-4));
  TEST_EQUAL(Tell(draft), "100 m | A–B | Build", ());
  TEST(!draft.GetLegToFind(), ());
  Tap(draft, 0);
  TEST_EQUAL(Tell(draft), "Point A | TapMap | OfStart User Back", ());
  draft.Remove();
  TEST(!draft.StartsAtUser(), ());
  Tap(draft, 1);
  TEST_EQUAL(Tell(draft), "Point A | TapMap | OfStart User", ("Alone there is nowhere to go back from"));
  draft.SetStartsAtUser(true);
  TEST(draft.StartsAtUser(), ());

  // However far the user is.
  FindLegs(draft);
  draft.SetUser(At(-1000));
  TEST(draft.StartsAtUser(), ());
  TEST(draft.GetLegToFind(), ());

  // The access is taken back.
  draft.SetCanLocate(false);
  TEST(!draft.StartsAtUser(), ());
  TEST(!draft.GetLegToFind(), ());
  Tap(draft, 1);
  TEST_EQUAL(Tell(draft), "Point A | TapMap | Remove", ());
  Tap(draft, 1);
  draft.SetCanLocate(true);
  TEST(draft.StartsAtUser() && !draft.GetLegToFind(), ("The old position is not theirs any more"));
}

UNIT_TEST(RouteDraft_UserMoves)
{
  auto draft = Make(2);
  draft.SetUser(At(-2));
  FindLegs(draft);
  // About 56 m.
  auto const near = At(-2) + (At(-3) - At(-2)) * 0.5;
  TEST(!draft.SetUser(near), ());
  TEST(!draft.GetLegToFind(), ());
  TEST(draft.SetUser(At(-3)), ());
  auto const leg = draft.GetLegToFind();
  TEST(leg && leg->m_from == At(-3) && leg->m_to == At(0), ("Only the first one"));
  // In motion the way is found once, then again from where they are.
  TEST(!draft.SetUser(At(-4)), ());
  TEST(draft.IsAwaited(leg->m_id), ());
  FindLegs(draft);
  TEST_EQUAL(Tell(draft), "400 m | from me • A–B | Build", ());
  TEST(draft.SetUser(At(-4)), ());
  FindLegs(draft);
  TEST_EQUAL(Tell(draft), "500 m | from me • A–B | Build", ());
}

// The route can start at the first point instead: by the card's button at once.
UNIT_TEST(RouteDraft_NoWayFromTheUser)
{
  RouteDraft draft(Place(0));
  draft.SetUser(At(-2));
  TEST(draft.SetLeg(draft.GetLegToFind()->m_id, {RouteDraft::LegResult::NoWay}), ());
  TEST_EQUAL(Tell(draft), "Point B | TapMap | Search", ());
  Tap(draft, 1);
  FindLegs(draft);
  TEST_EQUAL(Tell(draft), "≈ 320 m | B • +100 m | Accept", ());
  draft.Accept();
  TEST_EQUAL(Tell(draft), "≈ 320 m | NoWay A | FromFirstPoint", ());
  Tap(draft, 0);
  TEST_EQUAL(Tell(draft), "Point A | TapMap | OfStart FirstPoint Back off", ());
  // Moved to where there is no way either: it can be accepted all the same.
  Tap(draft, 0, 1);
  auto const moved = draft.GetLegToFind();
  TEST(moved && moved->m_from == At(-2), ());
  TEST(draft.SetLeg(moved->m_id, {RouteDraft::LegResult::NoWay}), ());
  FindLegs(draft);
  TEST_EQUAL(DebugPrint(draft.GetCard().m_details), "NoWay", ());
  TEST(draft.GetCard().m_isEnabled, ());
  draft.Back();
  draft.SetStartsAtUser(false);
  TEST_EQUAL(Tell(draft), "100 m | A–B | Build", ());

  // Another leg without a way: nothing helps but its points.
  draft.SetStartsAtUser(true);
  draft.ForgetLegs();
  while (auto const leg = draft.GetLegToFind())
    TEST(draft.SetLeg(leg->m_id, {RouteDraft::LegResult::NoWay}), ());
  TEST_EQUAL(Tell(draft), "≈ 330 m | NoWay B | Build off", ());

  // No map of the user's own place; with more of them missing the overview offers all.
  draft.ForgetLegs();
  RouteDraft::Leg const noMap{RouteDraft::LegResult::NoMap, 0, {}, {}, "Slovenia_West"};
  TEST(draft.SetLeg(draft.GetLegToFind()->m_id, RouteDraft::Leg(noMap)), ());
  TEST_EQUAL(Tell(draft), "≈ 330 m | NoMap A Slovenia_West | FromFirstPoint", ());
  TEST(draft.SetLeg(draft.GetLegToFind()->m_id, RouteDraft::Leg(noMap)), ());
  TEST_EQUAL(Tell(draft), "≈ 330 m | from me • A–B | Build", ());
}

// The start, "user" for the user, the stops and the finish, by their names.
std::string Tell(RoutePoints const & route)
{
  std::string text = route.m_start ? route.m_start->m_name : "user";
  for (auto const & stop : route.m_stops)
    text += " " + stop.m_name;
  return text + " > " + route.m_finish->m_name;
}

// The start is asked for only when it is at the user and their position is not known.
UNIT_TEST(RouteDraft_AsksForStart)
{
  auto draft = Make(3);
  TEST(!draft.AsksForStart(), ("Without the location access"));
  TEST_EQUAL(Tell(draft.MakeRoute(false, false)), "P0 P1 > P2", ());
  draft.SetCanLocate(true);
  TEST(draft.AsksForStart(), ());
  // Not answered: nothing changes, also with the first point tapped for "back here".
  Tap(draft, 0);
  TEST(draft.AsksForStart(), ());
  TEST_EQUAL(Tell(draft), "Point A | TapMap | OfStart FirstPoint Back", ());
  draft.SetStartsAtUser(false);
  TEST(!draft.AsksForStart(), ("The user's own choice"));
  draft.SetStartsAtUser(true);
  TEST(draft.AsksForStart(), ());
  draft.SetUser(At(-2));
  TEST(!draft.AsksForStart(), ());
  TEST_EQUAL(Tell(draft.MakeRoute(false, false)), "user P0 P1 > P2", ());
  draft.SetCanLocate(false);
  TEST(!draft.AsksForStart(), ());
}

UNIT_TEST(RouteDraft_WaitsForTheUser)
{
  for (bool const isRound : {false, true})
  {
    auto draft = Make(3);
    draft.SetCanLocate(true);
    auto const wait = [&]
    {
      // Of "back here" the first point is tapped.
      if (isRound)
        Tap(draft, 0);
      draft.WaitForUser(isRound);
      TEST(draft.IsWaiting(), ());
      TEST_EQUAL(draft.IsRoundAwaited(), isRound, ());
      TEST_EQUAL(Tell(draft), "200 m | locating • A–C | BuildFromFirstPoint", ("The points as they are"));
      TEST_EQUAL(Letters(draft), "ABC", ());
      TEST_EQUAL(draft.GetLines().size(), 2, ());
      TEST_EQUAL(draft.GetCross(), RouteDraft::Cross::Back, ());
      TEST(!draft.TakeAwaited(), ("No position yet"));
    };
    auto const isOver = [&](char const * how)
    {
      TEST(!draft.IsWaiting() && !draft.TakeAwaited(), (how));
      TEST(draft.AsksForStart(), (how));
    };

    // The cross ends only the wait, the next one is the points'.
    wait();
    draft.Back();
    isOver("The cross");
    TEST_EQUAL(Tell(draft), "200 m | A–C | Build", ());
    TEST_EQUAL(Letters(draft), "ABC", ());
    TEST_EQUAL(draft.GetCross(), RouteDraft::Cross::Ask, ());

    // A tap on the map puts the next point, one on a point chooses it, as without the wait.
    wait();
    Tap(draft, 3);
    isOver("A tap");
    TEST_EQUAL(Letters(draft), "ABC?D", ());
    draft.Back();
    wait();
    Tap(draft, 1);
    isOver("A tap on a point");
    TEST_EQUAL(Letters(draft), "AB!C", ());
    Tap(draft, 1);
    wait();
    draft.Put(Place(4));
    isOver("Put");
    draft.Back();
    wait();
    draft.StopWaiting();
    isOver("The platform");

    // From the first point after all, for this route only: back from it the points start at the user.
    wait();
    auto const made = draft.MakeRoute(isRound, true /* isFromFirstPoint */);
    TEST_EQUAL(Tell(made), isRound ? "P0 P1 P2 > P0" : "P0 P1 > P2", ());
    isOver("Made");
    draft.SetRoute(made);
    TEST_EQUAL(Tell(draft), "200 m | A–C | Build", ());
    TEST(draft.AsksForStart(), ());

    // The position: told once, the route goes from there.
    wait();
    draft.SetUser(At(-2));
    TEST(draft.IsWaiting(), ("Until it is taken"));
    TEST(draft.GetCard().m_isFromUser && !draft.GetCard().m_isLocating, ());
    TEST_EQUAL(draft.TakeAwaited(), std::optional(isRound), ());
    TEST(!draft.TakeAwaited() && !draft.IsWaiting(), ());
    TEST_EQUAL(Tell(draft.MakeRoute(isRound, false)), isRound ? "user P0 P1 P2 > P0" : "user P0 P1 > P2", ());
  }
}

UNIT_TEST(RouteDraft_WaitIsOverWithoutHope)
{
  auto draft = Make(2);
  draft.SetCanLocate(true);
  draft.WaitForUser(false);
  draft.SetCanLocate(false);
  TEST(!draft.IsWaiting(), ("The access is taken back"));
  TEST_EQUAL(Tell(draft), "100 m | A–B | Build", ());

  // No way between the points: no position helps.
  draft.SetCanLocate(true);
  draft.ForgetLegs();
  draft.WaitForUser(false);
  TEST(draft.IsWaiting(), ());
  TEST(draft.SetLeg(draft.GetLegToFind()->m_id, {RouteDraft::LegResult::NoWay}), ());
  TEST(!draft.IsWaiting(), ());
  TEST_EQUAL(Tell(draft), "≈ 110 m | NoWay B | Build off", ());
}

// The route made from the first point for want of a position, changed in its overview.
UNIT_TEST(RouteDraft_BackFromARouteWithoutUser)
{
  auto draft = Make(3);
  draft.SetCanLocate(true);
  auto const make = [&draft] { return draft.MakeRoute(false, true /* isFromFirstPoint */); };
  // Turned round: the points so, still from the user.
  make();
  draft.SetRoute({Place(2), {Place(1)}, Place(0)});
  TEST(draft.StartsAtUser(), ());
  TEST_EQUAL(GetPlaces(draft), (Points{At(2), At(1), At(0)}), ());
  // Another place is the start by the user's choice.
  make();
  draft.SetRoute({Place(5), {Place(1)}, Place(0)});
  TEST(!draft.StartsAtUser(), ());
  TEST_EQUAL(GetPlaces(draft), (Points{At(5), At(1), At(0)}), ());
  // So is one of them when the position was known.
  draft.SetStartsAtUser(true);
  draft.MakeRoute(false, false);
  draft.SetRoute({Place(5), {Place(1)}, Place(0)});
  TEST(!draft.StartsAtUser(), ());
}

UNIT_TEST(RouteDraft_LegsRealMap)
{
  char const * path = std::getenv("OMIM_ROUTE_MAP");
  if (!path)
    return;
  WearableFramework framework({});
  TEST(framework.RegisterMap(path), ());
  RouteBuilder builder(framework.GetDataSource());
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  builder.SetCountries({name});

  using enum RouteDraft::LegResult;
  auto const walk = routing::VehicleType::Pedestrian;
  auto const a = mercator::FromLatLon(46.63929, 14.27238);
  auto const b = mercator::FromLatLon(46.63942, 14.26623);
  auto const leg = FindDraftLeg(builder, walk, a, b);
  TEST(leg && leg->m_result == Found, ());
  TEST_GREATER(leg->m_meters, mercator::DistanceOnEarth(a, b), ());
  TEST_GREATER(leg->m_line.size(), 2, ());
  // The legs together are the route.
  auto const c = mercator::FromLatLon(46.63959, 14.26174);
  std::shared_ptr<routing::Route> route;
  TEST_EQUAL(builder.Build(walk, {a, b, c}, route), routing::RouterResultCode::NoError, ());
  TEST_ALMOST_EQUAL_ABS(leg->m_meters + FindDraftLeg(builder, walk, b, c)->m_meters, route->GetTotalDistanceMeters(),
                        5.0, ());

  auto const straight = FindDraftLeg(builder, {}, a, b);
  TEST_ALMOST_EQUAL_ABS(straight->m_meters, mercator::DistanceOnEarth(a, b), 1e-6, ());
  TEST_EQUAL(straight->m_line, (Points{a, b}), ());
  TEST_EQUAL(FindDraftLeg(builder, walk, a, a)->m_meters, 0, ());

  // To Ljubljana.
  auto const far = FindDraftLeg(builder, walk, a, mercator::FromLatLon(46.0514, 14.5060));
  TEST(far && far->m_result == NoMap, ());
  TEST(far->m_mapId.starts_with("Slovenia"), (far->m_mapId));
}
}  // namespace route_draft_tests
