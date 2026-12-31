#include "cpu_render/bent_text.hpp"

#include "cpu_render/overlay_placer.hpp"

#include "base/string_utils.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

namespace cpu_render
{
namespace
{
float constexpr kPi = std::numbers::pi_v<float>;
// Between neighbour letters, a bit stricter than the phone's 15.
float constexpr kMaxLetterTurn = 12 * kPi / 180;
// Of all turns along a name, to either side.
float constexpr kMaxTurn = 70 * kPi / 180;
// The road may leave the curve by this share of the font's size: the letters still lie on it.
float constexpr kMaxOffRoad = 0.35f;
// Steps of a bend's shape in the font's size, about a pixel.
float constexpr kBendStep = 1 / 16.0f;

// Looking for the place: jags add to the turn there, the name's own curve is checked later.
float constexpr kMaxLineTurn = 2 * kMaxTurn;
// A name's length away is as bad as this much more of turn.
float constexpr kAwayTurn = 0.1f;

// Points along the line by the distance from its start.
class Walker
{
public:
  explicit Walker(std::vector<m2::PointF> const & line) : m_line(line), m_passed(line.size())
  {
    for (size_t i = 1; i < line.size(); ++i)
      m_passed[i] = m_passed[i - 1] + static_cast<float>(line[i].Length(line[i - 1]));
  }

  float GetLength() const { return m_passed.empty() ? 0 : m_passed.back(); }

  // The first point farther than the distance.
  size_t GetNext(float distance) const
  {
    auto const it = std::upper_bound(m_passed.begin(), m_passed.end(), distance);
    return std::clamp<size_t>(it - m_passed.begin(), 1, m_passed.size() - 1);
  }

  m2::PointF GetPoint(float distance) const
  {
    size_t const i = GetNext(distance);
    float const length = m_passed[i] - m_passed[i - 1];
    if (length == 0)
      return m_line[i];
    float const share = std::clamp((distance - m_passed[i - 1]) / length, 0.0f, 1.0f);
    return m_line[i - 1] + (m_line[i] - m_line[i - 1]) * share;
  }

  std::vector<m2::PointF> Cut(float from, float to) const
  {
    std::vector<m2::PointF> part{GetPoint(from)};
    for (size_t i = GetNext(from); i < m_line.size() && m_passed[i] < to; ++i)
      part.push_back(m_line[i]);
    part.push_back(GetPoint(to));
    return part;
  }

private:
  std::vector<m2::PointF> const & m_line;
  std::vector<float> m_passed;
};

bool IsCombining(strings::UniChar c)
{
  return (c >= 0x300 && c <= 0x36F) || (c >= 0x483 && c <= 0x489);
}

// y = bow * (t² - 1/3) + twist * (t³ - t) over the chord, x = halfChord * t, t from -1 to 1: its ends are level and its
// middle is that of the road.
struct Curve
{
  float GetY(float t) const { return m_bow * (t * t - 1 / 3.0f) + m_twist * (t * t * t - t); }
  float GetAngle(float t) const { return std::atan((2 * m_bow * t + m_twist * (3 * t * t - 1)) / m_halfChord); }

