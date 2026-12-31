#include "cpu_render/overlay_placer.hpp"

#include "base/assert.hpp"
#include "base/string_utils.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <tuple>
#include <utility>

namespace cpu_render
{
namespace
{
// Free space around every placed overlay, pixels.
float constexpr kPaddingPx = 2;
// Of a capsule around its text and of a badge around its symbol, shares of the text's and the symbol's size.
float constexpr kCapsulePaddingX = 0.55f;
float constexpr kCapsulePaddingY = 0.12f;
float constexpr kBadgeRadius = 0.8f;
// Of the texts' size: a badge is seen beside the route, not read as a name.
float constexpr kBadgeSymbolSize = 0.6f;
// A name along a bend is not told again nearer than this many of its widths from the same one.
float constexpr kSameNameWidths = 2.5f;

std::string_view GetAttribute(std::string_view tag, std::string_view name)
{
  std::string const key = std::string(name) + "=\"";
  size_t const begin = tag.find(key);
  if (begin == std::string_view::npos)
    return {};
  size_t const valueBegin = begin + key.size();
  size_t const end = tag.find('"', valueBegin);
  if (end == std::string_view::npos)
    return {};
  return tag.substr(valueBegin, end - valueBegin);
}

m2::RectF MakeRect(m2::PointF const & center, m2::PointF const & size)
{
  return {center.x - size.x / 2, center.y - size.y / 2, center.x + size.x / 2, center.y + size.y / 2};
}

// Axis-aligned bounds of a rotated rect.
m2::PointF RotatedSize(m2::PointF const & size, float angle)
{
  float const c = std::abs(std::cos(angle));
  float const s = std::abs(std::sin(angle));
  return {size.x * c + size.y * s, size.x * s + size.y * c};
}

m2::PointF Rotated(m2::PointF const & p, float angle)
{
  float const c = std::cos(angle), s = std::sin(angle);
  return {p.x * c - p.y * s, p.x * s + p.y * c};
}

class Collisions
{
public:
  bool Intersects(m2::RectF const & rect) const
  {
    return std::any_of(m_rects.begin(), m_rects.end(), [&](m2::RectF const & r) { return r.IsIntersect(rect); });
  }

