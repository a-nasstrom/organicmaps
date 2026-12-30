#include "testing/testing.hpp"

#include "cpu_render/overlay_placer.hpp"

#include <string>
#include <vector>

namespace overlay_placer_tests
{
using namespace cpu_render;

// Every character is half the font size wide, a line is one font size high.
class FakeMeasurer : public TextMeasurer
{
public:
  m2::PointF Measure(std::string const & text, float fontSize) const override
  {
    return {fontSize * 0.5f * text.size(), fontSize};
  }
};

std::string_view constexpr kAtlasXml = R"(<!DOCTYPE skin>
<root>
 <file height="64" width="64">
  <symbol maxX="20" maxY="20" minX="0" minY="0" name="cafe"/>
  <symbol maxX="60" maxY="30" minX="20" minY="0" name="wide"/>
  <symbol minX="1" name="broken"/>
 </file>
</root>)";

Overlay MakeLabel(m2::PointF const & position, std::string const & text, int32_t priority)
{
  Overlay overlay;
  overlay.m_position = position;
  overlay.m_text = text;
  overlay.m_textStyle.m_fontSize = 10;
  overlay.m_priority = priority;
  return overlay;
}

PlacedOverlays Place(std::vector<Overlay> const & overlays, float scale = 1, m2::PointF offset = {})
{
  static FakeMeasurer const measurer;
  static SymbolAtlas const atlas = []
  {
    SymbolAtlas a;
    TEST(a.Load(kAtlasXml), ());
    return a;
  }();
  return OverlayPlacer(measurer, atlas, 1).Place({{&overlays, scale, offset}}, m2::RectF(0, 0, 200, 200));
}

UNIT_TEST(SymbolAtlas_Load)
{
  SymbolAtlas atlas;
  TEST(atlas.Load(kAtlasXml), ());
  TEST_EQUAL(atlas.GetSymbolsCount(), 2, ());
  auto const * wide = atlas.Find("wide");
  TEST(wide, ());
  TEST_EQUAL(*wide, m2::RectF(20, 0, 60, 30), ());
  TEST(!atlas.Find("broken"), ());
  TEST(!atlas.Find("missing"), ());
  TEST(!SymbolAtlas().Load("<root/>"), ());
}

UNIT_TEST(OverlayPlacer_HigherPriorityWins)
{
  // Both labels are 40x10 and overlap; the more important one is listed last.
  auto const placed = Place({MakeLabel({100, 100}, "Minor!!!", 1), MakeLabel({105, 102}, "Major!!!", 5)});
  TEST_EQUAL(placed.m_texts.size(), 1, ());
  TEST_EQUAL(placed.m_texts[0].m_text, "Major!!!", ());
  TEST_EQUAL(placed.m_texts[0].m_center, m2::PointF(105, 102), ());
}

UNIT_TEST(OverlayPlacer_SeparateLabelsAndOffscreen)
{
  auto const placed =
      Place({MakeLabel({50, 50}, "One", 1), MakeLabel({150, 150}, "Two", 1), MakeLabel({250, 50}, "Off", 9)});
  TEST_EQUAL(placed.m_texts.size(), 2, ());
}

UNIT_TEST(OverlayPlacer_TileTransform)
{
  // A tile drawn at twice its size with its origin at (10, 20).
  auto const placed = Place({MakeLabel({40, 30}, "Label", 1)}, 2, {10, 20});
  TEST_EQUAL(placed.m_texts.size(), 1, ());
  TEST_EQUAL(placed.m_texts[0].m_center, m2::PointF(90, 80), ());
}

UNIT_TEST(OverlayPlacer_LabelsThatAreNoTargets)
{
  // Drawn and keeps its room, but a tap doesn't find it.
  auto letter = MakeLabel({100, 100}, "A", 5);
  letter.m_isTarget = false;
  auto const placed = Place({letter, MakeLabel({50, 50}, "Cafe", 1)});
  TEST_EQUAL(placed.m_texts.size(), 2, ());
  TEST_EQUAL(placed.m_targets.size(), 1, ());
  TEST_EQUAL(placed.m_targets[0].m_name, "Cafe", ());
}

