#include "testing/testing.hpp"

#include "wearable/route_ends.hpp"

#include "geometry/mercator.hpp"

#include <optional>
#include <string>
#include <vector>

namespace route_ends_tests
{
using namespace wearable;
using Rows = std::vector<EndRow>;
using enum EndChoice;

// About 110 m apart to the east; called by it.
RoutePoint Place(std::string name, double east)
{
  return {mercator::FromLatLon(0, east * 0.001), std::move(name)};
}

RoutePoint const kUser = Place("me", 0);
RoutePoint const kA = Place("A", 10);
RoutePoint const kB = Place("B", 20);
RoutePoint const kC = Place("C", 30);
RoutePoint const kNew = Place("new", 40);

std::string Set(RoutePoints const & route, RouteEnd end, EndChoice choice)
{
  return DebugPrint(SetRouteEnd(route, end, choice, kNew, kUser));
}

UNIT_TEST(RouteEnds_RowsOfTheStart)
{
  auto const rows = [](RoutePoints const & route, bool canLocate = true)
  { return GetEndRows(RouteEnd::Start, route, kUser, canLocate); };
  EndRow const onMap{OnMap}, search{Search}, marks{Marks};

  // From the user, with a stop to start from: "from A", and from a chosen start.
  TEST_EQUAL(rows({{}, {}, kC}), (Rows{{MyLocation, true}, onMap, search, marks}), ());
  TEST_EQUAL(rows({{}, {kA, kB}, kC}), (Rows{{MyLocation, true}, {OtherEnd, false, "A", "A"}, onMap, search, marks}),
             ());
  TEST_EQUAL(rows({kA, {kB}, kC}), (Rows{{MyLocation}, {OtherEnd, false, "B", "B"}, onMap, search, marks}), ());
  // The finish not chosen yet.
  TEST_EQUAL(rows({kA, {}, {}}), (Rows{{MyLocation}, onMap, search, marks}), ());
  TEST_EQUAL(rows({kA, {}, kC}, false /* canLocate */), (Rows{onMap, search, marks}), ());
  // Without a position yet only the start in use: another would make the route wait for one.
  TEST_EQUAL(GetEndRows(RouteEnd::Start, {kA, {}, kC}, {}, true), (Rows{onMap, search, marks}), ());
  TEST_EQUAL(GetEndRows(RouteEnd::Start, {{}, {}, kC}, {}, true), (Rows{{MyLocation, true}, onMap, search, marks}), ());
}

UNIT_TEST(RouteEnds_RowsOfTheFinish)
{
  EndRow const onMap{OnMap}, search{Search}, marks{Marks}, start{OtherEnd, false, "A", "A"};
  for (auto const end : {RouteEnd::Finish, RouteEnd::Next})
  {
    auto const rows = [end](RoutePoints const & route, std::optional<RoutePoint> const & user = kUser,
                            bool canLocate = true) { return GetEndRows(end, route, user, canLocate); };
    TEST_EQUAL(rows({{}, {}, kC}), (Rows{{MyLocation}, onMap, search, marks}), (end));
    TEST_EQUAL(rows({kA, {}, kC}), (Rows{{MyLocation}, start, onMap, search, marks}), (end));
    TEST_EQUAL(rows({kA, {}, {}}), (Rows{{MyLocation}, start, onMap, search, marks}), (end));
    // The place where the user is has to be known.
    TEST_EQUAL(rows({kA, {}, kC}, {}), (Rows{start, onMap, search, marks}), (end));
    TEST_EQUAL(rows({kA, {}, kC}, kUser, false /* canLocate */), (Rows{start, onMap, search, marks}), (end));
    // A round route has it already.
    TEST_EQUAL(rows({kA, {kB}, kA}), (Rows{{MyLocation}, onMap, search, marks}), (end));
  }
  // The finish is where the user is; once they went on it is not.
  TEST_EQUAL(GetEndRows(RouteEnd::Finish, {{}, {kA}, kUser}, kUser, true),
             (Rows{{MyLocation, true}, onMap, search, marks}), ());
  TEST_EQUAL(GetEndRows(RouteEnd::Finish, {{}, {kA}, kUser}, kB, true), (Rows{{MyLocation}, onMap, search, marks}), ());
  TEST_EQUAL(GetEndRows(RouteEnd::Next, {{}, {kA}, kUser}, kUser, true), (Rows{onMap, search, marks}), ());
}

UNIT_TEST(RouteEnds_RowsOfARoundTrip)
{
  EndRow const onMap{OnMap}, search{Search}, marks{Marks};
  auto const start = [](RoutePoints const & route, std::optional<RoutePoint> const & user, bool canLocate)
  { return GetEndRows(RouteEnd::LoopStart, route, user, canLocate); };
  // The position is asked for as the search begins: without one yet the user's place may be chosen too.
  for (auto const & user : {std::optional(kUser), std::optional<RoutePoint>()})
  {
    TEST_EQUAL(start({}, user, true), (Rows{{MyLocation, true}, onMap, search, marks}), ());
    TEST_EQUAL(start({kA, {}, {}}, user, true), (Rows{{MyLocation}, onMap, search, marks}), ());
    TEST_EQUAL(start({kA, {}, {}}, user, false), (Rows{onMap, search, marks}), ());
    TEST_EQUAL(GetEndRows(RouteEnd::LoopTowards, {kA, {}, {}}, user, true), (Rows{onMap, search, marks}), ());
  }
}

UNIT_TEST(RouteEnds_Start)
{
  RoutePoints const fromUser{{}, {kA, kB}, kC};
  TEST_EQUAL(Set(fromUser, RouteEnd::Start, MyLocation), "user > A > B > C", ());
  TEST_EQUAL(Set(fromUser, RouteEnd::Start, OtherEnd), "A > B > C", ("No stop any more"));
  for (auto const choice : {OnMap, Search, Marks})
    TEST_EQUAL(Set(fromUser, RouteEnd::Start, choice), "new > A > B > C", (choice));

  RoutePoints const fromA{kA, {kB}, kC};
  TEST_EQUAL(Set(fromA, RouteEnd::Start, MyLocation), "user > A > B > C", ("The old start is a stop"));
  TEST_EQUAL(Set({kA, {}, kB}, RouteEnd::Start, MyLocation), "user > A > B", ());
  TEST_EQUAL(Set(fromA, RouteEnd::Start, OtherEnd), "B > C", ());
  TEST_EQUAL(Set({kA, {}, {}}, RouteEnd::Start, OnMap), "new > ?", ());
  // All there is to go to.
  TEST_EQUAL(Set({kA, {}, {}}, RouteEnd::Start, MyLocation), "user > A", ());
  // The user stands at the old start: a stop of theirs all the same, the route goes with them.
  TEST_EQUAL(Set({kUser, {}, kC}, RouteEnd::Start, MyLocation), "user > me > C", ());
}

UNIT_TEST(RouteEnds_Finish)
{
  RoutePoints const fromA{kA, {kB}, kC};
  TEST_EQUAL(Set(fromA, RouteEnd::Finish, MyLocation), "A > B > C > me", ("The old finish is a stop"));
  TEST_EQUAL(Set(fromA, RouteEnd::Finish, OtherEnd), "A > B > C > A", ());
  TEST_EQUAL(Set({{}, {kA}, kB}, RouteEnd::Finish, MyLocation), "user > A > B > me", ());
  TEST_EQUAL(Set({kA, {}, {}}, RouteEnd::Finish, MyLocation), "A > me", ());
  TEST_EQUAL(Set(fromA, RouteEnd::Next, MyLocation), "A > B > C > me", ());
  TEST_EQUAL(Set(fromA, RouteEnd::Next, OtherEnd), "A > B > C > A", ());
  for (auto const choice : {OnMap, Search, Marks})
  {
    TEST_EQUAL(Set(fromA, RouteEnd::Finish, choice), "A > B > new", (choice));
    TEST_EQUAL(Set(fromA, RouteEnd::Next, choice), "A > B > C > new", (choice));
  }
}

// The start and the finish changed to the user's place or to the other end, one after another: no point is lost.
UNIT_TEST(RouteEnds_ThereAndBack)
{
  auto const set = [](RoutePoints const & route, RouteEnd end, EndChoice choice)
  { return SetRouteEnd(route, end, choice, {}, kUser); };

  RoutePoints const fromA{kA, {}, kB};
  auto const fromUser = set(fromA, RouteEnd::Start, MyLocation);
  TEST_EQUAL(DebugPrint(fromUser), "user > A > B", ());
  auto const again = set(fromUser, RouteEnd::Start, OtherEnd);
  TEST_EQUAL(DebugPrint(again), "A > B", ());
  TEST_EQUAL(DebugPrint(set(again, RouteEnd::Finish, OtherEnd)), "A > B > A", ());

  auto const round = set(fromUser, RouteEnd::Finish, MyLocation);
  TEST_EQUAL(DebugPrint(round), "user > A > B > me", ());
  TEST_EQUAL(DebugPrint(set(round, RouteEnd::Finish, MyLocation)), "user > A > B > me", ("Once more"));
  TEST_EQUAL(DebugPrint(set(round, RouteEnd::Start, OtherEnd)), "A > B > me", ());
}

UNIT_TEST(RouteEnds_NoEqualPointsInARow)
{
  auto const nearC = Place("near C", 30.2), nearB = Place("near B", 20.2);
  auto const set = [](RoutePoints const & route, RouteEnd end, EndChoice choice, RoutePoint const & picked,
                      RoutePoint const & user) { return DebugPrint(SetRouteEnd(route, end, choice, picked, user)); };
  RoutePoints const fromA{kA, {kB}, kC};
  TEST_EQUAL(set(fromA, RouteEnd::Finish, MyLocation, kNew, nearC), "A > B > near C", ());
  TEST_EQUAL(set(fromA, RouteEnd::Next, OnMap, nearC, kUser), "A > B > near C", ());
  TEST_EQUAL(set(fromA, RouteEnd::Finish, OnMap, nearB, kUser), "A > near B", ());
  TEST_EQUAL(set(fromA, RouteEnd::Start, OnMap, nearB, kUser), "near B > C", ());
}

UNIT_TEST(RouteEnds_Reversed)
{
  auto const tell = [](RoutePoints const & route, std::optional<RoutePoint> const & user = kUser)
  {
    auto const reversed = GetReversed(route, user);
    return reversed ? DebugPrint(*reversed) : "none";
  };
  // From the user.
  TEST_EQUAL(tell({{}, {kA}, kB}), "user > B > A", ());
  TEST_EQUAL(tell({{}, {kA, kB}, kC}), "user > C > B > A", ());
  TEST_EQUAL(tell({{}, {kA, kB}, kC}, {}), "user > C > B > A", ("The position not known"));
  TEST_EQUAL(tell(*GetReversed({{}, {kA, kB}, kC}, kUser)), "user > A > B > C", ("Twice"));
  // Back to the user.
  TEST_EQUAL(tell({{}, {kA, kB}, kUser}), "user > B > A > me", ());
  TEST_EQUAL(tell({{}, {kA, kB, kC}, Place("near", 0.2)}), "user > C > B > A > near", ());
  // Back to the first point.
  TEST_EQUAL(tell({{}, {kA, kB, kC}, kA}), "user > A > C > B > A", ());
  // Nothing to turn round.
  TEST_EQUAL(tell({{}, {}, kC}), "none", ());
  TEST_EQUAL(tell({{}, {kA}, kUser}), "none", ());
  TEST_EQUAL(tell({{}, {kA, kB}, kA}), "none", ());
  TEST_EQUAL(tell({kA, {}, {}}), "none", ());
  // From a chosen start.
  TEST_EQUAL(tell({kA, {}, kB}), "B > A", ());
  TEST_EQUAL(tell({kA, {kB}, kC}), "C > B > A", ());
  TEST_EQUAL(tell({kA, {kB, kC}, kA}), "A > C > B > A", ());
}

// To a place and back: what the new end replaces becomes the stop.
UNIT_TEST(RouteEnds_NeverWithoutALength)
{
  TEST_EQUAL(Set({{}, {}, kC}, RouteEnd::Finish, MyLocation), "user > C > me", ());
  TEST_EQUAL(Set({{}, {}, kC}, RouteEnd::Next, MyLocation), "user > C > me", ());
  TEST_EQUAL(Set({kA, {}, kC}, RouteEnd::Finish, OtherEnd), "A > C > A", ());
  // The start comes to where the finish is.
  TEST_EQUAL(Set({kA, {}, kUser}, RouteEnd::Start, MyLocation), "user > A > me", ());
  TEST_EQUAL(Set({{}, {}, kNew}, RouteEnd::Start, OnMap), "new > me > new", ());
  TEST_EQUAL(Set({kA, {}, kNew}, RouteEnd::Start, OnMap), "new > A > new", ());
  // With a stop nothing is added.
  TEST_EQUAL(Set({{}, {kA}, kC}, RouteEnd::Finish, OnMap), "user > A > new", ());
  TEST_EQUAL(Set({kA, {kB}, kUser}, RouteEnd::Start, MyLocation), "user > A > B > me", ());
  // Nothing was replaced: the route stays as it is.
  TEST_EQUAL(Set({kA, {}, {}}, RouteEnd::Finish, OtherEnd), "A > ?", ());
  TEST_EQUAL(Set({kNew, {}, {}}, RouteEnd::Finish, OnMap), "new > ?", ());

  // Two fixes at one place are the same place.
  auto const near = Place("near", 0.2);
  TEST_EQUAL(DebugPrint(SetRouteEnd({{}, {}, kC}, RouteEnd::Finish, OnMap, near, kUser)), "user > C > near", ());
  TEST(!IsSamePlace(kUser.m_point, Place("", 0.4).m_point), ());
}
}  // namespace route_ends_tests
