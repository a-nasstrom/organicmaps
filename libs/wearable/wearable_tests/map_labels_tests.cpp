#include "testing/testing.hpp"

#include "wearable/map_labels.hpp"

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
    if (form == OverlayForm::Badge)
      TEST_EQUAL(DebugPrint(GetBadgeSymbol(kind)), DebugPrint(kind), ());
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
      TEST_EQUAL(overlay.m_fillColor, look.m_badge, (overlay.m_kind));
      TEST_EQUAL(overlay.m_textStyle.m_color, look.m_badgeSymbol, (overlay.m_kind));
      break;
    }
  }
}

// Roadster's badges are dots; the route's points stay in the form they came in.
UNIT_TEST(MapLabels_Dots)
{
  FakeMeasurer const measurer;
  for (auto const view : {View::Light, View::Dark, View::NeonBlue, View::Roadster})
  {
    std::vector<Overlay> overlays = {MakeOverlay(OverlayKind::Water), MakeOverlay(OverlayKind::RoutePoint),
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

UNIT_TEST(MapLabels_WayNamePlace)
{
  OutingStyle const style{View::NeonBlue, 24, 288};
  float constexpr kOffset = 52;
  m2::PointF const size(384, 384);
  // Guided, in the middle and beside a panel, on the round and the rectangular screen: under the position.
  for (bool const isRound : {true, false})
  {
    for (m2::PointF const & position : {m2::PointF(192, 250), m2::PointF(253, 238), m2::PointF(192, 288)})
    {
      auto const place = GetWayNamePlace(position, size, isRound, kOffset, style);
      TEST(place, (position));
      TEST_EQUAL(place->m_offsetY, kOffset, (isRound, position));
      TEST_LESS_OR_EQUAL(place->m_maxWidthPx, style.m_maxCapsuleWidthPx, ());
      if (!isRound)
        continue;
      // Its lower corners are inside the rim.
      m2::PointF const corner(std::abs(position.x - 192) + place->m_maxWidthPx / 2, position.y + kOffset + 18 - 192);
      TEST_LESS(corner.Length(), 192, (position));
    }
  }
  // Low on the screen it goes over the position; nowhere when that is at the edge.
  for (bool const isRound : {true, false})
  {
    auto const place = GetWayNamePlace({192, 340}, size, isRound, kOffset, style);
    TEST(place, (isRound));
    TEST_EQUAL(place->m_offsetY, -kOffset, (isRound));
  }
  TEST(!GetWayNamePlace({384, 192}, size, true, kOffset, style), ());
  TEST(!GetWayNamePlace({-50, 192}, size, false, kOffset, style), ());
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
  // Without a route all are told.
  ahead.Update({}, at(0, 0));
  TEST_EQUAL(ahead.Pick(places), Picked(places.size(), true), ());

  // The nearest three, one tap of the two beside each other.
  ahead.Update(route, {});
  TEST_EQUAL(ahead.Pick(places), Picked({false, true, false, true, false, false, true}), ());
  // Just passed, still told; then the next ones.
  ahead.Update(route, at(110, 0));
  TEST_EQUAL(ahead.Pick(places), Picked({false, true, false, true, false, false, true}), ());
  ahead.Update(route, at(200, 0));
  TEST_EQUAL(ahead.Pick(places), Picked({true, false, false, true, false, true, false}), ());
  // Off the route the last place on it holds.
  ahead.Update(route, at(200, 500));
  TEST_EQUAL(ahead.Pick(places), Picked({true, false, false, true, false, true, false}), ());
  // To the far end, step by step, and back: the same places come again, in their order there.
  for (double east = 200; east <= 1000; east += 50)
    ahead.Update(route, at(east, 0));
  for (double east = 990; east >= 800; east -= 50)
    ahead.Update(route, at(east, 5));
  TEST_EQUAL(ahead.Pick(places), Picked({false, false, false, true, false, true, true}), ());
  // Another route is followed from its start.
  std::vector<m2::PointD> const another = {at(0, 0), at(1000, 0)};
  ahead.Update(another, {});
  TEST_EQUAL(ahead.Pick(places), Picked({false, true, false, true, false, false, true}), ());
  ahead.Reset();
  TEST_EQUAL(ahead.Pick(places), Picked(places.size(), true), ());
  TEST(ahead.Pick({}).empty(), ());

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

UNIT_TEST(MapLabels_WayCapsule)
{
  FakeMeasurer const measurer;
  auto const capsule = MakeWayCapsule("Main street", {100, 50}, MakeStyle(40), measurer);
  TEST_EQUAL(capsule.m_text.m_text, "Main…", ());
  TEST_EQUAL(capsule.m_text.m_center, m2::PointF(100, 50), ());
  TEST_EQUAL(capsule.m_fillColor, GetLook(View::NeonBlue).m_capsule, ());
  TEST_EQUAL(capsule.m_text.m_style.m_color, GetLook(View::NeonBlue).m_capsuleText, ());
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
