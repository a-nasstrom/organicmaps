#include "testing/testing.hpp"

#include "wearable/map_labels.hpp"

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
  return {GetLook(View::NeonBlue), 10, maxWidth};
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