UNIT_TEST(OverlayPlacer_IconWithCaption)
{
  Overlay poi = MakeLabel({100, 100}, "Cafe", 3);
  poi.m_symbol = "cafe";
  poi.m_textOffsetY = 1;
  poi.m_featureId = FeatureID(MwmSet::MwmId(), 7);
  auto placed = Place({poi});
  TEST_EQUAL(placed.m_symbols.size(), 1, ());
  TEST_EQUAL(placed.m_symbols[0].m_rect, m2::RectF(90, 90, 110, 110), ());
  TEST_EQUAL(placed.m_texts.size(), 1, ());
  // Under the icon: icon bottom 110 + offset 1 + half of the text height 5.
  TEST_EQUAL(placed.m_texts[0].m_center, m2::PointF(100, 116), ());

  // A tap may select it: the icon with its caption, at the object's point.
  TEST_EQUAL(placed.m_targets.size(), 1, ());
  TEST_EQUAL(placed.m_targets[0].m_name, "Cafe", ());
  TEST_EQUAL(placed.m_targets[0].m_anchor, m2::PointF(100, 100), ());
  TEST_EQUAL(placed.m_targets[0].m_featureId, poi.m_featureId, ());
  TEST(placed.m_targets[0].m_rect.IsRectInside(placed.m_symbols[0].m_rect), ());
  TEST_GREATER(placed.m_targets[0].m_rect.maxY(), 116, ());

  // A more important label covers the caption but not the icon: the icon stays without its caption.
  placed = Place({poi, MakeLabel({100, 120}, "Street", 10)});
  TEST_EQUAL(placed.m_symbols.size(), 1, ());
  TEST_EQUAL(placed.m_texts.size(), 1, ());
  TEST_EQUAL(placed.m_texts[0].m_text, "Street", ());

  // Unknown icons are dropped, the caption is centered on the point.
  poi.m_symbol = "missing";
  placed = Place({poi});
  TEST(placed.m_symbols.empty(), ());
  TEST_EQUAL(placed.m_texts.size(), 1, ());
  TEST_EQUAL(placed.m_texts[0].m_center, m2::PointF(100, 101), ());
}

UNIT_TEST(OverlayPlacer_AuxTextIsOptional)
{
  Overlay town = MakeLabel({100, 100}, "Town", 5);
  town.m_auxText = "Gorad";
  town.m_auxTextStyle.m_fontSize = 8;
  auto placed = Place({town});
  TEST_EQUAL(placed.m_texts.size(), 2, ());
  TEST_EQUAL(placed.m_texts[1].m_center, m2::PointF(100, 109), ());

  // A more important label covers the second line only.
  placed = Place({town, MakeLabel({100, 113}, "X", 9)});
  TEST_EQUAL(placed.m_texts.size(), 2, ());
  TEST_EQUAL(placed.m_texts[0].m_text, "X", ());
  TEST_EQUAL(placed.m_texts[1].m_text, "Town", ());
}

UNIT_TEST(OverlayPlacer_PathText)
{
  Overlay road = MakeLabel({100, 100}, "Road", 1);
  road.m_isPathText = true;
  road.m_angle = 0.3f;
  road.m_pathLength = 30;
  auto placed = Place({road});
  TEST_EQUAL(placed.m_texts.size(), 1, ());
  TEST_EQUAL(placed.m_texts[0].m_angle, 0.3f, ());
  // Labels along lines are not places to select.
  TEST(placed.m_targets.empty(), ());

  // The text (20 pixels wide) does not fit the part of the road.
  road.m_pathLength = 15;
  TEST(Place({road}).m_texts.empty(), ());
  // It fits when the tile is drawn bigger.
  TEST_EQUAL(Place({road}, 1.5f).m_texts.size(), 1, ());
}

