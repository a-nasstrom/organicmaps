#include "testing/testing.hpp"

#include "wearable/maps_catalog.hpp"
#include "wearable/user_layer.hpp"

#include "geometry/mercator.hpp"

namespace user_layer_tests
{
using namespace wearable;

// One mercator unit is one pixel; the screen is 100x100 pixels.
m2::RectF const kScreen(0, 0, 100, 100);
m2::PointF ToScreen(m2::PointD const & p)
{
  return {static_cast<float>(p.x), static_cast<float>(p.y)};
}

UNIT_TEST(UserLayer_Empty)
{
  UserLayer const layer(2);
  TEST(layer.IsEmpty(), ());
  TEST(layer.GetBounds().IsEmptyInterior(), ());
  auto const frame = layer.Project(kScreen, ToScreen);
  TEST(frame.m_lines.empty() && frame.m_marks.empty() && frame.m_labels.empty(), ());
}

UNIT_TEST(UserLayer_Route)
{
  UserLayer layer(2);
  layer.SetRoute({{10, 10}, {50, 10}, {50, 50}});
  TEST(!layer.IsEmpty(), ());
  TEST_EQUAL(layer.GetBounds(), m2::RectD(10, 10, 50, 50), ());

  // Below the chevrons' zoom.
  auto const frame = layer.Project(kScreen, ToScreen, 14);
  // The outline under the route.
  TEST_EQUAL(frame.m_lines.size(), 2, ());
  TEST_GREATER(frame.m_lines[0].m_style.m_width, frame.m_lines[1].m_style.m_width, ());
  TEST_EQUAL(frame.m_lines[1].m_points.size(), 3, ());
  // The start ring, white inside not to be taken for the user's position, and the finish flag.
  TEST_EQUAL(frame.m_marks.size(), 1, ());
  TEST(frame.m_marks[0].m_center.EqualDxDy({10, 10}, 1e-5f), ());
  TEST_EQUAL(frame.m_marks[0].m_color, 0xFFFFFFFF, ());
  TEST_NOT_EQUAL(frame.m_marks[0].m_outlineColor, 0xFFFFFFFF, ());
  TEST_EQUAL(frame.m_labels.size(), 1, ());
  TEST_EQUAL(frame.m_labels[0].m_symbol, "route-point-finish", ());
  TEST(frame.m_labels[0].m_position.EqualDxDy({50, 50}, 1e-5f), ());

  layer.SetRoute({});
  TEST(layer.IsEmpty(), ());
}

// Pale and thinner, under the route.
UNIT_TEST(UserLayer_OtherWays)
{
  UserLayer layer(1);
  layer.SetRoute({{10, 10}, {90, 10}});
  size_t const lines = layer.Project(kScreen, ToScreen, 14).m_lines.size();
  layer.SetOtherWays({{{{10, 10}, {50, 60}, {90, 10}}, {{{10, 10}, {50, 60}, {90, 10}}}, "+9 min"}});
  TEST_EQUAL(layer.GetBounds(), m2::RectD(10, 10, 90, 60), ());
  auto const frame = layer.Project(kScreen, ToScreen, 14);
  TEST_EQUAL(frame.m_lines.size(), lines + 2, ());
  auto const & look = GetLook(View::Light);
  TEST_EQUAL(frame.m_lines[0].m_style.m_color, look.m_otherWayOutline, ());
  TEST_EQUAL(frame.m_lines[1].m_style.m_color, look.m_otherWay, ());
  TEST_LESS(frame.m_lines[1].m_style.m_width, frame.m_lines.back().m_style.m_width, ());

  // The ends of the route and a mark.
  TEST_EQUAL(layer.GetMarkRects(ToScreen).size(), 2, ());

  layer.SetOtherWays({});
  TEST_EQUAL(layer.Project(kScreen, ToScreen, 14).m_lines.size(), lines, ());
}

// The route, its approach and its start in the colors of the look given.
UNIT_TEST(UserLayer_Look)
{
  UserLayer layer(1);
  layer.SetRoute({{5, 5}, {95, 5}});
  layer.SetApproach({{5, 95}, {5, 5}});
  for (auto const view : {View::Light, View::Dark, View::NeonBlue, View::Roadster})
  {
    auto const & look = GetLook(view);
    layer.SetView(view);
    auto const frame = layer.Project(kScreen, ToScreen, 16);
    TEST_GREATER(frame.m_lines.size(), 4, (view));
    TEST_EQUAL(frame.m_lines[0].m_style.m_color, look.m_routeOutline, (view));
    TEST_EQUAL(frame.m_lines[1].m_style.m_color, look.m_approach, (view));
    TEST_EQUAL(frame.m_lines[2].m_style.m_color, look.m_routeOutline, (view));
    TEST_EQUAL(frame.m_lines[3].m_style.m_color, look.m_route, (view));
    TEST_EQUAL(frame.m_lines[4].m_style.m_color, look.m_chevron, (view));
    TEST_EQUAL(frame.m_marks[0].m_outlineColor, look.m_route, (view));
    // The finish as a picture, in the neon views a small dot in the route's colors.
    auto const & finish = frame.m_labels.back();
    TEST_EQUAL(finish.m_kind, cpu_render::OverlayKind::RoutePoint, (view));
    if (HasPlainMarks(view))
    {
      TEST(finish.m_symbol.empty() && finish.m_isDot, (view));
      TEST_EQUAL(finish.m_form, cpu_render::OverlayForm::Badge, (view));
      TEST_EQUAL(finish.m_fillColor, look.m_route, (view));
      TEST_EQUAL(frame.m_marks[0].m_color, look.m_chevron, (view));
    }
    else
    {
      TEST_EQUAL(finish.m_symbol, "route-point-finish", (view));
      TEST_EQUAL(finish.m_form, cpu_render::OverlayForm::Plain, (view));
    }
  }
}

// Chevrons along the route at street zooms: each spacing from the start, pointing the way, none zoomed out.
UNIT_TEST(UserLayer_RouteChevrons)
{
  UserLayer layer(1);
  // 90 px east, then 90 px south (down the screen).
  layer.SetRoute({{5, 5}, {95, 5}, {95, 95}});
  TEST_EQUAL(layer.Project(kScreen, ToScreen, 14).m_lines.size(), 2, ());
  auto const frame = layer.Project(kScreen, ToScreen, 16);
  // At 18, 54, 90 along the first leg and 126, 162 along the second: five chevrons over the route's two lines.
  TEST_EQUAL(frame.m_lines.size(), 2 + 5, ());
  for (size_t i = 2; i < frame.m_lines.size(); ++i)
  {
    auto const & chevron = frame.m_lines[i].m_points;
    TEST_EQUAL(chevron.size(), 3, ());
    TEST_LESS(frame.m_lines[i].m_style.m_width, frame.m_lines[1].m_style.m_width, ());
  }
  // The first points east: its tip ahead of its arms, on the line.
  auto const & east = frame.m_lines[2].m_points;
  TEST(east[1].EqualDxDy({5 + 18 + 1.5f, 5}, 1e-4f), (east));
  TEST_GREATER(east[1].x, east[0].x, ());
  TEST_ALMOST_EQUAL_ABS(east[0].x, east[2].x, 1e-4f, ());
  // The last points south.
  auto const & south = frame.m_lines.back().m_points;
  TEST(south[1].EqualDxDy({95, 77 + 1.5f}, 1e-4f), (south));
  TEST_GREATER(south[1].y, south[0].y, ());
  // Off the screen none: the same route moved away.
  layer.SetRoute({{500, 500}, {600, 500}});
  TEST_EQUAL(layer.Project(kScreen, ToScreen, 16).m_lines.size(), 0, ());
}

UNIT_TEST(UserLayer_Approach)
{
  UserLayer layer(2);
  layer.SetRoute({{10, 10}, {50, 10}});
  layer.SetApproach({{10, 60}, {10, 10}});
  TEST_EQUAL(layer.GetBounds(), m2::RectD(10, 10, 50, 60), ());
  auto const frame = layer.Project(kScreen, ToScreen, 14);
  // Under the route: its outline, then its dashes, thinner than the route and in another color.
  TEST_EQUAL(frame.m_lines.size(), 4, ());
  auto const & approach = frame.m_lines[1].m_style;
  auto const & route = frame.m_lines[3].m_style;
  TEST(!approach.m_dashes.empty(), ());
  TEST(route.m_dashes.empty(), ());
  TEST_LESS(approach.m_width, route.m_width, ());
  TEST_NOT_EQUAL(approach.m_color, route.m_color, ());
  layer.SetApproach({});
  TEST_EQUAL(layer.Project(kScreen, ToScreen, 14).m_lines.size(), 2, ());
}

// A way back: solid along the walked track, dashed as the approach over its breaks, cut where they begin and end.
UNIT_TEST(UserLayer_RouteBreaks)
{
  UserLayer layer(1);
  // A pixel is about a meter here: over one of ToScreen's the Earth is not flat.
  double constexpr kScale = 1e-5;
  auto const toScreen = [](m2::PointD const & p) { return ToScreen(p / kScale); };
  auto const meters = [](double from, double to)
  { return mercator::DistanceOnEarth({from * kScale, 0}, {to * kScale, 0}); };
  std::vector<m2::PointD> route;
  for (double const x : {0, 20, 50, 90})
    route.push_back(m2::PointD(x, 10) * kScale);
  // From a point of the route to the middle of a segment, then to the end.
  layer.SetRoute(std::vector(route), {{meters(0, 20), meters(0, 40)}, {meters(0, 70), meters(0, 90)}});
  TEST_EQUAL(layer.GetRoute(), route, ());
  auto const frame = layer.Project(kScreen, toScreen, 14);
  // Two breaks of an outline and dashes each, then the two parts' outlines and lines.
  TEST_EQUAL(frame.m_lines.size(), 8, ());
  auto const test = [&](size_t i, float from, float to, bool isDashed)
  {
    auto const & line = frame.m_lines[i];
    TEST_ALMOST_EQUAL_ABS(line.m_points.front().x, from, 0.01f, (i));
    TEST_ALMOST_EQUAL_ABS(line.m_points.back().x, to, 0.01f, (i));
    TEST_EQUAL(!line.m_style.m_dashes.empty(), isDashed, (i));
  };
  test(1, 20, 40, true);
  test(3, 70, 90, true);
  test(6, 0, 20, false);
  test(7, 40, 70, false);
  TEST_EQUAL(frame.m_lines[1].m_style.m_color, GetLook(View::Light).m_approach, ());
  TEST_EQUAL(frame.m_lines[6].m_style.m_color, GetLook(View::Light).m_route, ());

  // All of it, and none after a new route.
  layer.SetRoute(std::vector(route), {{0, meters(0, 90)}});
  TEST_EQUAL(layer.Project(kScreen, toScreen, 14).m_lines.size(), 2, ());
  layer.SetRoute(std::vector(route));
  TEST(layer.Project(kScreen, toScreen, 14).m_lines[1].m_style.m_dashes.empty(), ());
}

UNIT_TEST(UserLayer_RouteOverTheGround)
{
  UserLayer layer(1);
  // A road to 30, to a stop beside it and back, on along the road and to the finish.
  std::vector<m2::PointD> const route = {{10, 10}, {20, 10}, {30, 10}, {30, 30}, {30, 10}, {60, 10}, {60, 40}};
  layer.SetRoute(std::vector(route), {}, {}, {2, 3, 5});
  TEST_EQUAL(layer.GetRoute(), route, ());
  auto const frame = layer.Project(kScreen, ToScreen, 14);
  // To the stop once and to the finish, an outline and dashes each, then the road's two parts' outlines and lines.
  TEST_EQUAL(frame.m_lines.size(), 8, ());
  auto const test = [&](size_t i, m2::PointD const & from, m2::PointD const & to, bool isDashed)
  {
    auto const & line = frame.m_lines[i];
    TEST(line.m_points.front().EqualDxDy(ToScreen(from), 1e-3f), (i));
    TEST(line.m_points.back().EqualDxDy(ToScreen(to), 1e-3f), (i));
    TEST_EQUAL(!line.m_style.m_dashes.empty(), isDashed, (i));
    TEST_EQUAL(line.m_style.m_color, GetLook(View::Light).m_route, (i));
  };
  test(1, route[2], route[3], true);
  test(3, route[5], route[6], true);
  test(6, route[0], route[2], false);
  test(7, route[4], route[5], false);

  // From the start over the ground, and none after a new route.
  layer.SetRoute(std::vector(route), {}, {}, {0});
  TEST_EQUAL(layer.Project(kScreen, ToScreen, 14).m_lines.size(), 4, ());
  layer.SetRoute(std::vector(route));
  TEST_EQUAL(layer.Project(kScreen, ToScreen, 14).m_lines.size(), 2, ());
}

UNIT_TEST(UserLayer_RouteOverItsTrack)
{
  UserLayer layer(1);
  std::vector<m2::PointD> const route = {{10, 10}, {20, 10}, {30, 40}};
  std::vector<m2::PointD> other = route;
  other[1].y += 1e-3;
  // The first as the list keeps it, rounded.
  layer.SetTracksAndBookmarks({{{{10, 10}, {20, 10.00001}, {30, 40}}, 0xFF00FF00}, {other, 0xFFFF0000}}, {});
  TEST_EQUAL(layer.Project(kScreen, ToScreen, 14).m_lines.size(), 2, ());

  layer.SetRoute(std::vector(route), {}, {}, {1});
  auto const frame = layer.Project(kScreen, ToScreen, 14);
  // The other track, then the way over the ground and the road, an outline and a line each.
  TEST_EQUAL(frame.m_lines.size(), 5, ());
  TEST_EQUAL(frame.m_lines[0].m_style.m_color, 0xFFFF0000, ());

  layer.SetRoute({});
  TEST_EQUAL(layer.Project(kScreen, ToScreen, 14).m_lines.size(), 2, ());
}

// The outing's marks: badges placed before the map's and the bookmarks' names, the last one first.
UNIT_TEST(UserLayer_OutingMarks)
{
  UserLayer layer(1);
  layer.SetOutingMarks({{10, 10}, {12, 10}});
  auto const frame = layer.Project(kScreen, ToScreen);
  TEST_EQUAL(frame.m_labels.size(), 2, ());
  TEST(frame.m_labels[0].m_position.EqualDxDy({12, 10}, 1e-4f), ());
  for (auto const & label : frame.m_labels)
  {
    TEST_EQUAL(label.m_kind, cpu_render::OverlayKind::Mark, ());
    TEST(!label.m_isTarget, ());
  }
  // They change nothing of what the map is fitted to.
  TEST(layer.IsEmpty(), ());
  layer.SetOutingMarks({});
  TEST(layer.Project(kScreen, ToScreen).m_labels.empty(), ());
}

// A mark's own saved place is not drawn under its badge, nor named, until the outing ends; the others are.
UNIT_TEST(UserLayer_OutingMarkHidesItsHeart)
{
  UserLayer layer(1);
  auto const heart = [](m2::PointD const & point) { return UserMark{point, 0, "Place", false, MarkShape::Heart}; };
  UserMark const dot{{10, 10}, 0, "Phone's"};
  layer.SetTracksAndBookmarks({}, {heart({10 + 5e-6, 10 - 5e-6}), heart({12, 10}), dot});
  TEST_EQUAL(layer.Project(kScreen, ToScreen).m_marks.size(), 3, ());

  layer.SetOutingMarks({{10, 10}});
  auto const frame = layer.Project(kScreen, ToScreen);
  TEST_EQUAL(frame.m_marks.size(), 2, ());
  // Their names and the badge.
  TEST_EQUAL(frame.m_labels.size(), 3, ());

  layer.SetOutingMarks({});
  TEST_EQUAL(layer.Project(kScreen, ToScreen).m_marks.size(), 3, ());
}

UNIT_TEST(UserLayer_ClipsLines)
{
  UserLayer layer(1);
  // Crosses the screen from far left to far right, then goes far down outside it.
  layer.SetTracksAndBookmarks({{{{-1000, 50}, {1000, 50}, {1000, 1000}}, 0xFFFF0000}}, {});
  auto frame = layer.Project(kScreen, ToScreen);
  TEST_EQUAL(frame.m_lines.size(), 1, ());
  m2::RectF bounds;
  for (auto const & p : frame.m_lines[0].m_points)
    bounds.Add(p);
  TEST_LESS(bounds.SizeX(), 200, (bounds));
  TEST_ALMOST_EQUAL_ABS(bounds.minY(), 50.0f, 1e-3f, ());
  TEST_ALMOST_EQUAL_ABS(bounds.maxY(), 50.0f, 1e-3f, ());
  TEST_EQUAL(frame.m_lines[0].m_style.m_color, 0xFFFF0000, ());

  // Entirely outside the screen.
  layer.SetTracksAndBookmarks({{{{-1000, -1000}, {-500, -1000}}, 0xFFFF0000}}, {});
  frame = layer.Project(kScreen, ToScreen);
  TEST(frame.m_lines.empty(), ());
}

UNIT_TEST(UserLayer_DropsClosePoints)
{
  UserLayer layer(1);
  layer.SetTracksAndBookmarks({{{{10, 10}, {10.2, 10.2}, {10.4, 10.4}, {20, 20}, {20.1, 20.1}}, 0xFFFF0000}}, {});
  auto const frame = layer.Project(kScreen, ToScreen);
  TEST_EQUAL(frame.m_lines.size(), 1, ());
  // The first and the last points are kept.
  TEST_EQUAL(frame.m_lines[0].m_points.size(), 3, (frame.m_lines[0].m_points));
  TEST(frame.m_lines[0].m_points.back().EqualDxDy({20.1f, 20.1f}, 1e-5f), ());
}

UNIT_TEST(UserLayer_Bookmarks)
{
  UserLayer layer(2);
  layer.SetTracksAndBookmarks({}, {{{20, 30}, 0xFF00FF00, "Home"}, {{40, 40}, 0xFF0000FF, ""}, {{500, 500}, 0, "Far"}});
  TEST_EQUAL(layer.GetBounds(), m2::RectD(20, 30, 500, 500), ());

  auto const frame = layer.Project(kScreen, ToScreen);
  TEST_EQUAL(frame.m_marks.size(), 2, ());
  TEST_EQUAL(frame.m_marks[0].m_color, 0xFF00FF00, ());
  TEST_GREATER(frame.m_marks[0].m_outlineWidth, 0, ());
  // Only named bookmarks on the screen get labels, below the mark.
  TEST_EQUAL(frame.m_labels.size(), 1, ());
  TEST_EQUAL(frame.m_labels[0].m_text, "Home", ());
  TEST(frame.m_labels[0].m_symbol.empty(), ());
  TEST_GREATER(frame.m_labels[0].m_textOffsetY, frame.m_marks[0].m_radius, ());
}
// On an outing a saved place is its mark alone, but the route's destination and stops tell their names.
UNIT_TEST(UserLayer_BookmarksOnAnOuting)
{
  auto const at = [](double meters) { return mercator::FromLatLon(46.62, 14.30 + meters / 76000); };
  UserLayer layer(2);
  layer.SetTracksAndBookmarks({}, {{.m_point = at(0), .m_name = "Camp"},
                                   {.m_point = at(500), .m_name = "Hut"},
                                   {.m_point = at(510), .m_name = "B", .m_routePoint = true},
                                   {.m_point = at(1010), .m_name = "Lake"}});
  layer.SetRoute({at(100), at(1000)});
  auto const getNames = [&]
  {
    std::vector<std::string> names;
    auto const frame = layer.Project({0, 0, 2000, 100}, [&](m2::PointD const & p)
    { return m2::PointF(static_cast<float>((p.x - at(0).x) * 76000 + 100), 50); });
    TEST_GREATER_OR_EQUAL(frame.m_marks.size(), 4, ("The marks stay"));
    for (auto const & label : frame.m_labels)
      if (label.m_kind == cpu_render::OverlayKind::SavedPlace)
        names.push_back(label.m_text);
    return names;
  };
  using Names = std::vector<std::string>;
  TEST_EQUAL(getNames(), Names({"Camp", "Hut", "Lake"}), ());
  layer.SetOuting(true);
  TEST_EQUAL(getNames(), Names({"Hut", "Lake"}), ());
  layer.SetRoute({});
  TEST_EQUAL(getNames(), Names({"Hut"}), ());
}

UNIT_TEST(UserLayer_MarkShapes)
{
  UserLayer layer(2);
  UserMark saved{{20, 30}, 0xFFE53935, "Cafe"};
  saved.m_shape = MarkShape::Heart;
  UserMark selection{{40, 40}, 0xFFE53935, ""};
  selection.m_shape = MarkShape::Halo;
  layer.SetTracksAndBookmarks({}, {saved, selection, {{50, 50}, 0xFF00FF00, ""}});

  auto const frame = layer.Project(kScreen, ToScreen);
  TEST_EQUAL(frame.m_marks.size(), 3, ());
  // The halo under the others, larger than an icon and see-through, its edge in the full color.
  TEST_EQUAL(frame.m_marks[0].m_shape, MarkShape::Halo, ());
  TEST_GREATER(frame.m_marks[0].m_radius, frame.m_marks[2].m_radius * 2, ());
  TEST_LESS(frame.m_marks[0].m_color >> 24, 0xFFu, ());
  TEST_EQUAL(frame.m_marks[0].m_outlineColor, 0xFFE53935, ());
  // The heart a bit larger than a dot, in the favorites' own color, its name below it.
  TEST_EQUAL(frame.m_marks[1].m_shape, MarkShape::Heart, ());
  TEST_NOT_EQUAL(frame.m_marks[1].m_color, 0xFFE53935, ());
  TEST_GREATER(frame.m_marks[1].m_radius, frame.m_marks[2].m_radius, ());
  TEST_EQUAL(frame.m_marks[2].m_shape, MarkShape::Dot, ());
  TEST_EQUAL(frame.m_labels.size(), 1, ());
  TEST_GREATER(frame.m_labels[0].m_textOffsetY, frame.m_marks[1].m_radius, ());
}

UNIT_TEST(UserLayer_RoutePoints)
{
  UserLayer layer(2);
  layer.SetRoute({{10, 10}, {50, 50}});
  layer.SetNamePlacement(UserLayer::NamePlacement::Hidden);
  layer.SetTracksAndBookmarks({}, {{{30, 30}, 0xFFFF9800, "1", true /* routePoint */}, {{20, 20}, 0xFF00FF00, "Home"}});

  auto const frame = layer.Project(kScreen, ToScreen);
  // The bookmark, the start ring, then the stop over them.
  TEST_EQUAL(frame.m_marks.size(), 3, ());
  auto const & stop = frame.m_marks[2];
  TEST(stop.m_center.EqualDxDy({30, 30}, 1e-5f), ());
  TEST_GREATER(stop.m_radius, frame.m_marks[0].m_radius, ());
  // Its letter in it, even with the names hidden, and not a label, which may find no room; the map's keep off it.
  TEST_EQUAL(stop.m_letter, "1", ());
  TEST_GREATER(stop.m_letterSize, 0, ());
  TEST(frame.m_marks[0].m_letter.empty() && frame.m_marks[1].m_letter.empty(), ());
  // The finish flag after it.
  TEST_EQUAL(frame.m_labels.size(), 2, ());
  TEST(frame.m_labels[0].m_text.empty(), ());
  TEST(frame.m_labels[0].m_position.EqualDxDy({30, 30}, 1e-5f), ());
  TEST_EQUAL(frame.m_labels[0].m_takenRadius, stop.m_radius, ());
  TEST_EQUAL(frame.m_labels[1].m_symbol, "route-point-finish", ());

  // In the neon views the stops are of the route's colors too.
  auto const & look = GetLook(View::Roadster);
  layer.SetView(View::Roadster);
  auto const plain = layer.Project(kScreen, ToScreen);
  TEST_EQUAL(plain.m_marks[2].m_color, look.m_route, ());
  TEST_EQUAL(plain.m_marks[2].m_letter, "1", ());
  TEST_EQUAL(plain.m_marks[2].m_outlineColor, look.m_chevron, ());
}

// The legs of a route by points: the route's line without its ends, the ones not accepted dashed under it.
UNIT_TEST(UserLayer_Draft)
{
  UserLayer layer(1);
  for (auto const view : {View::Light, View::NeonBlue, View::Roadster})
  {
    layer.SetView(view);
    layer.SetDraft({{{{10, 10}, {30, 10}}, true}, {{{30, 10}, {90, 10}}, false}});
    auto const frame = layer.Project(kScreen, ToScreen, 17);
    auto const & look = GetLook(view);
    TEST_EQUAL(frame.m_lines.size(), 4, (view));
    TEST_EQUAL(frame.m_lines[1].m_style.m_color, look.m_route, (view));
    TEST(!frame.m_lines[1].m_style.m_dashes.empty(), (view));
    TEST_EQUAL(frame.m_lines[2].m_style.m_color, look.m_routeOutline, (view));
    TEST_EQUAL(frame.m_lines[3].m_style.m_color, look.m_route, (view));
    TEST(frame.m_lines[3].m_style.m_dashes.empty(), (view));
    TEST(frame.m_marks.empty() && frame.m_labels.empty(), (view));

    // The point tapped: larger, a ring of its color around it.
    UserMark const mark = {.m_point = {30, 10}, .m_color = 0xFFFF9800, .m_name = "B", .m_routePoint = true};
    UserMark chosen = mark;
    chosen.m_point = {90, 10};
    chosen.m_isChosen = true;
    layer.SetTracksAndBookmarks({}, {mark, chosen});
    auto const marks = layer.Project(kScreen, ToScreen, 17).m_marks;
    TEST_EQUAL(marks.size(), 3, (view));
    // No dot to be seen through the letters.
    for (auto const & m : marks)
      TEST_EQUAL(m.m_shape, MarkShape::Plain, (view));
    TEST_GREATER(marks[2].m_radius, marks[0].m_radius, (view));
    TEST_GREATER(marks[1].m_radius, marks[2].m_radius, (view));
    TEST_EQUAL(marks[1].m_outlineColor, marks[2].m_color, (view));
    TEST_EQUAL(marks[2].m_color, marks[0].m_color, (view));
    layer.SetTracksAndBookmarks({}, {});
  }
  layer.SetDraft({});
  TEST(layer.Project(kScreen, ToScreen, 17).m_lines.empty(), ());
}

// While the route is built its finish is already the flag the built one has.
UNIT_TEST(UserLayer_FinishOfRouteBuilt)
{
  UserLayer layer(2);
  layer.SetTracksAndBookmarks({}, {{{30, 30}, 0, "", true /* routePoint */, MarkShape::Finish}});
  for (auto const view : {View::Light, View::Roadster})
  {
    layer.SetView(view);
    layer.SetRoute({});
    auto const building = layer.Project(kScreen, ToScreen);
    TEST(building.m_marks.empty(), (view));
    TEST_EQUAL(building.m_labels.size(), 1, (view));

    layer.SetRoute({{10, 10}, {30, 30}});
    auto const built = layer.Project(kScreen, ToScreen);
    auto const & flag = built.m_labels.back();
    TEST(building.m_labels[0].m_position.EqualDxDy(flag.m_position, 1e-5f), (view));
    TEST_EQUAL(building.m_labels[0].m_symbol, flag.m_symbol, (view));
    TEST_EQUAL(building.m_labels[0].m_isDot, flag.m_isDot, (view));
    TEST_EQUAL(building.m_labels[0].m_priority, flag.m_priority, (view));
  }
}

UNIT_TEST(UserLayer_Regions)
{
  UserLayer layer(2);
  layer.SetRegions({{{10, 10}, {100, 10}, {100, 100}, {10, 100}}, {{1000, 1000}, {1100, 1000}, {1100, 1100}}});
  // Not part of what the user put on the map.
  TEST(layer.IsEmpty(), ());

  // Zoomed out the regions on the screen are filled, their edge drawn as a line, under the other lines.
  auto const zoomedOut = layer.Project(kScreen, ToScreen, 7);
  TEST_EQUAL(zoomedOut.m_areas.size(), 1, ());
  TEST_EQUAL(zoomedOut.m_areas[0].m_rings.size(), 1, ());
  TEST_EQUAL(zoomedOut.m_areas[0].m_rings[0].size(), 4, ());
  TEST_EQUAL(zoomedOut.m_areas[0].m_outline.m_width, 0, ());
  // Translucent, the map shows through.
  TEST_LESS(zoomedOut.m_areas[0].m_fillColor >> 24, 0x80, ());
  TEST_EQUAL(zoomedOut.m_lines.size(), 1, ());
  TEST(zoomedOut.m_lines[0].m_style.m_dashes.empty(), ());

  // From the zoom of the country maps, the maps themselves show; their edge is dashed, to see where they end.
  auto const zoomedIn = layer.Project(kScreen, ToScreen, 12);
  TEST(zoomedIn.m_areas.empty(), ());
  TEST_EQUAL(zoomedIn.m_lines.size(), 1, ());
  TEST(!zoomedIn.m_lines[0].m_style.m_dashes.empty(), ());
}

UNIT_TEST(UserLayer_RegionsOutline)
{
  // A ring alone: its whole border, closed.
  auto lines = GetRegionsOutline({{{0, 0}, {10, 0}, {10, 10}, {0, 10}}});
  TEST_EQUAL(lines.size(), 1, ());
  TEST_EQUAL(lines[0].size(), 5, ());
  TEST_EQUAL(lines[0].front(), lines[0].back(), ());

  // Neighbours sharing a border, the other one's ring the other way round: only the outer edge, unbroken.
  lines = GetRegionsOutline({{{0, 0}, {10, 0}, {10, 10}, {0, 10}}, {{10, 0}, {20, 0}, {20, 10}, {10, 10}}});
  size_t edges = 0;
  for (auto const & line : lines)
  {
    edges += line.size() - 1;
    for (size_t i = 0; i + 1 < line.size(); ++i)
    {
      bool const isShared = (line[i] == m2::PointD(10, 0) && line[i + 1] == m2::PointD(10, 10)) ||
                            (line[i] == m2::PointD(10, 10) && line[i + 1] == m2::PointD(10, 0));
      TEST(!isShared, (line));
    }
  }
  TEST_EQUAL(edges, 6, ());
  TEST_EQUAL(lines.size(), 2, ("One line per ring, each from the shared border around", lines));

  // The same ring direction in both: still shared.
  lines = GetRegionsOutline({{{0, 0}, {10, 0}, {10, 10}, {0, 10}}, {{10, 10}, {20, 10}, {20, 0}, {10, 0}}});
  edges = 0;
  for (auto const & line : lines)
    edges += line.size() - 1;
  TEST_EQUAL(edges, 6, ());
}

// The maps of the watch's catalog: neighbour regions share their border's points.
UNIT_TEST(UserLayer_RegionsOutlineRealBorders)
{
  MapsCatalog catalog("en");
  auto carinthia = catalog.GetBorders("Austria_Carinthia");
  auto const salzburg = catalog.GetBorders("Austria_Salzburg");
  TEST(!carinthia.empty() && !salzburg.empty(), ());
  size_t all = 0;
  for (auto const & ring : carinthia)
    all += ring.size();
  for (auto const & ring : salzburg)
    all += ring.size();
  carinthia.insert(carinthia.end(), salzburg.begin(), salzburg.end());
  size_t outline = 0;
  for (auto const & line : GetRegionsOutline(carinthia))
    outline += line.size() - 1;
  // Some 80 edges of the common border dropped from both.
  TEST_LESS(outline + 100, all, (outline, all));
}

UNIT_TEST(UserLayer_NamePlacementAndFont)
{
  UserLayer layer(2);
  layer.SetTracksAndBookmarks({}, {{{20, 30}, 0xFF00FF00, "Home"}});
  auto const bottom = layer.Project(kScreen, ToScreen).m_labels.at(0);

  // As the phone's setting: to the right of the mark, or no names.
  layer.SetNamePlacement(UserLayer::NamePlacement::Right);
  auto const right = layer.Project(kScreen, ToScreen).m_labels.at(0);
  TEST_GREATER(right.m_textOffsetX, 0, ());
  TEST_EQUAL(right.m_textOffsetY, 0, ());
  layer.SetNamePlacement(UserLayer::NamePlacement::Hidden);
  auto const hidden = layer.Project(kScreen, ToScreen);
  TEST(hidden.m_labels.empty(), ());
  TEST_EQUAL(hidden.m_marks.size(), 1, ());

  layer.SetNamePlacement(UserLayer::NamePlacement::Bottom);
  layer.SetFontScale(1.6);
  auto const large = layer.Project(kScreen, ToScreen).m_labels.at(0);
  TEST_ALMOST_EQUAL_ABS(large.m_textStyle.m_fontSize, bottom.m_textStyle.m_fontSize * 1.6f, 1e-3f, ());
}
UNIT_TEST(UserLayer_SelectedTrack)
{
  UserLayer layer(2);
  layer.SetTracksAndBookmarks(
      {{{{10, 10}, {90, 90}}, 0xFF00FF00, true /* selected */}, {{{10, 90}, {90, 10}}, 0xFFFF0000}}, {});
  auto const frame = layer.Project(kScreen, ToScreen);
  // The other track, then the selected one over a wider white casing.
  TEST_EQUAL(frame.m_lines.size(), 3, ());
  TEST_EQUAL(frame.m_lines[0].m_style.m_color, 0xFFFF0000, ());
  TEST_EQUAL(frame.m_lines[1].m_style.m_color, 0xFFFFFFFF, ());
  TEST_EQUAL(frame.m_lines[2].m_style.m_color, 0xFF00FF00, ());
  TEST_GREATER(frame.m_lines[1].m_style.m_width, frame.m_lines[2].m_style.m_width, ());
  TEST_GREATER(frame.m_lines[2].m_style.m_width, frame.m_lines[0].m_style.m_width, ());
}
}  // namespace user_layer_tests
