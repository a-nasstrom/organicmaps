#pragma once

#include "cpu_render/display_list.hpp"

#include "geometry/point2d.hpp"

#include <compare>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace cpu_render
{
class TextMeasurer;

// The curve a name lies along: a bow and an S over the name's chord, in shares of the font's size. Rounded, so that the
// drawn names of one shape are the same.
struct TextBend
{
  int8_t m_bow = 0;
  int8_t m_twist = 0;

  auto operator<=>(TextBend const &) const = default;
};

// A letter with its marks, its place from the name's center in the name's own axes.
struct PlacedLetter
{
  std::string m_text;
  m2::PointF m_offset;  // of the letter's middle, pixels
  float m_width = 0;
  float m_angle = 0;  // radians, clockwise, over the name's own
};

struct BentText
{
  m2::PointF m_center;
  float m_angle = 0;  // of the name's chord, reads from left to right
  TextBend m_bend;
  std::vector<PlacedLetter> m_letters;
};

// Whether the letters may be drawn one by one: not where they join, stack or run from the right.
bool HasSeparateLetters(std::string const & text);

// The text by letters, each with its combining marks.
std::vector<std::string> SplitLetters(std::string const & text);

// A smooth curve along the middle of the line for the name; none where the line is too short for it or bends too much,
// or leaves the curve. The line is in screen pixels.
std::optional<BentText> BendText(TextMeasurer const & measurer, std::string const & text, float fontSize,
                                 std::vector<m2::PointF> const & line);

// Lengths of a name that may be needed, as its width is not known yet.
struct NameLengths
{
  float m_min = 0;
  float m_usual = 0;
  float m_max = 0;
};

struct GentlePart
{
  // Its middle by length is the name's center.
  std::vector<m2::PointF> m_line;
  m2::PointF m_center;
  float m_length = 0;
  // Lower is better.
  float m_score = 0;
};

// Where a name along the line would bend least, not far from the point; none if everywhere too much. Steps are the
// distance between the points the line is looked at.
std::optional<GentlePart> FindGentlePart(std::vector<m2::PointF> const & line, NameLengths const & lengths, float step,
                                         m2::PointF const & near, std::function<bool(m2::PointF const &)> const & isIn);
}  // namespace cpu_render