UNIT_TEST(OverlayPlacer_CapsulesAndBadges)
{
  Overlay town = MakeLabel({100, 100}, "Town", 5);
  town.m_form = OverlayForm::Capsule;
  town.m_capsuleText = "To…";
  town.m_fillColor = 0xFF112233;
  town.m_textStyle.m_color = 0xFF445566;
  // Neither the icon nor the second line of the plain label are drawn.
  town.m_symbol = "cafe";
  town.m_auxText = "Gorad";
  auto placed = Place({town});
  TEST(placed.m_symbols.empty() && placed.m_texts.empty() && placed.m_badges.empty(), ());
  TEST_EQUAL(placed.m_capsules.size(), 1, ());
  auto const & capsule = placed.m_capsules.front();
  TEST_EQUAL(capsule.m_text.m_text, "To…", ());
  TEST_EQUAL(capsule.m_text.m_center, m2::PointF(100, 100), ());
  TEST_EQUAL(capsule.m_text.m_style.m_color, 0xFF445566, ());
  TEST_EQUAL(capsule.m_fillColor, 0xFF112233, ());
  // The text, 25 x 10, with room around it.
  TEST_GREATER(capsule.m_rect.SizeX(), 33, ());
  TEST_GREATER(capsule.m_rect.SizeY(), 11, ());
  TEST_EQUAL(placed.m_targets.size(), 1, ());
  TEST_EQUAL(placed.m_targets[0].m_name, "Town", ());
  TEST_EQUAL(placed.m_targets[0].m_rect, capsule.m_rect, ());

  Overlay spring = MakeLabel({100, 105}, "Spring", 4);
  spring.m_kind = OverlayKind::Water;
  spring.m_form = OverlayForm::Badge;
  spring.m_fillColor = 0xFF0000FF;
  // Under the capsule there is no room for it.
  TEST(Place({town, spring}).m_badges.empty(), ());
  placed = Place({town, spring, spring});
  TEST_EQUAL(placed.m_targets.size(), 1, ());

  spring.m_position = {100, 140};
  placed = Place({town, spring});
  TEST_EQUAL(placed.m_badges.size(), 1, ());
  TEST_EQUAL(placed.m_badges[0].m_kind, OverlayKind::Water, ());
  TEST_EQUAL(placed.m_badges[0].m_center, m2::PointF(100, 140), ());
  TEST_EQUAL(placed.m_badges[0].m_fillColor, 0xFF0000FF, ());
  // Smaller than a text.
  TEST_ALMOST_EQUAL_ABS(placed.m_badges[0].m_symbolSize, 6.0f, 1e-3f, ());
  TEST_GREATER(placed.m_badges[0].m_radius, 3, ());
  TEST_LESS(placed.m_badges[0].m_radius, 6, ());
  TEST(!placed.m_badges[0].m_isDot, ());
  // Its name is not drawn but told on a tap.
  TEST_EQUAL(placed.m_targets.size(), 2, ());
  TEST_EQUAL(placed.m_targets[1].m_name, "Spring", ());

  // While the map moves they go with it.
  auto moved = placed;
  moved.Shift({3, -4});
  TEST_EQUAL(moved.m_badges[0].m_center, m2::PointF(103, 136), ());
  TEST_EQUAL(moved.m_capsules[0].m_text.m_center, m2::PointF(103, 96), ());
  TEST_EQUAL(moved.m_targets[0].m_rect, moved.m_capsules[0].m_rect, ());

  // A capsule of nothing is not drawn.
  // Beside a mark's dot.
  town.m_textOffsetX = 7;
  placed = Place({town});
  TEST_ALMOST_EQUAL_ABS(placed.m_capsules[0].m_rect.minX(), 107.0f, 1e-3f, ());
  TEST_ALMOST_EQUAL_ABS(placed.m_capsules[0].m_text.m_center.x, placed.m_capsules[0].m_rect.Center().x, 1e-3f, ());

  town.m_capsuleText.clear();
  placed = Place({town});
  TEST(placed.m_capsules.empty() && placed.m_targets.empty(), ());
}