  void Add(m2::RectF rect)
  {
    rect.Inflate(kPaddingPx, kPaddingPx);
    m_rects.push_back(rect);
  }

private:
  std::vector<m2::RectF> m_rects;
};
}  // namespace

bool SymbolAtlas::Load(std::string_view xml)
{
  m_symbols.clear();
  size_t pos = 0;
  while ((pos = xml.find("<symbol ", pos)) != std::string_view::npos)
  {
    size_t const end = xml.find('>', pos);
    if (end == std::string_view::npos)
      break;
    std::string_view const tag = xml.substr(pos, end - pos);
    pos = end;

    float minX, minY, maxX, maxY;
    std::string_view const name = GetAttribute(tag, "name");
    if (name.empty() || !strings::to_float(GetAttribute(tag, "minX"), minX) ||
        !strings::to_float(GetAttribute(tag, "minY"), minY) || !strings::to_float(GetAttribute(tag, "maxX"), maxX) ||
        !strings::to_float(GetAttribute(tag, "maxY"), maxY))
    {
      continue;
    }
    m_symbols[std::string(name)] = m2::RectF(minX, minY, maxX, maxY);
  }
  return !m_symbols.empty();
}

m2::RectF const * SymbolAtlas::Find(std::string const & name) const
{
  auto const it = m_symbols.find(name);
  return it == m_symbols.end() ? nullptr : &it->second;
}

std::string DebugPrint(OverlayKind kind)
{
  switch (kind)
  {
  case OverlayKind::Other: return "Other";
  case OverlayKind::Way: return "Way";
  case OverlayKind::ContourHeight: return "ContourHeight";
  case OverlayKind::Place: return "Place";
  case OverlayKind::Peak: return "Peak";
  case OverlayKind::Pass: return "Pass";
  case OverlayKind::Water: return "Water";
  case OverlayKind::Shelter: return "Shelter";
  case OverlayKind::Toilets: return "Toilets";
  case OverlayKind::HouseNumber: return "HouseNumber";
  case OverlayKind::SavedPlace: return "SavedPlace";
  case OverlayKind::Mark: return "Mark";
  case OverlayKind::RoutePoint: return "RoutePoint";
  case OverlayKind::Count: return "Count";
  }
  UNREACHABLE();
}

std::string DebugPrint(OverlayForm form)
{
  switch (form)
  {
  case OverlayForm::Plain: return "Plain";
  case OverlayForm::Capsule: return "Capsule";
  case OverlayForm::Badge: return "Badge";
  }
  UNREACHABLE();
}

void PlacedOverlays::Shift(m2::PointF const & d)
{
  Move([&d](m2::PointF const & p) { return p + d; });
}

void PlacedOverlays::Move(std::function<m2::PointF(m2::PointF const &)> const & toPlace)
{
  auto const moveRect = [&toPlace](m2::RectF & rect)
  {
    m2::PointF const center = rect.Center();
    rect.Offset(toPlace(center) - center);
  };
  for (auto & symbol : m_symbols)
    moveRect(symbol.m_rect);
  for (auto & text : m_texts)
    text.m_center = toPlace(text.m_center);
  for (auto & capsule : m_capsules)
  {
    capsule.m_text.m_center = toPlace(capsule.m_text.m_center);
    moveRect(capsule.m_rect);
  }
  for (auto & badge : m_badges)
    badge.m_center = toPlace(badge.m_center);
  for (auto & target : m_targets)
  {
    moveRect(target.m_rect);
    target.m_anchor = toPlace(target.m_anchor);
  }
}

PlacedCapsule MakeCapsule(TextMeasurer const & measurer, std::string const & text, TextStyle const & style,
                          ColorArgb fillColor, m2::PointF const & center)
{
  m2::PointF const size = measurer.Measure(text, style.m_fontSize);
  m2::PointF const padding = m2::PointF(kCapsulePaddingX, kCapsulePaddingY) * (2 * style.m_fontSize);
  return {{text, style, center, 0}, MakeRect(center, size + padding), fillColor};
}

OverlayPlacer::OverlayPlacer(TextMeasurer const & measurer, SymbolAtlas const & atlas, float symbolScale)
  : m_measurer(measurer)
  , m_atlas(atlas)
  , m_symbolScale(symbolScale)
{}

PlacedOverlays OverlayPlacer::Place(std::vector<OverlaySource> const & sources, m2::RectF const & screenRect,
                                    std::vector<m2::RectF> const & taken) const
{
  struct Candidate
  {
    Overlay const * m_overlay;
    OverlaySource const * m_source;
  };
  std::vector<Candidate> candidates;
  for (auto const & source : sources)
    for (auto const & overlay : *source.m_overlays)
      candidates.push_back({&overlay, &source});
  std::stable_sort(candidates.begin(), candidates.end(), [](Candidate const & l, Candidate const & r)
  {
    auto const & a = *l.m_overlay;
    auto const & b = *r.m_overlay;
    return std::tie(a.m_priority, a.m_rank) > std::tie(b.m_priority, b.m_rank);
  });

  PlacedOverlays result;
  Collisions collisions;
  bool isTakenAdded = false;
  auto const addTarget = [&](Overlay const & overlay, m2::RectF const & rect, m2::PointF const & position)
  {
    if (overlay.m_isTarget)
      result.m_targets.push_back({rect, position, overlay.m_text, overlay.m_featureId});
  };
  std::vector<m2::RectF> badges;
  std::vector<Candidate> bends;
  // Where the names of ways could be, straight and then bent, also out of the screen or hidden by something: a name
  // goes to a place for the road's sake, not because it is free just now, else it jumps to another one as the map is
  // turned.
  std::vector<Candidate> places;
  for (auto const & [overlay, source] : candidates)
  {
    m2::PointF const position = overlay->m_position * source->m_scale + source->m_offset;
    if (overlay->m_isPathText && overlay->m_kind == OverlayKind::Way)
      (overlay->m_bend.empty() ? places : bends).push_back({overlay, source});
    if (!overlay->m_bend.empty() || !screenRect.IsPointInside(position))
      continue;

    // The route's points, the first by their priority, are not hidden by anything.
    if (!isTakenAdded && overlay->m_kind != OverlayKind::RoutePoint)
    {
      for (auto const & rect : taken)
        collisions.Add(rect);
      isTakenAdded = true;
    }

    if (overlay->m_takenRadius > 0)
    {
      collisions.Add(MakeRect(position, {2 * overlay->m_takenRadius, 2 * overlay->m_takenRadius}));
      continue;
    }

    if (overlay->m_isPathText)
    {
      m2::PointF const size = m_measurer.Measure(overlay->m_text, overlay->m_textStyle.m_fontSize);
      if (size.x > overlay->m_pathLength * source->m_scale)
        continue;
      m2::RectF const rect = MakeRect(position, RotatedSize(size, overlay->m_angle));
      if (collisions.Intersects(rect))
        continue;
      collisions.Add(rect);
      result.m_texts.push_back({overlay->m_text, overlay->m_textStyle, position, overlay->m_angle});
      continue;
    }

    if (overlay->m_form == OverlayForm::Capsule)
    {
      if (overlay->m_capsuleText.empty())
        continue;
      auto capsule =
          MakeCapsule(m_measurer, overlay->m_capsuleText, overlay->m_textStyle, overlay->m_fillColor, position);
      m2::PointF const offset(
          overlay->m_textOffsetX > 0 ? overlay->m_textOffsetX + static_cast<float>(capsule.m_rect.SizeX()) / 2 : 0,
          overlay->m_textOffsetY);
      capsule.m_text.m_center += offset;
      capsule.m_rect.Offset(offset);
      if (collisions.Intersects(capsule.m_rect))
        continue;
      collisions.Add(capsule.m_rect);
      addTarget(*overlay, capsule.m_rect, position);
      result.m_capsules.push_back(std::move(capsule));
      continue;
    }

    if (overlay->m_form == OverlayForm::Badge)
    {
      m2::RectF const * icon = overlay->m_symbol.empty() ? nullptr : m_atlas.Find(overlay->m_symbol);
      float const size = overlay->m_textStyle.m_fontSize * kBadgeSymbolSize;
      float const radius = icon ? icon->SizeX() * m_symbolScale / 2 : size * kBadgeRadius;
      m2::RectF const rect = MakeRect(position, {2 * radius, 2 * radius});
      // From center to center, with a badge's width between them.
      auto const isNear = [&](m2::RectF const & badge)
      { return m2::PointF(badge.Center()).Length(position) < static_cast<float>(badge.SizeX()) / 2 + 3 * radius; };
      if (collisions.Intersects(rect) || std::any_of(badges.begin(), badges.end(), isNear))
        continue;
      badges.push_back(rect);
      collisions.Add(rect);
      addTarget(*overlay, rect, position);
      if (icon)
        result.m_symbols.push_back({overlay->m_symbol, rect});
      else
        result.m_badges.push_back({overlay->m_kind, position, radius, size, overlay->m_fillColor,
                                   overlay->m_textStyle.m_color, overlay->m_isDot});
      continue;
    }

    m2::RectF symbolRect;
    m2::RectF const * atlasRect = overlay->m_symbol.empty() ? nullptr : m_atlas.Find(overlay->m_symbol);
    if (atlasRect)
      symbolRect = MakeRect(position, m2::PointF(atlasRect->SizeX(), atlasRect->SizeY()) * m_symbolScale);

    m2::RectF textRect;
    m2::RectF auxRect;
    if (!overlay->m_text.empty())
    {
      m2::PointF const size = m_measurer.Measure(overlay->m_text, overlay->m_textStyle.m_fontSize);
      // Text goes under the icon, or is centered on the point without one.
      float const centerY =
          atlasRect ? symbolRect.maxY() + overlay->m_textOffsetY + size.y / 2 : position.y + overlay->m_textOffsetY;
      float const centerX = overlay->m_textOffsetX > 0 ? position.x + overlay->m_textOffsetX + size.x / 2 : position.x;
      textRect = MakeRect({centerX, centerY}, size);
      if (!overlay->m_auxText.empty())
      {
        m2::PointF const auxSize = m_measurer.Measure(overlay->m_auxText, overlay->m_auxTextStyle.m_fontSize);
        auxRect = MakeRect({position.x, textRect.maxY() + auxSize.y / 2}, auxSize);
      }
    }

    bool const hasText = !textRect.IsEmptyInterior();
    if (!atlasRect && !hasText)
      continue;

    bool placeText = hasText;
    m2::RectF whole = atlasRect ? symbolRect : textRect;
    if (hasText)
      whole.Add(textRect);
    if (collisions.Intersects(whole))
    {
      // An icon may still fit without its label.
      if (!atlasRect || collisions.Intersects(symbolRect))
        continue;
      placeText = false;
    }

    if (atlasRect)
    {
      collisions.Add(symbolRect);
      result.m_symbols.push_back({overlay->m_symbol, symbolRect});
    }
    addTarget(*overlay, placeText ? whole : symbolRect, position);
    if (placeText)
    {
      // The second line is optional, as in drape. Checked before adding the first line, which touches it.
      bool const placeAux = !auxRect.IsEmptyInterior() && !collisions.Intersects(auxRect);
      collisions.Add(textRect);
      result.m_texts.push_back({overlay->m_text, overlay->m_textStyle, textRect.Center(), 0});
      if (placeAux)
      {
        collisions.Add(auxRect);
        result.m_texts.push_back({overlay->m_auxText, overlay->m_auxTextStyle, auxRect.Center(), 0});
      }
    }
  }

  if (!isTakenAdded)
    for (auto const & rect : taken)
      collisions.Add(rect);
  // Not to lay out all the names around the screen each time.
  std::set<std::string_view> seen;
  for (auto const & [overlay, source] : bends)
    if (screenRect.IsPointInside(overlay->m_position * source->m_scale + source->m_offset))
      seen.insert(overlay->m_text);
  std::vector<m2::PointF> line;
  for (auto const & [overlay, source] : bends)
  {
    if (!seen.contains(overlay->m_text))
      continue;
    m2::PointF const position = overlay->m_position * source->m_scale + source->m_offset;
    auto const & style = overlay->m_textStyle;
    m2::PointF const size = m_measurer.Measure(overlay->m_text, style.m_fontSize);
    auto const isFit = [&](Candidate const & c) { return size.x <= c.m_overlay->m_pathLength * c.m_source->m_scale; };
    auto const isSameNear = [&](Candidate const & c)
    {
      m2::PointF const place = c.m_overlay->m_position * c.m_source->m_scale + c.m_source->m_offset;
      return c.m_overlay->m_text == overlay->m_text && place.Length(position) < kSameNameWidths * size.x && isFit(c);
    };
    if (!isFit({overlay, source}) || std::ranges::any_of(places, isSameNear))
      continue;
    line.clear();
    for (auto const & p : overlay->m_bend)
      line.push_back(p * source->m_scale + source->m_offset);
    auto bent = BendText(m_measurer, overlay->m_text, style.m_fontSize, line);
    if (!bent)
      continue;
    places.push_back({overlay, source});
    if (!screenRect.IsPointInside(position))
      continue;
    std::vector<m2::RectF> rects;
    for (auto const & letter : bent->m_letters)
    {
      rects.push_back(MakeRect(bent->m_center + Rotated(letter.m_offset, bent->m_angle),
                               RotatedSize({letter.m_width, size.y}, bent->m_angle + letter.m_angle)));
    }
    if (std::ranges::any_of(rects, [&](m2::RectF const & rect) { return collisions.Intersects(rect); }))
      continue;
    for (auto const & rect : rects)
      collisions.Add(rect);
    // As good as straight.
    if (bent->m_bend == TextBend())
      bent->m_letters.clear();
    // 0 is of the texts that stand upright while the map turns.
    float const angle = bent->m_angle == 0 ? std::numeric_limits<float>::min() : bent->m_angle;
    result.m_texts.push_back({overlay->m_text, style, bent->m_center, angle, bent->m_bend, std::move(bent->m_letters)});
  }
  return result;
}
}  // namespace cpu_render
