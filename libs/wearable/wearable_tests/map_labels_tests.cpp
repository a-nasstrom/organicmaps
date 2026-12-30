#include "testing/testing.hpp"

#include "wearable/map_labels.hpp"
#include "wearable/navigation_screen.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace map_labels_tests
{
using namespace cpu_render;
using namespace wearable;

// Every byte is half the font size wide.
class FakeMeasurer : public TextMeasurer
{
public:
  m2::PointF Measure(std::string const & text, float fontSize) const override
  {
    return {fontSize * 0.5f * text.size(), fontSize};
  }
};

Overlay MakeOverlay(OverlayKind kind, std::string const & text = "Name")
{
  Overlay overlay;
  overlay.m_kind = kind;
  overlay.m_text = text;
  overlay.m_symbol = "symbol";
  overlay.m_textOffsetY = 7;
  overlay.m_textStyle = {20, 0xFF010203, 0xFF040506};
  return overlay;
}

OutingStyle MakeStyle(float maxWidth = 0)
{
  return {View::NeonBlue, 10, maxWidth};
}

UNIT_TEST(MapLabels_Forms)
{
  std::map<OverlayKind, std::optional<OverlayForm>> const onOuting = {
      {OverlayKind::Other, {}},
      {OverlayKind::Way, {}},
      {OverlayKind::HouseNumber, {}},
      {OverlayKind::ContourHeight, OverlayForm::Plain},
      {OverlayKind::RoutePoint, OverlayForm::Plain},
      {OverlayKind::Place, OverlayForm::Capsule},
      {OverlayKind::Peak, OverlayForm::Capsule},
      {OverlayKind::Pass, OverlayForm::Plain},
      {OverlayKind::SavedPlace, OverlayForm::Capsule},
      {OverlayKind::Water, OverlayForm::Badge},
      {OverlayKind::Shelter, OverlayForm::Badge},
      {OverlayKind::Toilets, OverlayForm::Badge},
      {OverlayKind::Mark, OverlayForm::Badge},
  };
  TEST_EQUAL(onOuting.size(), static_cast<size_t>(OverlayKind::Count), ());
  for (auto const & [kind, form] : onOuting)
  {
    TEST(GetLabelForm(kind, true /* isOuting */) == form, (kind));
    // Looking at the map without an outing: as it was.
    if (IsPlaceBadge(kind))
      TEST_EQUAL(DebugPrint(GetPlaceKind(kind)), DebugPrint(kind), ());
    TEST(GetLabelForm(kind, false /* isOuting */) == OverlayForm::Plain, (kind));
  }
}

UNIT_TEST(MapLabels_DressForOuting)
{
  FakeMeasurer const measurer;
  auto const & look = GetLook(View::NeonBlue);
  std::vector<Overlay> overlays;
  for (int i = 0; i < static_cast<int>(OverlayKind::Count); ++i)
    overlays.push_back(MakeOverlay(static_cast<OverlayKind>(i)));
  DressForOuting(overlays, MakeStyle(), measurer);
  for (auto const kind : {OverlayKind::Other, OverlayKind::Way, OverlayKind::HouseNumber})
    TEST(std::none_of(overlays.begin(), overlays.end(), [&](auto const & o) { return o.m_kind == kind; }), (kind));
  TEST_EQUAL(overlays.size(), static_cast<size_t>(OverlayKind::Count) - 3, ());

  for (auto const & overlay : overlays)
  {
    // Told on a tap.
    TEST_EQUAL(overlay.m_text, "Name", (overlay.m_kind));
    switch (overlay.m_form)
    {
    case OverlayForm::Plain:
      TEST_EQUAL(overlay.m_textStyle.m_color, 0xFF010203, (overlay.m_kind));
      TEST_EQUAL(overlay.m_textStyle.m_fontSize, 20, (overlay.m_kind));
      break;
    case OverlayForm::Capsule:
      TEST_EQUAL(overlay.m_capsuleText, "Name", (overlay.m_kind));
      TEST_EQUAL(overlay.m_fillColor, look.m_capsule, (overlay.m_kind));
      TEST_EQUAL(overlay.m_textStyle.m_color, look.m_capsuleText, (overlay.m_kind));
      TEST_EQUAL(overlay.m_textStyle.m_haloColor, 0, (overlay.m_kind));
      TEST_EQUAL(overlay.m_textStyle.m_fontSize, 10, (overlay.m_kind));
      // At the point, but under the dot of a saved place.
      TEST_EQUAL(overlay.m_textOffsetY, overlay.m_kind == OverlayKind::SavedPlace ? 7 : 0, (overlay.m_kind));
      break;
    case OverlayForm::Badge:
      if (IsPlaceBadge(overlay.m_kind))
        break;
      TEST_EQUAL(overlay.m_fillColor, look.m_badge, (overlay.m_kind));
      TEST_EQUAL(overlay.m_textStyle.m_color, look.m_badgeSymbol, (overlay.m_kind));
      break;
    }
  }
}

// A place is its icon of the map in the circle, at any zoom.
UNIT_TEST(MapLabels_PlaceIcons)
{
  TEST_EQUAL(GetPlaceIcon(OverlayKind::Water, "drinking-water-s"), "drinking-water-m", ());
  TEST_EQUAL(GetPlaceIcon(OverlayKind::Shelter, "alpine_hut-m"), "alpine_hut-m", ());
  TEST_EQUAL(GetPlaceIcon(OverlayKind::Shelter, "alpine_hut-xs"), "alpine_hut-m", ());
  TEST_EQUAL(GetPlaceIcon(OverlayKind::Water, ""), "drinking-water-m", ());
  TEST_EQUAL(GetPlaceIcon(OverlayKind::Toilets, ""), "toilets-m", ());
  TEST_EQUAL(GetPlaceIcon(OverlayKind::Shelter, ""), "shelter-m", ());

  FakeMeasurer const measurer;
  for (auto const view : {View::Light, View::Roadster})
  {
    std::vector<Overlay> overlays = {MakeOverlay(OverlayKind::Shelter)};
    overlays[0].m_symbol = "alpine_hut-s";
    DressForOuting(overlays, {view, 10, 0}, measurer);
    TEST_EQUAL(overlays[0].m_form, OverlayForm::Badge, (view));
    TEST_EQUAL(overlays[0].m_symbol, "alpine_hut-m", (view));
    TEST(!overlays[0].m_isDot, (view));
  }
}

// Roadster's marks are dots; the route's points stay in the form they came in.
UNIT_TEST(MapLabels_Dots)
{
  FakeMeasurer const measurer;
  for (auto const view : {View::Light, View::Dark, View::NeonBlue, View::Roadster})
  {
    std::vector<Overlay> overlays = {MakeOverlay(OverlayKind::Mark), MakeOverlay(OverlayKind::RoutePoint),
                                     MakeOverlay(OverlayKind::Place)};
    overlays[1].m_form = OverlayForm::Badge;
    overlays[1].m_isDot = true;
    DressForOuting(overlays, {view, 10, 0}, measurer);
    TEST_EQUAL(overlays[0].m_isDot, view == View::Roadster, (view));
    TEST_EQUAL(overlays[1].m_form, OverlayForm::Badge, (view));
    TEST(overlays[1].m_isDot, (view));
    TEST_EQUAL(overlays[1].m_textStyle.m_color, 0xFF010203, (view));
    TEST(!overlays[2].m_isDot, (view));
  }
}

UNIT_TEST(MapLabels_OtherWay)
{
  using Line = std::vector<m2::PointD>;
  screen::Screen screen{m2::RectD(0, 0, 200, 200), false /* isRound */, {}, 1};
  m2::PointD const size(40, 20);
  auto const placeOne = [](std::vector<Line> const & parts, m2::PointD const & size, screen::Screen const & screen,
                           std::vector<m2::RectD> const & taken, std::vector<Line> const & lines)
  { return PlaceOtherWayLabels({{parts, size, lines}}, screen, 0 /* panelPx */, {}, taken)[0]; };
  std::vector<Line> const own = {{{100, 0}, {100, 200}}};

  // The middle of what is seen, whatever goes on beyond the screen.
  auto place = placeOne({{{100, -5000}, {100, 200}}}, size, screen, {}, {});
  TEST(place, ());
  TEST_ALMOST_EQUAL_ABS(place->x, 100.0, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(place->y, 100.0, 5.0, ());

  // The controls, what is taken already, and the route's line are kept off.
  screen.m_controls = {m2::RectD(0, 120, 200, 200)};
  place = placeOne(own, size, screen, {}, {});
  TEST(place && place->y <= 110, ());
  place = placeOne(own, size, screen, {m2::RectD(80, 50, 120, 120)}, {});
  TEST(place && place->y <= 40, ());
  place = placeOne(own, size, screen, {}, {{{0, 20}, {200, 20}}});
  TEST(place && place->y >= 30 && place->y <= 110, ());
  // Over a line rather than nowhere.
  TEST(placeOne(own, size, screen, {}, {{{100, 0}, {100, 200}}}), ());

  // Nowhere: all is taken, off the screen, no parts.
  TEST(!placeOne(own, size, screen, {m2::RectD(0, 0, 200, 200)}, {}), ());
  TEST(!placeOne({{{500, 0}, {500, 200}}}, size, screen, {}, {}), ());
  TEST(!placeOne({}, size, screen, {}, {}), ());

  // The longer of two stretches, not one of both.
  place = placeOne({{{50, 20}, {50, 40}}, {{150, 20}, {150, 100}}}, size, screen, {}, {});
  TEST(place && place->x == 150, ());

  // Whole inside a round screen.
  screen = {m2::RectD(0, 0, 200, 200), true /* isRound */, {}, 1};
  place = placeOne({{{30, 0}, {30, 200}}}, size, screen, {}, {});
  TEST(place && std::abs(place->y - 100) < 5, ());
  TEST(!placeOne({{{10, 0}, {10, 200}}}, size, screen, {}, {}), ());

  // Two at one place step aside; one of them alone where there is no room for both.
  screen = {m2::RectD(0, 0, 200, 200), false /* isRound */, {}, 1};
  auto both = PlaceOtherWayLabels({{own, size, {}}, {own, size, {}}}, screen, 0, {}, {});
  // Half a label's height between them.
  TEST(both[0] && both[1] && std::abs(both[0]->y - both[1]->y) >= 30, ());
  TEST(std::abs(both[0]->y - 100) < 35 && std::abs(both[1]->y - 100) < 35, ());
  // Touching rather than one of them.
  screen.m_controls = {m2::RectD(0, 50, 200, 200)};
  both = PlaceOtherWayLabels({{own, size, {}}, {own, size, {}}}, screen, 0, {}, {});
  TEST(both[0] && both[1] && std::abs(both[0]->y - both[1]->y) >= 20, ());
  TEST_LESS(std::abs(both[0]->y - both[1]->y), 30, ());
  screen.m_controls = {m2::RectD(0, 30, 200, 200)};
  both = PlaceOtherWayLabels({{own, size, {}}, {own, size, {}}}, screen, 0, {}, {});
  TEST(both[0] && !both[1], ());
  both = PlaceOtherWayLabels({{{}, size, {}}, {own, size, {}}}, screen, 0, {}, {});
  TEST(!both[0] && both[1], ());
  TEST(PlaceOtherWayLabels({}, screen, 0, {}, {}).empty(), ());
}

// The apps hide a name by this rule: each place given passes it, wherever the user is, else the label is not seen
// though there is room for it.
UNIT_TEST(MapLabels_OtherWayIsShown)
{
  m2::PointD const size(60, 30);
  size_t count = 0;
  for (bool const isRound : {false, true})
  {
    screen::Screen const screen{m2::RectD(0, 0, 400, 400), isRound, {m2::RectD(0, 0, 400, 40)}, 2};
    for (double const panelPx : {0.0, 100.0})
    {
      for (double x = 5; x < 400; x += 15)
      {
        // Down by the side of the screen, aslant, and across under the clock.
        for (std::vector<m2::PointD> const & part :
             {std::vector<m2::PointD>{{x, -50}, {x, 450}}, {{x, 0}, {400 - x, 400}}, {{0, x}, {400, x}}})
        {
          std::optional<m2::PointD> const free = PlaceOtherWayLabels({{{part}, size, {}}}, screen, panelPx, {}, {})[0];
          if (!free)
            continue;
          // The user right there.
          for (auto const & position : {std::optional<m2::PointD>(), free})
          {
            auto const place = PlaceOtherWayLabels({{{part}, size, {}}}, screen, panelPx, position, {})[0];
            if (!place)
              continue;
            ++count;
            m2::RectD const rect(*place - size / 2, *place + size / 2);
            TEST(screen::IsNameWhole({400, 400}, isRound, panelPx, 40, rect), (isRound, panelPx, part, *place));
            TEST(!position || screen::IsNameClearOf(*position, 24, rect), (isRound, panelPx, part, *place));
          }
        }
      }
    }
  }
  TEST_GREATER(count, 100, ());
}

UNIT_TEST(MapLabels_WayName)
{
  FakeMeasurer const measurer;
  struct Watch
  {
    m2::PointF m_size;
    bool m_isRound;
    float m_panel;
  };
  // The smallest and the largest of both watches, where the map follows the position on an outing.
  for (auto const & [size, isRound, panelShare] : {Watch{{384, 384}, true, 0.32f},
                                                   {{480, 480}, true, 0.32f},
                                                   {{324, 394}, false, 0.38f},
                                                   {{410, 502}, false, 0.38f},
                                                   {{384, 384}, true, 0}})
  {
    float const panel = panelShare * size.x;
    Outing const outing{true, {}, size.x - panel, isRound, size};
    auto const anchor = screen::GetFollowedAnchor(m2::PointD(size), isRound, panelShare, true);
    m2::PointF const position(anchor.x * size.x, anchor.y * size.y);
    // The capsule's corners on the screen.
    auto const isInside = [&](PlacedCapsule const & capsule)
    {
      m2::RectF rect = capsule.m_rect;
      rect.Offset(position);
      m2::PointF const far(std::max(size.x / 2 - rect.minX(), rect.maxX() - size.x / 2),
                           std::abs(rect.maxY() - size.y / 2));
      return rect.minX() > panel && rect.maxX() < size.x && rect.maxY() < size.y &&
             (!isRound || far.Length() < size.x / 2);
    };
    auto const place = [&](std::string const & name)
    { return PlaceWayName(name, position, outing, View::NeonBlue, 1, measurer); };

    // A short name is right under the position, its text a twentieth of the screen's height.
    auto const shortName = place("Weg 3");
    TEST(shortName && isInside(*shortName), (size));
    TEST_EQUAL(shortName->m_text.m_center.x, 0, (size));
    TEST_ALMOST_EQUAL_ABS(shortName->m_text.m_center.y, 0.12f * size.y, 1e-3f, (size));
    TEST_ALMOST_EQUAL_ABS(shortName->m_text.m_style.m_fontSize, 0.05f * size.y, 1e-3f, (size));
    TEST_EQUAL(shortName->m_fillColor, GetLook(View::NeonBlue).m_capsule, ());
    TEST_EQUAL(shortName->m_text.m_style.m_color, GetLook(View::NeonBlue).m_capsuleText, ());

    // A name as wide as the free map is cut to it, whatever its length.
    std::string const endless(60, 'w');
    auto const cut = place(endless);
    TEST(cut && isInside(*cut), (size));
    TEST_NOT_EQUAL(cut->m_text.m_text, endless, ());

    // Of the names whole at this place none is cut: the longest is moved aside where the rim is.
    std::string longest;
    for (std::string name = "w"; place(name)->m_text.m_text == name; name += 'w')
      longest = name;
    auto const whole = place(longest);
    TEST(isInside(*whole), (size, longest));
    if (isRound)
      TEST_GREATER(whole->m_rect.SizeX(), 9 * 0.05f * size.y - measurer.Measure("w", 0.05f * size.y).x, (longest));
    if (isRound && panel > 0)
      TEST_LESS(whole->m_text.m_center.x, 0, (longest));
  }

  for (bool const isRound : {true, false})
  {
    Outing const outing{true, {}, 261, isRound, {384, 384}};
    auto const place = [&](m2::PointF const & position)
    { return PlaceWayName("Weg 3", position, outing, View::NeonBlue, 1, measurer); };
    // Low on the screen it goes over the position; nowhere when that is off the map or under the panel.
    auto const over = place({220, 345});
    TEST(over, (isRound));
    TEST_LESS(over->m_text.m_center.y, 0, (isRound));
    TEST(!place({384, 192}), (isRound));
    TEST(!place({60, 192}), (isRound));
    TEST(!place({220, 500}), (isRound));
  }
}

UNIT_TEST(MapLabels_PlacesAhead)
{
  using Kind = AheadKind;
  using Picked = std::vector<bool>;
  // A point the meters east and north of a start in Klagenfurt.
  auto const at = [](double east, double north)
  { return mercator::FromLatLon(46.62 + north / 111320.0, 14.30 + east / (111320.0 * 0.687)); };
  // Out and back by the same street.
  std::vector<m2::PointD> const route = {at(0, 0), at(1000, 0), at(1000, 5), at(0, 5)};
  std::vector<route_ahead::Place> const places = {{Kind::Toilets, at(900, 20)}, {Kind::Water, at(100, 20)},
                                                  {Kind::Water, at(110, -20)},  {Kind::Shelter, at(300, 50)},
                                                  {Kind::Water, at(500, 200)},  // far from the route
                                                  {Kind::Water, at(600, 0)},    {Kind::Toilets, at(120, 0)}};
  PlacesAhead ahead;
  auto const pick = [&] { return ahead.Pick(std::vector(places)); };
  // Without a route all are told.
  TEST(!ahead.Update({}, 0, at(0, 0)), ());
  TEST_EQUAL(pick(), Picked(places.size(), true), ());

  // The nearest three, one tap of the two beside each other.
  TEST(ahead.Update(route, 1, {}), ("Others are told"));
  TEST_EQUAL(pick(), Picked({false, true, false, true, false, false, true}), ());
  // Just passed, still told; then the next ones.
  TEST(!ahead.Update(route, 1, at(110, 0)), ());
  TEST_EQUAL(pick(), Picked({false, true, false, true, false, false, true}), ());
  // Told again until they are picked.
  TEST(ahead.Update(route, 1, at(200, 0)), ());
  TEST(ahead.Update(route, 1, at(204, 0)), ());
  TEST_EQUAL(pick(), Picked({true, false, false, true, false, true, false}), ());
  // A step less than the GPS's is not looked at, whatever the frames.
  size_t const searches = ahead.GetSearchesCount();
  for (int i = 0; i < 10; ++i)
    TEST(!ahead.Update(route, 1, at(205, 0)), ());
  TEST_EQUAL(ahead.GetSearchesCount(), searches, ());
  TEST(!ahead.Update(route, 1, at(210, 0)), ());
  TEST_EQUAL(ahead.GetSearchesCount(), searches + 1, ());
  // One stray position leaves all as it was; off the route any may be needed; back on it the last place holds.
  TEST(!ahead.Update(route, 1, at(200, 50)), ());
  TEST(ahead.Update(route, 1, at(200, 150)), ());
  TEST_EQUAL(pick(), Picked(places.size(), true), ());
  TEST(!ahead.Update(route, 1, at(200, 50)), ("Still off it"));
  TEST(ahead.Update(route, 1, at(200, 0)), ());
  TEST_EQUAL(pick(), Picked({true, false, false, true, false, true, false}), ());
  // To the far end, step by step, and back: the same places come again, in their order there.
  for (double east = 200; east <= 1000; east += 50)
    ahead.Update(route, 1, at(east, 0));
  for (double east = 990; east >= 800; east -= 50)
    ahead.Update(route, 1, at(east, 5));
  TEST_EQUAL(pick(), Picked({false, false, false, true, false, true, true}), ());
  // Another route is followed from its start.
  std::vector<m2::PointD> const another = {at(0, 0), at(1000, 0)};
  ahead.Update(another, 2, {});
  TEST_EQUAL(pick(), Picked({false, true, false, true, false, false, true}), ());
  TEST(ahead.Update({}, 3, {}), ("Cleared"));
  TEST_EQUAL(pick(), Picked(places.size(), true), ());
  ahead.Update(another, 4, {});
  ahead.Reset();
  TEST_EQUAL(pick(), Picked(places.size(), true), ());
  TEST(ahead.Pick({}).empty(), ());

  // A stray position beside the way back of a loop is not its end: back on the way out the places are told again.
  std::vector<m2::PointD> const loop = {at(0, 0), at(1000, 0), at(1000, 50), at(0, 50)};
  for (auto const & [east, north] : {std::pair(100, 0), {110, 38}, {120, 0}})
    ahead.Update(loop, 5, at(east, north));
  TEST_EQUAL(ahead.Pick({{Kind::Water, at(500, 10)}}), Picked({true}), ());

  TEST(IsPlaceBadge(OverlayKind::Water) && IsPlaceBadge(OverlayKind::Shelter), ());
  TEST(!IsPlaceBadge(OverlayKind::Mark) && !IsPlaceBadge(OverlayKind::RoutePoint), ());
}

UNIT_TEST(MapLabels_PeakWithItsHeight)
{
  FakeMeasurer const measurer;
  auto const dress = [&](std::string const & name, std::string const & elevation, float maxWidth = 0)
  {
    auto peak = MakeOverlay(OverlayKind::Peak, name);
    peak.m_elevation = elevation;
    std::vector<Overlay> overlays = {peak};
    DressForOuting(overlays, MakeStyle(maxWidth), measurer);
    TEST_EQUAL(overlays.size(), 1, ());
    TEST_EQUAL(overlays[0].m_text, name, ());
    return overlays[0].m_capsuleText;
  };
  TEST_EQUAL(dress("Dobratsch", "2166 m"), "Dobratsch 2166 m", ());
  TEST_EQUAL(dress("Dobratsch", ""), "Dobratsch", ());
  TEST_EQUAL(dress("", "2166 m"), "2166 m", ());
  TEST_EQUAL(dress("", ""), "", ());
  // 5 pixels a byte: the height whole, the name cut.
  TEST_EQUAL(dress("Dobratsch", "2166 m", 70), "Dobr… 2166 m", ());
}

// Its icon and its name stay on an outing as the map draws them.
UNIT_TEST(MapLabels_PassAsOnTheMap)
{
  FakeMeasurer const measurer;
  std::vector<Overlay> overlays = {MakeOverlay(OverlayKind::Pass, "Gailbergsattel"), MakeOverlay(OverlayKind::Other)};
  DressForOuting(overlays, MakeStyle(), measurer);
  TEST_EQUAL(overlays.size(), 1, ());
  TEST_EQUAL(overlays[0].m_kind, OverlayKind::Pass, ());
  TEST_EQUAL(overlays[0].m_form, OverlayForm::Plain, ());
  TEST_EQUAL(overlays[0].m_symbol, "symbol", ());
  TEST_EQUAL(overlays[0].m_text, "Gailbergsattel", ());
  TEST_EQUAL(overlays[0].m_textOffsetY, 7, ());
}

UNIT_TEST(MapLabels_FitText)
{
  FakeMeasurer const measurer;
  TEST_EQUAL(FitText("Main street", 10, 0, measurer), "Main street", ());
  TEST_EQUAL(FitText("Main street", 10, 55, measurer), "Main street", ());
  TEST_EQUAL(FitText("Main street", 10, 54, measurer), "Main st…", ());
  // No space before the ellipsis.
  TEST_EQUAL(FitText("Main street", 10, 40, measurer), "Main…", ());
  // By characters, not bytes.
  TEST_EQUAL(FitText("Улица", 10, 36, measurer), "Ул…", ());
  TEST_EQUAL(FitText("Main", 10, 1, measurer), "…", ());
}

UNIT_TEST(MapLabels_FollowedWay)
{
  using Ways = std::vector<FollowedWay::Way>;
  auto const choose = [](Ways const & ways, std::optional<std::string> const & last = {})
  { return FollowedWay::Choose(ways, last).value_or("none"); };

  TEST_EQUAL(choose({}), "none", ());
  TEST_EQUAL(choose({}, "A"), "none", ());
  TEST_EQUAL(choose({{"A", 30}}), "none", ("Too far"));
  TEST_EQUAL(choose({{"A", 10}, {"B", 3}}), "B", ());
  // A path without a name has none to tell, though a street with one is near.
  TEST_EQUAL(choose({{"", 0}, {"A", 8}}), "", ());

  // A crossing: the way goes on.
  TEST_EQUAL(choose({{"B", 0}, {"A", 0}}, "A"), "A", ());
  TEST_EQUAL(choose({{"B", 0}, {"A", 4}}, "A"), "A", ());
  TEST_EQUAL(choose({{"B", 0}, {"", 0}}, ""), "", ());
  // Turned into the other street.
  TEST_EQUAL(choose({{"B", 0}, {"A", 8}}, "A"), "B", ());
  // A nameless way beside a street does not hide its name for good.
  TEST_EQUAL(choose({{"B", 0}, {"", 4}}, ""), "B", ());
}
}  // namespace map_labels_tests