  float m_bow;
  float m_twist;
  float m_halfChord;
};

// Of the curve of this length; the slopes are small, the square of theirs is enough.
std::optional<Curve> MakeCurve(TextBend const & bend, float fontSize, float length)
{
  float const bow = bend.m_bow * kBendStep * fontSize;
  float const twist = bend.m_twist * kBendStep * fontSize;
  float const slopes = (8 * bow * bow) / 3 + (8 * twist * twist) / 5;
  float const d = length * length - 4 * slopes;
  if (d <= 0)
    return {};
  return Curve{bow, twist, (length + std::sqrt(d)) / 4};
}

float ToReadable(float angle)
{
  if (angle > kPi / 2)
    return angle - kPi;
  return angle <= -kPi / 2 ? angle + kPi : angle;
}

std::optional<int8_t> ToSteps(float value, float fontSize)
{
  float const steps = std::round(value / (kBendStep * fontSize));
  if (std::abs(steps) > std::numeric_limits<int8_t>::max())
    return {};
  return static_cast<int8_t>(steps);
}

// The letters along the curve; none if it turns too much for them.
std::optional<std::vector<PlacedLetter>> PlaceLetters(TextMeasurer const & measurer, std::string const & text,
                                                      float fontSize, float width, Curve const & curve)
{
  // The length of the curve up to its points.
  size_t constexpr kSteps = 32;
  auto const toT = [](float step) { return 2 * step / kSteps - 1; };
  std::array<float, kSteps + 1> passed{};
  for (size_t i = 1; i <= kSteps; ++i)
    passed[i] = passed[i - 1] + std::hypot(2 * curve.m_halfChord / kSteps, curve.GetY(toT(i)) - curve.GetY(toT(i - 1)));

  std::vector<PlacedLetter> letters;
  float turn = 0;
  std::optional<float> lastAngle;
  std::string prefix;
  float from = 0;
  size_t step = 1;
  for (auto & letter : SplitLetters(text))
  {
    // By the width of the text before it and with it: the pairs of letters are spaced as in a straight name.
    prefix += letter;
    float const to = measurer.Measure(prefix, fontSize).x;
    float const middle = (from + to) / 2 / width * passed.back();
    while (step < kSteps && passed[step] < middle)
      ++step;
    float const t = toT(step - 1 + (middle - passed[step - 1]) / (passed[step] - passed[step - 1]));
    float const angle = curve.GetAngle(t);
    if (lastAngle)
    {
      float const letterTurn = std::abs(angle - *lastAngle);
      turn += letterTurn;
      if (letterTurn > kMaxLetterTurn || turn > kMaxTurn)
        return {};
    }
    lastAngle = angle;
    if (letter != " ")
      letters.push_back({std::move(letter), {curve.m_halfChord * t, curve.GetY(t)}, to - from, angle});
    from = to;
  }
  return letters;
}
}  // namespace

bool HasSeparateLetters(std::string const & text)
{
  auto const isSeparate = [](strings::UniChar c)
  {
    // Latin, Greek, Cyrillic, Armenian; Georgian; Latin and Greek with marks; punctuation without the marks of
    // direction and joining; Chinese and Japanese; Korean syllables.
    return (c >= 0x20 && c <= 0x58F) || (c >= 0x10A0 && c <= 0x10FF) || (c >= 0x1E00 && c <= 0x1FFF) ||
           (c >= 0x2010 && c <= 0x2027) || (c >= 0x2030 && c <= 0x205E) || c == 0x2116 ||
           (c >= 0x3000 && c <= 0x3096) || (c >= 0x309B && c <= 0x30FF) || (c >= 0x3400 && c <= 0x9FFF) ||
           (c >= 0xAC00 && c <= 0xD7A3);
  };
  return std::ranges::all_of(strings::MakeUniString(text), isSeparate);
}

std::vector<std::string> SplitLetters(std::string const & text)
{
  std::vector<std::string> letters;
  for (auto const c : strings::MakeUniString(text))
  {
    if (letters.empty() || !IsCombining(c))
      letters.emplace_back();
    letters.back() += strings::ToUtf8(strings::UniString(1, c));
  }
  return letters;
}

std::optional<BentText> BendText(TextMeasurer const & measurer, std::string const & text, float fontSize,
                                 std::vector<m2::PointF> const & line)
{
  if (line.size() < 2)
    return {};
  float const width = measurer.Measure(text, fontSize).x;
  Walker const walker(line);
  if (width <= 0 || width > walker.GetLength())
    return {};

  // The part of the line under the name as a cubic curve by Legendre's polynomials: turned with the map it is the same.
  size_t constexpr kSamples = 32;
  auto const getT = [](size_t i) { return (2 * i + 1.0f) / kSamples - 1; };
  BentText result;
  result.m_center = {0, 0};
  std::array<m2::PointF, kSamples> road;
  for (size_t i = 0; i < kSamples; ++i)
  {
    road[i] = walker.GetPoint((walker.GetLength() + getT(i) * width) / 2);
    result.m_center += road[i] * (1.0f / kSamples);
  }
  std::array<m2::PointF, 3> sums;
  sums.fill({0, 0});
  for (size_t i = 0; i < kSamples; ++i)
  {
    road[i] -= result.m_center;
    float const t = getT(i);
    sums[0] += road[i] * (3 * t / kSamples);
    sums[1] += road[i] * (5 * (3 * t * t - 1) / 2 / kSamples);
    sums[2] += road[i] * (7 * (5 * t * t * t - 3 * t) / 2 / kSamples);
  }

  m2::PointF const chord = sums[0] + sums[2];
  result.m_angle = ToReadable(std::atan2(chord.y, chord.x));
  m2::PointF const along(std::cos(result.m_angle), std::sin(result.m_angle));
  m2::PointF const down(-along.y, along.x);
  // Read against the line, the curve is walked from its end.
  float const direction = m2::DotProduct(chord, along) < 0 ? -1 : 1;
  auto const bow = ToSteps(1.5f * m2::DotProduct(sums[1], down), fontSize);
  auto const twist = ToSteps(direction * 2.5f * m2::DotProduct(sums[2], down), fontSize);
  if (!bow || !twist)
    return {};
  result.m_bend = {*bow, *twist};
  auto const curve = MakeCurve(result.m_bend, fontSize, width);
  if (!curve)
    return {};
  for (auto const & d : road)
  {
    float const t = std::clamp(m2::DotProduct(d, along) / curve->m_halfChord, -1.0f, 1.0f);
    float const off = (m2::DotProduct(d, down) - curve->GetY(t)) * std::cos(curve->GetAngle(t));
    if (std::abs(off) > kMaxOffRoad * fontSize)
      return {};
  }

  auto letters = PlaceLetters(measurer, text, fontSize, width, *curve);
  // Also read from its other end, with other letters at the sharper places: else a name that hangs almost upright is
  // there at one turn of the map and not at the next.
  if (!letters || !PlaceLetters(measurer, text, fontSize, width, {-curve->m_bow, curve->m_twist, curve->m_halfChord}))
    return {};
  result.m_letters = std::move(*letters);
  return result;
}

std::optional<GentlePart> FindGentlePart(std::vector<m2::PointF> const & line, NameLengths const & lengths, float step,
                                         m2::PointF const & near, std::function<bool(m2::PointF const &)> const & isIn)
{
  if (line.size() < 2)
    return {};
  Walker const walker(line);
  float const length = walker.GetLength();
  if (length < lengths.m_min)
    return {};

  // An even number of steps, for the middle to be one of the points; none longer than asked for.
  auto const count = 2 * static_cast<size_t>(std::ceil(length / step / 2));
  float const realStep = length / count;
  std::vector<m2::PointF> points(count + 1);
  for (size_t i = 0; i <= count; ++i)
    points[i] = walker.GetPoint(i * realStep);
  // At each point, of all the turns before it.
  std::vector<float> turns(count + 1);
  for (size_t i = 1; i < count; ++i)
  {
    m2::PointF const a = points[i] - points[i - 1], b = points[i + 1] - points[i];
    turns[i] = turns[i - 1] + std::abs(std::atan2(m2::CrossProduct(a, b), m2::DotProduct(a, b)));
  }
  turns[count] = turns[count - 1];

  auto const toSteps = [realStep](float l) { return static_cast<size_t>(std::ceil(l / 2 / realStep)); };
  size_t const half = std::min(toSteps(lengths.m_usual), count / 2);
  size_t const minHalf = std::min(toSteps(lengths.m_min), half);
  float best = std::numeric_limits<float>::max();
  size_t bestAt = 0;
  for (size_t i = half; i + half <= count; ++i)
  {
    if (!isIn(points[i]) || turns[i + minHalf] - turns[i - minHalf] > kMaxLineTurn)
      continue;
    float const score =
        turns[i + half] - turns[i - half] + kAwayTurn * static_cast<float>(points[i].Length(near)) / lengths.m_usual;
    if (score < best)
    {
      best = score;
      bestAt = i;
    }
  }
  if (best == std::numeric_limits<float>::max())
    return {};

  float const at = bestAt * realStep;
  float const reach = std::min({at, length - at, lengths.m_max / 2});
  return GentlePart{walker.Cut(at - reach, at + reach), points[bestAt], 2 * reach, best};
}
}  // namespace cpu_render
