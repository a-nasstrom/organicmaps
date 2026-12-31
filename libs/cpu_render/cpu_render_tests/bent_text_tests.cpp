#include "testing/testing.hpp"

#include "cpu_render/bent_text.hpp"
#include "cpu_render/overlay_placer.hpp"

#include "base/string_utils.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

namespace bent_text_tests
{
using namespace cpu_render;

float constexpr kPi = std::numbers::pi_v<float>;
float constexpr kFontSize = 20;
std::string const kName = "Auenstraße";  // 100 pixels

// Every character is half the font size wide, a line is one font size high.
class FakeMeasurer : public TextMeasurer
{
public:
  m2::PointF Measure(std::string const & text, float fontSize) const override
  {
    return {fontSize * 0.5f * strings::MakeUniString(text).size(), fontSize};
  }
};

using Line = std::vector<m2::PointF>;

std::optional<BentText> Bend(Line const & line, std::string const & text = kName)
{
  return BendText(FakeMeasurer(), text, kFontSize, line);
}

// Of a circle, the turn of the whole in degrees; from left to right, bent up in the middle.
Line MakeArc(float length, float degrees, float phase = 0)
{
  float const turn = degrees * kPi / 180;
  float const radius = length / turn;
  Line line;
  for (int i = 0; i <= 40; ++i)
  {
    float const a = turn * (i / 40.0f - 0.5f) + phase;
    line.emplace_back(200 + radius * std::sin(a), 200 + radius * (1 - std::cos(a)));
  }
  return line;
}

m2::PointF Turn(m2::PointF const & p, float angle)
{
  float const c = std::cos(angle), s = std::sin(angle);
  return {p.x * c - p.y * s, p.x * s + p.y * c};
}

Line Turn(Line line, float angle)
{
  for (auto & p : line)
    p = m2::PointF(200, 200) + Turn(p - m2::PointF(200, 200), angle);
  return line;
}

// Where a letter is on the screen.
m2::PointF GetPlace(BentText const & text, PlacedLetter const & letter)
{
  return text.m_center + Turn(letter.m_offset, text.m_angle);
}

float GetTurn(BentText const & text, float & step)
{
  float turn = 0;
  step = 0;
  for (size_t i = 1; i < text.m_letters.size(); ++i)
  {
    float const d = std::abs(text.m_letters[i].m_angle - text.m_letters[i - 1].m_angle);
    turn += d;
    step = std::max(step, d);
  }
  return turn * 180 / kPi;
}

float GetDistance(m2::PointF const & p, Line const & line)
{
  float best = 1e6;
  for (size_t i = 1; i < line.size(); ++i)
    for (int k = 0; k <= 20; ++k)
      best = std::min(best, static_cast<float>(p.Length(line[i - 1] + (line[i] - line[i - 1]) * (k / 20.0f))));
  return best;
}

UNIT_TEST(BentText_GentleBend)
{
  auto const line = MakeArc(140, 50);
  auto const bent = Bend(line);
  TEST(bent, ());
  TEST_EQUAL(bent->m_letters.size(), 10, ());
  TEST_NOT_EQUAL(bent->m_bend.m_bow, 0, ());
  TEST_EQUAL(bent->m_bend.m_twist, 0, ());
  TEST_ALMOST_EQUAL_ABS(bent->m_angle, 0.0f, 1e-3f, ());
  for (size_t i = 0; i < 10; ++i)
  {
    auto const & letter = bent->m_letters[i];
    TEST_LESS(GetDistance(GetPlace(*bent, letter), line), 1.5f, (i));
    if (i > 0)
    {
      // Evenly spaced, each turned a little more than the one before it.
      auto const & last = bent->m_letters[i - 1];
      TEST_ALMOST_EQUAL_ABS(static_cast<float>(letter.m_offset.Length(last.m_offset)), 10.0f, 0.5f, (i));
      TEST_GREATER(letter.m_angle, last.m_angle, (i));
    }
  }
  float step = 0;
  // 10 letters take 9 tenths of 50 * 100 / 140 degrees.
  TEST_ALMOST_EQUAL_ABS(GetTurn(*bent, step), 32.0f, 2.0f, ());
}

UNIT_TEST(BentText_Limits)
{
  // Too much turn along the name.
  float step = 0;
  auto const most = Bend(MakeArc(110, 80));
  TEST(most, ());
  TEST_ALMOST_EQUAL_ABS(GetTurn(*most, step), 60.0f, 3.0f, ());
  TEST(!Bend(MakeArc(110, 100)), ());
  // A small circle: not so much turn in all, too much between two letters.
  TEST(Bend(MakeArc(60, 60), "ABCD"), ());
  TEST(!Bend(MakeArc(50, 80), "ABCD"), ());
  // A sharp corner under the name, but not a slight one, which the curve rounds.
  TEST(!Bend({{0, 0}, {80, 0}, {80, 80}}), ());
  TEST(!Bend({{0, 0}, {80, 0}, {120, 70}}), ());
  TEST(Bend({{0, 0}, {80, 0}, {158, 20}}), ());
  // A loop and a hairpin.
  TEST(!Bend(MakeArc(120, 350)), ());
  TEST(!Bend({{0, 0}, {90, 0}, {90, 10}, {0, 10}}), ());
  // Longer than the road.
  TEST(!Bend(MakeArc(99, 30)), ());
  TEST(!Bend({{0, 0}}), ());
  TEST(!Bend({}), ());
}

UNIT_TEST(BentText_SShape)
{
  auto const makeS = [](float height)
  {
    Line line;
    for (int i = 0; i <= 40; ++i)
      line.emplace_back(100 + 3 * i, 200 + height * std::sin((i - 20) / 20.0f * kPi));
    return line;
  };
  auto const bent = Bend(makeS(3.5f));
  TEST(bent, ());
  TEST_NOT_EQUAL(bent->m_bend.m_twist, 0, ());
  float step = 0;
  TEST_LESS(GetTurn(*bent, step), 70.0f, ());
  TEST(!Bend(makeS(14)), ("Its turns to both sides are counted"));
}

UNIT_TEST(BentText_JagsAreSmoothed)
{
  auto line = MakeArc(140, 40);
  auto const smooth = Bend(line);
  for (size_t i = 0; i < line.size(); ++i)
    line[i].y += i % 2 ? 2 : -2;
  auto const jagged = Bend(line);
  TEST(smooth && jagged, ());
  float step = 0;
  GetTurn(*jagged, step);
  // Neighbour segments of the line turn by some 100 degrees.
  TEST_LESS(step * 180 / kPi, 8.0f, ());

  for (size_t i = 0; i < line.size(); ++i)
    line[i].y += i % 2 ? 8 : -8;
  TEST(!Bend(line), ("The road leaves the letters"));
}

UNIT_TEST(BentText_ReadsRightAtAnyTurn)
{
  for (auto const & line : {MakeArc(130, 45), MakeArc(130, 45, 0.3f)})
  {
    auto const north = Bend(line);
    TEST(north, ());
    size_t flips = 0;
    std::optional<BentText> last;
    for (int degrees = 0; degrees <= 360; ++degrees)
    {
      float const angle = degrees * kPi / 180;
      auto const bent = Bend(Turn(line, angle));
      TEST(bent, (degrees));
      TEST(bent->m_angle > -kPi / 2 && bent->m_angle <= kPi / 2, (degrees, bent->m_angle));
      // Its place turns with the map, its shape is the same but for the rounding, or that of the line read from its
      // end.
      auto const center = m2::PointF(200, 200) + Turn(north->m_center - m2::PointF(200, 200), angle);
      TEST_LESS(bent->m_center.Length(center), 0.05, (degrees));
      TEST_LESS_OR_EQUAL(std::abs(std::abs(bent->m_bend.m_bow) - std::abs(north->m_bend.m_bow)), 1, (degrees));
      TEST_LESS_OR_EQUAL(std::abs(bent->m_bend.m_twist - north->m_bend.m_twist), 1, (degrees));
      if (last)
      {
        float const turned = std::abs(bent->m_angle - last->m_angle);
        // As a straight name: over the vertical, and nowhere else.
        bool const isFlip = turned > 0.1f;
        flips += isFlip;
        TEST_EQUAL(isFlip, (bent->m_bend.m_bow > 0) != (last->m_bend.m_bow > 0), (degrees));
        if (isFlip)
          TEST(std::abs(std::abs(last->m_angle) - kPi / 2) < 0.02f, (degrees, last->m_angle));
      }
      last = bent;
    }
    TEST_EQUAL(flips, 2, ());
  }
}

// Else a name that hangs almost upright comes and goes as the map is turned.
UNIT_TEST(BentText_SameLimitsFromBothEnds)
{
  // Wide letters at one end of the name, more bend at one end of the road.
  class Measurer : public TextMeasurer
  {
  public:
    m2::PointF Measure(std::string const & text, float fontSize) const override
    {
      size_t const wide = std::ranges::count(text, 'W');
      return {fontSize * (0.9f * wide + 0.3f * (text.size() - wide)), fontSize};
    }
  } const measurer;
  size_t fits = 0;
  int constexpr kBends = 160;
  for (int k = 0; k < kBends; ++k)
  {
    Line line;
    for (int i = 0; i <= 40; ++i)
    {
      float const t = i / 40.0f;
      line.emplace_back(100 + 130 * t, 200 + k * t * t * t);
    }
    bool const isFit = BendText(measurer, "WWWiiiiiii", kFontSize, line).has_value();
    fits += isFit;
    TEST_EQUAL(isFit, BendText(measurer, "WWWiiiiiii", kFontSize, Turn(line, kPi)).has_value(), (k));
  }
  TEST(fits > 0 && fits < kBends, (fits));
}

UNIT_TEST(BentText_Letters)
{
  using Letters = std::vector<std::string>;
  TEST_EQUAL(SplitLetters("Straße"), Letters({"S", "t", "r", "a", "ß", "e"}), ());
  TEST_EQUAL(SplitLetters("Ёй"), Letters({"Ё", "й"}), ());
  // Letters with separate marks: e and an acute, и and a breve.
  TEST_EQUAL(SplitLetters("e\xCC\x81t"), Letters({"e\xCC\x81", "t"}), ());
  TEST_EQUAL(SplitLetters("и\xCC\x86"), Letters({"и\xCC\x86"}), ());

  for (auto const * text :
       {"Auenstraße", "Rue de l’Église", "вуліца Якуба Коласа", "Οδός", "東京通り", "세종대로", "12"})
    TEST(HasSeparateLetters(text), (text));
  for (auto const * text : {"شارع الحمرا", "רחוב", "خیابان", "मार्ग", "ถนน",
                            "A\xE2\x80\x8F"
                            "1"})
    TEST(!HasSeparateLetters(text), (text));

  // The space takes its place, but nothing is drawn for it.
  auto const bent = Bend(MakeArc(140, 40), "Bad Weg");
  TEST(bent, ());
  TEST_EQUAL(bent->m_letters.size(), 6, ());
  TEST_ALMOST_EQUAL_ABS(bent->m_letters[3].m_offset.x - bent->m_letters[2].m_offset.x, 20.0f, 0.5f, ());
}

UNIT_TEST(BentText_GentlePart)
{
  // A straight beginning, then a hairpin and a gentle end.
  Line line = {{0, 100}, {60, 100}, {60, 110}, {0, 110}, {0, 120}};
  for (int i = 1; i <= 40; ++i)
    line.emplace_back(5.0f * i, 120 + 0.005f * 25 * i * i / 10);
  NameLengths const lengths = {60, 100, 150};
  auto const anywhere = [](m2::PointF const &) { return true; };
  auto const part = FindGentlePart(line, lengths, 5, {0, 100}, anywhere);
  TEST(part, ());
  TEST_GREATER(part->m_center.y, 119, ());
  TEST_LESS_OR_EQUAL(part->m_length, 150.1f, ());
  TEST_GREATER_OR_EQUAL(part->m_length, 100, ());
  // The center is the middle of what is kept.
  float length = 0, before = 0;
  for (size_t i = 1; i < part->m_line.size(); ++i)
    length += part->m_line[i].Length(part->m_line[i - 1]);
  TEST_ALMOST_EQUAL_ABS(length, part->m_length, 0.1f, ());
  for (size_t i = 1; i < part->m_line.size() && part->m_line[i].x < part->m_center.x; ++i)
    before += part->m_line[i].Length(part->m_line[i - 1]);
  TEST_LESS_OR_EQUAL(before, length / 2 + 0.1f, ());

  auto const only = FindGentlePart(line, lengths, 5, {0, 100}, [](m2::PointF const & p) { return p.x > 120; });
  TEST(only && only->m_center.x > 120, ());
  TEST(!FindGentlePart(line, lengths, 5, {0, 100}, [](m2::PointF const &) { return false; }), ());
  TEST(!FindGentlePart({{0, 0}, {50, 0}}, lengths, 5, {0, 0}, anywhere), ("Too short"));
  TEST(!FindGentlePart(MakeArc(100, 350), lengths, 5, {200, 200}, anywhere), ("A loop"));
  // Shorter than usual, but the name may be narrow: its middle.
  auto const small = FindGentlePart({{0, 0}, {70, 0}}, lengths, 5, {0, 0}, anywhere);
  TEST(small, ());
  TEST_ALMOST_EQUAL_ABS(small->m_center.x, 35.0f, 0.1f, ());
  TEST_ALMOST_EQUAL_ABS(small->m_length, 70.0f, 0.1f, ());
}

Overlay MakeBent(Line const & line, std::string const & text = kName)
{
  Overlay overlay;
  overlay.m_kind = OverlayKind::Way;
  overlay.m_isPathText = true;
  overlay.m_text = text;
  overlay.m_textStyle.m_fontSize = kFontSize;
  overlay.m_bend = line;
  overlay.m_position = line[line.size() / 2];
  for (size_t i = 1; i < line.size(); ++i)
    overlay.m_pathLength += line[i].Length(line[i - 1]);
  overlay.m_priority = 100;
  return overlay;
}

Overlay MakeStraight(m2::PointF const & position, std::string const & text)
{
  Overlay overlay;
  overlay.m_kind = OverlayKind::Way;
  overlay.m_isPathText = true;
  overlay.m_text = text;
  overlay.m_textStyle.m_fontSize = kFontSize;
  overlay.m_position = position;
  overlay.m_angle = 0.1f;
  overlay.m_pathLength = 1000;
  return overlay;
}

OverlaySource Source(std::vector<Overlay> const & overlays)
{
  return {&overlays, 1, {0, 0}};
}

PlacedOverlays Place(std::vector<OverlaySource> const & sources)
{
  static FakeMeasurer const measurer;
  static SymbolAtlas const atlas;
  return OverlayPlacer(measurer, atlas, 1).Place(sources, m2::RectF(0, 0, 400, 400));
}

UNIT_TEST(BentText_PlacedAfterAllOthers)
{
  auto const line = MakeArc(130, 40);
  // Of the highest priority, it still gives way to a straight name on it, but not to one beside it.
  std::vector<Overlay> overlays = {MakeBent(line), MakeStraight({200, 200}, "Weg")};
  auto placed = Place({Source(overlays)});
  TEST_EQUAL(placed.m_texts.size(), 1, ());
  TEST_EQUAL(placed.m_texts[0].m_text, "Weg", ());

  overlays[1].m_position = {200, 240};
  placed = Place({Source(overlays)});
  TEST_EQUAL(placed.m_texts.size(), 2, ());
  TEST(placed.m_texts[0].m_letters.empty(), ());
  auto const & bent = placed.m_texts[1];
  TEST_EQUAL(bent.m_text, kName, ());
  TEST_EQUAL(bent.m_letters.size(), 10, ());
  TEST_NOT_EQUAL(bent.m_angle, 0, ("It lies on the map"));
  TEST(placed.m_targets.empty(), ());

  // By its letters, not by one box around the bend: a name inside of it is no obstacle.
  overlays = {MakeBent(MakeArc(110, 50)), MakeStraight({200, 231}, "O")};
  TEST_EQUAL(Place({Source(overlays)}).m_texts.size(), 2, ());

  // Its road has a straight name near.
  overlays = {MakeBent(line), MakeStraight({200, 300}, kName)};
  TEST_EQUAL(Place({Source(overlays)}).m_texts.size(), 1, ());
  overlays = {MakeBent(line), MakeStraight({200, 300}, "Bahnweg")};
  TEST_EQUAL(Place({Source(overlays)}).m_texts.size(), 2, ());
}

// Else the name jumps to the bend and back as its neighbours come and go on a turned map.
UNIT_TEST(BentText_NotInsteadOfHiddenStraight)
{
  Overlay icon = MakeStraight({200, 300}, "Icon");
  icon.m_priority = 1;
  std::vector<Overlay> overlays = {MakeBent(MakeArc(130, 40)), MakeStraight({200, 300}, kName), icon};
  auto placed = Place({Source(overlays)});
  TEST_EQUAL(placed.m_texts.size(), 1, ());
  TEST_EQUAL(placed.m_texts[0].m_text, "Icon", ());

  // Out of the screen.
  overlays[1].m_position = {200, 410};
  overlays.pop_back();
  TEST(Place({Source(overlays)}).m_texts.empty(), ());

  // Too short for the name, it is no place for it.
  overlays[1].m_pathLength = 50;
  TEST_EQUAL(Place({Source(overlays)}).m_texts.size(), 1, ());
}

// As the straight ones: the better place of a road is its place, seen or not.
UNIT_TEST(BentText_NotInsteadOfHiddenBend)
{
  auto const lower = MakeArc(130, 40);
  auto upper = lower;
  for (auto & p : upper)
    p.y -= 80;
  std::vector<Overlay> overlays = {MakeBent(lower), MakeBent(upper)};
  overlays[0].m_priority = 101;
  auto placed = Place({Source(overlays)});
  TEST_EQUAL(placed.m_texts.size(), 1, ());
  TEST_GREATER(placed.m_texts[0].m_center.y, 180, ());

  // Hidden by another name.
  overlays.push_back(MakeStraight({200, 200}, "Weg"));
  placed = Place({Source(overlays)});
  TEST_EQUAL(placed.m_texts.size(), 1, ());
  TEST_EQUAL(placed.m_texts[0].m_text, "Weg", ());
  overlays.pop_back();

  // Out of the screen.
  TEST(Place({{&overlays, 1, {0, 210}}}).m_texts.empty(), ());
  overlays.erase(overlays.begin());
  TEST_EQUAL(Place({{&overlays, 1, {0, 210}}}).m_texts.size(), 1, ());

  // The name can't be on the first one: too sharp.
  overlays.insert(overlays.begin(), MakeBent({{120, 200}, {200, 200}, {200, 280}}));
  overlays[0].m_priority = 101;
  TEST_EQUAL(Place({Source(overlays)}).m_texts.size(), 1, ());
}

UNIT_TEST(BentText_OneNameInTwoTiles)
{
  // Halves of a road in two tiles, or the same road in two maps at their border.
  Line const all = MakeArc(260, 60);
  std::vector<Overlay> const left = {MakeBent(Line(all.begin(), all.begin() + 21))};
  std::vector<Overlay> const right = {MakeBent(Line(all.begin() + 20, all.end()))};
  TEST_EQUAL(Place({Source(left)}).m_texts.size(), 1, ());
  TEST_EQUAL(Place({Source(right)}).m_texts.size(), 1, ());
  TEST_EQUAL(Place({Source(left), Source(right)}).m_texts.size(), 1, ());
  TEST_EQUAL(Place({Source(left), Source(left)}).m_texts.size(), 1, ());
}

UNIT_TEST(BentText_MovesAsOnePiece)
{
  std::vector<Overlay> const overlays = {MakeBent(MakeArc(130, 45))};
  auto placed = Place({Source(overlays)});
  TEST_EQUAL(placed.m_texts.size(), 1, ());
  auto const before = placed.m_texts[0];
  placed.Shift({10, -5});
  // As a zoom by the crown and a turn of the map between two layouts.
  placed.Move([](m2::PointF const & p) { return Turn(p * 1.3f, 0.5f); });
  auto const & after = placed.m_texts[0];
  TEST(after.m_center.EqualDxDy(Turn((before.m_center + m2::PointF(10, -5)) * 1.3f, 0.5f), 1e-2f), ());
  TEST_EQUAL(after.m_letters.size(), before.m_letters.size(), ());
  for (size_t i = 0; i < before.m_letters.size(); ++i)
  {
    TEST_EQUAL(after.m_letters[i].m_offset, before.m_letters[i].m_offset, ());
    TEST_EQUAL(after.m_letters[i].m_angle, before.m_letters[i].m_angle, ());
  }

  // Drawn in a tile twice as big, the letters are of the same size and the bend is gentler.
  auto const closer = Place({{&overlays, 1.4f, {-80, -80}}});
  TEST_EQUAL(closer.m_texts.size(), 1, ());
  TEST_LESS(std::abs(closer.m_texts[0].m_bend.m_bow), std::abs(before.m_bend.m_bow), ());
}

UNIT_TEST(BentText_AsGoodAsStraight)
{
  std::vector<Overlay> const overlays = {MakeBent({{100, 200}, {150, 200.3f}, {260, 200}})};
  auto const placed = Place({Source(overlays)});
  TEST_EQUAL(placed.m_texts.size(), 1, ());
  TEST(placed.m_texts[0].m_letters.empty(), ());
  TEST(placed.m_texts[0].m_bend == TextBend(), ());
  TEST_NOT_EQUAL(placed.m_texts[0].m_angle, 0, ());
}
}  // namespace bent_text_tests