// A badge's width at least between two badges.
UNIT_TEST(OverlayPlacer_BadgesApart)
{
  auto const place = [](float distance)
  {
    Overlay first = MakeLabel({100, 100}, "First", 5);
    first.m_kind = OverlayKind::Water;
    first.m_form = OverlayForm::Badge;
    first.m_isDot = true;
    Overlay second = first;
    second.m_position.x += distance;
    second.m_priority = 4;
    return Place({second, first});
  };
  auto const alone = place(0);
  TEST_EQUAL(alone.m_badges.size(), 1, ());
  TEST(alone.m_badges[0].m_isDot, ());
  float const width = 2 * alone.m_badges[0].m_radius;
  TEST_EQUAL(place(1.9f * width).m_badges.size(), 1, ());
  TEST_EQUAL(place(1.9f * width).m_targets.size(), 1, ());
  TEST_EQUAL(place(2.1f * width).m_badges.size(), 2, ());
}

// With an icon it is the icon, in its size, and its name is only told on a tap.
UNIT_TEST(OverlayPlacer_IconBadge)
{
  Overlay spring = MakeLabel({100, 100}, "Spring", 5);
  spring.m_form = OverlayForm::Badge;
  spring.m_symbol = "cafe";
  auto placed = Place({spring});
  TEST(placed.m_badges.empty() && placed.m_texts.empty(), ());
  TEST_EQUAL(placed.m_symbols.size(), 1, ());
  TEST_EQUAL(placed.m_symbols[0].m_name, "cafe", ());
  TEST_EQUAL(placed.m_symbols[0].m_rect, m2::RectF(90, 90, 110, 110), ());
  TEST_EQUAL(placed.m_targets.size(), 1, ());
  TEST_EQUAL(placed.m_targets[0].m_name, "Spring", ());

  // A badge's width at least between two of them.
  auto other = spring;
  other.m_priority = 4;
  other.m_position.x = 138;
  TEST_EQUAL(Place({other, spring}).m_symbols.size(), 1, ());
  other.m_position.x = 142;
  TEST_EQUAL(Place({other, spring}).m_symbols.size(), 2, ());
}

UNIT_TEST(OverlayPlacer_TakenRect)
{
  FakeMeasurer const measurer;
  std::vector<Overlay> const overlays = {MakeLabel({100, 100}, "Under", 5), MakeLabel({100, 150}, "Free", 5)};
  auto const placed = OverlayPlacer(measurer, SymbolAtlas(), 1)
                          .Place({{&overlays, 1, {}}}, m2::RectF(0, 0, 200, 200), {m2::RectF(80, 90, 120, 110)});
  TEST_EQUAL(placed.m_texts.size(), 1, ());
  TEST_EQUAL(placed.m_texts[0].m_text, "Free", ());

  // The route's finish stays also there.
  auto finish = MakeLabel({100, 100}, "Finish", 6);
  finish.m_kind = OverlayKind::RoutePoint;
  std::vector<Overlay> const withFinish = {overlays[0], finish, overlays[1]};
  auto const placedFinish =
      OverlayPlacer(measurer, SymbolAtlas(), 1)
          .Place({{&withFinish, 1, {}}}, m2::RectF(0, 0, 200, 200), {m2::RectF(80, 90, 120, 110)});
  TEST_EQUAL(placedFinish.m_texts.size(), 2, ());
  TEST_EQUAL(placedFinish.m_texts[0].m_text, "Finish", ());
  TEST_EQUAL(placedFinish.m_texts[1].m_text, "Free", ());
}

// A mark drawn apart keeps its place from the labels, and is itself none of them.
UNIT_TEST(OverlayPlacer_TakenByMark)
{
  Overlay mark;
  mark.m_position = {100, 100};
  mark.m_priority = 6;
  mark.m_takenRadius = 10;
  auto const placed = Place({MakeLabel({100, 100}, "Under", 5), mark, MakeLabel({100, 150}, "Free", 5)});
  TEST_EQUAL(placed.m_texts.size(), 1, ());
  TEST_EQUAL(placed.m_texts[0].m_text, "Free", ());
  TEST_EQUAL(placed.m_targets.size(), 1, ());
}
}  // namespace overlay_placer_tests
