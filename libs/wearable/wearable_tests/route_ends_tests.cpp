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
  // A position that is only to come starts a route too.
  TEST_EQUAL(GetEndRows(RouteEnd::Start, {kA, {}, kC}, {}, true), (Rows{{MyLocation}, onMap, search, marks}), ());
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

UNIT_TEST(RouteEnds_Start)
{
  RoutePoints const fromUser{{}, {kA, kB}, kC};
  TEST_EQUAL(Set(fromUser, RouteEnd::Start, MyLocation), "user > A > B > C", ());
  TEST_EQUAL(Set(fromUser, RouteEnd::Start, OtherEnd), "A > B > C", ("No stop any more"));
  for (auto const choice : {OnMap, Search, Marks})
    TEST_EQUAL(Set(fromUser, RouteEnd::Start, choice), "new > A > B > C", (choice));

  RoutePoints const fromA{kA, {kB}, kC};
  TEST_EQUAL(Set(fromA, RouteEnd::Start, MyLocation), "user > B > C", ());
  TEST_EQUAL(Set(fromA, RouteEnd::Start, OtherEnd), "B > C", ());
  TEST_EQUAL(Set({kA, {}, {}}, RouteEnd::Start, OnMap), "new > ?", ());
}

UNIT_TEST(RouteEnds_Finish)
{
  RoutePoints const fromA{kA, {kB}, kC};
  TEST_EQUAL(Set(fromA, RouteEnd::Finish, MyLocation), "A > B > me", ());
  TEST_EQUAL(Set(fromA, RouteEnd::Finish, OtherEnd), "A > B > A", ());
  TEST_EQUAL(Set({kA, {}, {}}, RouteEnd::Finish, MyLocation), "A > me", ());
  TEST_EQUAL(Set(fromA, RouteEnd::Next, MyLocation), "A > B > C > me", ());
  TEST_EQUAL(Set(fromA, RouteEnd::Next, OtherEnd), "A > B > C > A", ());
  for (auto const choice : {OnMap, Search, Marks})
  {
    TEST_EQUAL(Set(fromA, RouteEnd::Finish, choice), "A > B > new", (choice));
    TEST_EQUAL(Set(fromA, RouteEnd::Next, choice), "A > B > C > new", (choice));
  }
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
  TEST_EQUAL(Set({{}, {kA}, kC}, RouteEnd::Finish, MyLocation), "user > A > me", ());
  TEST_EQUAL(Set({kA, {kB}, kUser}, RouteEnd::Start, MyLocation), "user > B > me", ());
  // Nothing was replaced: the route stays as it is.
  TEST_EQUAL(Set({kA, {}, {}}, RouteEnd::Finish, OtherEnd), "A > ?", ());
  TEST_EQUAL(Set({kNew, {}, {}}, RouteEnd::Finish, OnMap), "new > ?", ());

  // Two fixes at one place are the same place.
  auto const near = Place("near", 0.2);
  TEST_EQUAL(DebugPrint(SetRouteEnd({{}, {}, kC}, RouteEnd::Finish, OnMap, near, kUser)), "user > C > near", ());
  TEST(!IsSamePlace(kUser.m_point, Place("", 0.4).m_point), ());
}
}  // namespace route_ends_tests
