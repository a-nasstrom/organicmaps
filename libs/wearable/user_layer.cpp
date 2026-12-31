#include "wearable/user_layer.hpp"

#include "geometry/clipping.hpp"
#include "geometry/mercator.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <limits>
#include <map>
#include <utility>

namespace wearable
{
std::string DebugPrint(MarkShape shape)
{
  switch (shape)
  {
  case MarkShape::Dot: return "Dot";
  case MarkShape::Heart: return "Heart";
  case MarkShape::Halo: return "Halo";
  case MarkShape::Finish: return "Finish";
  case MarkShape::Plain: return "Plain";
  }
  return "Unknown";
}

namespace
{
// Sizes in points, multiplied by the visual scale; thinner than the phone's, as the watch shows the map
// smaller.
float constexpr kTrackWidth = 2.5;
float constexpr kSelectedTrackWidth = 3.5;
float constexpr kSelectedTrackCasing = 1.5;
cpu_render::ColorArgb constexpr kSelectedTrackCasingColor = 0xFFFFFFFF;
float constexpr kRouteWidth = 4;
float constexpr kRouteOutlineWidth = 1;
float constexpr kOtherWayWidth = 3;
// Around an end of the route: its ring or its flag, and the position's mark at it.
float constexpr kRouteEndRadius = 14;
// A bookmark is a disc in its color with a white rim and a white dot inside, as Google's saved places: large
// enough for the dot to be seen.
float constexpr kMarkRadius = 7;
float constexpr kMarkOutlineWidth = 1.5;
float constexpr kMarkFontSize = 11;
// A place saved with the heart: a pink disc with a white heart inside, as Google's favorites, a little larger
// than a bookmark for the heart to be read, not to weigh on the map.
float constexpr kHeartRadius = 7.5;
cpu_render::ColorArgb constexpr kHeartColor = 0xFFE8456B;
// Around an icon of the map (about 8 points from its center), its edge and fill in the mark's color.
float constexpr kHaloRadius = 17;
float constexpr kHaloEdgeWidth = 2;
cpu_render::ColorArgb constexpr kHaloFillAlpha = 0x55000000;
// Of a route point with its number or letter inside, as the phone's.
float constexpr kRoutePointRadius = 8;
float constexpr kRoutePointFontSize = 11;
float constexpr kChosenPointRadius = 10;
float constexpr kChosenPointRingWidth = 2;
float constexpr kChosenPointFontSize = 13;
// The start of a route from the user's position: a ring, not to be taken for the position itself.
float constexpr kRouteStartRadius = 3.5;
float constexpr kRouteStartRingWidth = 2;
// The regions of the maps are shown below the zoom where the country maps are drawn, as the world map's.
double constexpr kRegionsMaxZoom = 10;
cpu_render::ColorArgb constexpr kRegionFillColor = 0x332F7CF6;
cpu_render::ColorArgb constexpr kRegionOutlineColor = 0xCC2F7CF6;
float constexpr kRegionOutlineWidth = 1.5;
// Zoomed in, the edge of the maps is dashed and thin: plainly not a road or the route (our choice).
float constexpr kMapsEdgeWidth = 1;
float constexpr kMapsEdgeDash[] = {4, 3};
// Points of a projected line closer than this are dropped.
float constexpr kMinPointDistancePx = 1;

// Chevrons inside the route's line (our choice of size and spacing, as the navigation apps' arrows along the
// route): from street zooms on, where the way between turns is long enough on the screen to need them.
float constexpr kChevronSpacing = 36;
float constexpr kChevronLength = 3;
float constexpr kChevronWidth = 4.5;
float constexpr kChevronStroke = 1.2;
double constexpr kChevronMinZoom = 15;
// The approach to the route's start: dashes over the route's outline, thinner than the route (the user's
// choice: in its own color, plainly not the route). The route's own way over the ground is as this in the route's
// color.
float constexpr kApproachWidthShare = 0.75;
float constexpr kApproachDash[] = {6, 4};
cpu_render::ColorArgb constexpr kMarkTextColor = 0xFF202020;
cpu_render::ColorArgb constexpr kMarkHaloColor = 0xFFFFFFFF;
cpu_render::ColorArgb constexpr kRouteStartFillColor = 0xFFFFFFFF;

std::string_view constexpr kRouteFinishSymbol = "route-point-finish";
// The finish as a dot is of a badge's size: of its text (OverlayPlacer).
float constexpr kRouteFinishDotSize = 12;

// User labels are placed before any map label.
int32_t constexpr kRouteFinishPriority = std::numeric_limits<int32_t>::max();
int32_t constexpr kRoutePointPriority = kRouteFinishPriority - 1;
int32_t constexpr kOutingMarkPriority = kRoutePointPriority - 1;
int32_t constexpr kBookmarkPriority = kOutingMarkPriority - 1;
// A mark and the place saved with it, about a meter: the apps keep the two in different precision.
double constexpr kSamePlaceMercator = 1e-5;
// The points of a route and of the track it was saved as, within 3 m, for the same reason.
double constexpr kSameLineMercator = 3e-5;
// A route to a saved place ends at the road beside it.
double constexpr kRoutePlaceMeters = 30;

cpu_render::LineStyle MakeLineStyle(cpu_render::ColorArgb color, float width)
{
  cpu_render::LineStyle style;
  style.m_color = color;
  style.m_width = width;
  style.m_cap = cpu_render::LineCap::Round;
  style.m_join = cpu_render::LineJoin::Round;
  return style;
}
}  // namespace

std::vector<std::vector<m2::PointD>> GetRegionsOutline(std::vector<std::vector<m2::PointD>> const & rings)
{
  using Edge = std::pair<m2::PointD, m2::PointD>;
  auto const key = [](m2::PointD const & a, m2::PointD const & b) { return a < b ? Edge(a, b) : Edge(b, a); };
  std::map<Edge, int> counts;
  for (auto const & ring : rings)
    for (size_t i = 0; i < ring.size(); ++i)
      ++counts[key(ring[i], ring[(i + 1) % ring.size()])];

  std::vector<std::vector<m2::PointD>> lines;
  for (auto const & ring : rings)
  {
    size_t const n = ring.size();
    if (n < 3)
      continue;
    auto const isShared = [&](size_t i) { return counts[key(ring[i], ring[(i + 1) % n])] > 1; };
    // From after a shared edge, so that a line does not break where the ring closes.
    size_t start = 0;
    while (start < n && !isShared(start))
      ++start;
    if (start == n)
    {
      lines.emplace_back(ring).push_back(ring.front());
      continue;
    }
    std::vector<m2::PointD> line;
    for (size_t k = 1; k <= n; ++k)
    {
      size_t const i = (start + k) % n;
      if (isShared(i))
      {
        if (line.size() >= 2)
          lines.push_back(std::move(line));
        line.clear();
        continue;
      }
      if (line.empty())
        line.push_back(ring[i]);
      line.push_back(ring[(i + 1) % n]);
    }
    if (line.size() >= 2)
      lines.push_back(std::move(line));
  }
  return lines;
}

void UserLayer::SetRegions(std::vector<std::vector<m2::PointD>> && rings)
{
  m_regionsOutline = GetRegionsOutline(rings);
  m_regions = std::move(rings);
}

void UserLayer::SetTracksAndBookmarks(std::vector<UserLine> && tracks, std::vector<UserMark> && bookmarks)
{
  m_tracks = std::move(tracks);
  m_bookmarks = std::move(bookmarks);
}

void UserLayer::SetRoute(std::vector<m2::PointD> && polyline, std::vector<RouteBreak> const & breaks,
                         std::string const & name, std::vector<uint32_t> const & ground)
{
  ASSERT(breaks.empty() || ground.empty(), ());
  m_routeName = name;
  m_route = std::move(polyline);
  ++m_routeNumber;
  m_routeParts.clear();
  m_breaks.clear();
  m_ground.clear();
  if (m_route.empty())
    return;

  std::vector<m2::PointD> line = {m_route.front()};
  double meters = 0;
  auto const cut = [&](std::vector<std::vector<m2::PointD>> & lines, m2::PointD const & point)
  {
    if (line.back() != point)
      line.push_back(point);
    if (line.size() > 1)
      lines.push_back(std::move(line));
    line = {point};
  };
  // The cuts in their order: a break's beginning, then its end.
  size_t next = 0;
  auto nextGround = ground.begin();
  for (size_t i = 1; i < m_route.size(); ++i)
  {
    m2::PointD const & from = m_route[i - 1];
    m2::PointD const & to = m_route[i];
    if (nextGround != ground.end() && *nextGround == i - 1)
    {
      ++nextGround;
      cut(m_routeParts, from);
      // To a stop and back the same way it is one line: the dashes of the second would fill the gaps of the first.
      if (m_ground.empty() || m_ground.back() != std::vector{to, from})
        m_ground.push_back({from, to});
      line = {to};
      continue;
    }
    double const length = mercator::DistanceOnEarth(from, to);
    for (; next < 2 * breaks.size(); ++next)
    {
      bool const isEnd = next % 2 == 1;
      auto const & routeBreak = breaks[next / 2];
      double const at = isEnd ? routeBreak.m_toMeters : routeBreak.m_fromMeters;
      if (at >= meters + length)
        break;
      cut(isEnd ? m_breaks : m_routeParts, from + (to - from) * std::max((at - meters) / length, 0.0));
    }
    if (line.back() != to)
      line.push_back(to);
    meters += length;
  }
  if (line.size() > 1)
    (next % 2 == 1 ? m_breaks : m_routeParts).push_back(std::move(line));
}

std::optional<m2::PointD> UserLayer::GetSelected() const
{
  auto const it = std::ranges::find(m_bookmarks, MarkShape::Halo, &UserMark::m_shape);
  return it == m_bookmarks.end() ? std::nullopt : std::optional(it->m_point);
}

bool UserLayer::IsOnRoutePoint(m2::PointD const & point) const
{
  auto const isHere = [&](m2::PointD const & p) { return mercator::DistanceOnEarth(p, point) <= kRoutePlaceMeters; };
  return (!m_route.empty() && isHere(m_route.back())) || std::ranges::any_of(m_bookmarks, [&](UserMark const & mark)
  { return mark.m_routePoint && isHere(mark.m_point); });
}

m2::RectD UserLayer::GetBounds() const
{
  m2::RectD bounds;
  if (!m_route.empty())
  {
    for (auto const & p : m_route)
      bounds.Add(p);
    for (auto const & p : m_approach)
      bounds.Add(p);
    for (auto const & way : m_otherWays)
      for (auto const & p : way.m_points)
        bounds.Add(p);
    return bounds;
  }
  for (auto const & track : m_tracks)
    for (auto const & p : track.m_points)
      bounds.Add(p);
  for (auto const & mark : m_bookmarks)
    bounds.Add(mark.m_point);
  return bounds;
}

std::vector<m2::RectD> UserLayer::GetMarkRects(ToScreenFn const & toScreen) const
{
  std::vector<m2::RectD> rects;
  auto const add = [&](m2::PointD const & point, float radius)
  {
    double const half = radius * m_visualScale;
    m2::PointD const center(toScreen(point));
    rects.emplace_back(center - m2::PointD(half, half), center + m2::PointD(half, half));
  };
  for (auto const & mark : m_bookmarks)
  {
    add(mark.m_point, (mark.m_routePoint                 ? kChosenPointRadius
                       : mark.m_shape == MarkShape::Halo ? kHaloRadius
                                                         : kHeartRadius) +
                          kMarkOutlineWidth);
  }
  if (!m_route.empty())
    for (auto const & point : {m_route.front(), m_route.back()})
      add(point, kRouteEndRadius);
  return rects;
}

void UserLayer::AddLine(std::vector<m2::PointD> const & points, cpu_render::LineStyle const & style,
                        m2::RectD const & clipRect, ToScreenFn const & toScreen, UserFrame & frame) const
{
  if (points.size() < 2)
    return;

  std::vector<m2::PointD> path;
  path.reserve(points.size());
  m2::RectD bounds;
  for (size_t i = 0; i < points.size(); ++i)
  {
    m2::PointD const p(toScreen(points[i]));
    if (!path.empty() && i + 1 < points.size() && p.EqualDxDy(path.back(), kMinPointDistancePx))
      continue;
    path.push_back(p);
    bounds.Add(p);
  }
  if (path.size() < 2 || !clipRect.IsIntersect(bounds))
    return;

  auto const addPath = [&](std::vector<m2::PointD> const & part)
  {
    auto & line = frame.m_lines.emplace_back();
    line.m_style = style;
    line.m_points.reserve(part.size());
    for (auto const & p : part)
      line.m_points.emplace_back(static_cast<float>(p.x), static_cast<float>(p.y));
  };

  if (clipRect.IsRectInside(bounds))
  {
    addPath(path);
    return;
  }
  std::vector<m2::SharedSpline> parts;
  m2::ClipPathByRect(clipRect, path, parts);
  for (auto const & part : parts)
    addPath(part->GetPath());
}

void UserLayer::AddDashed(std::vector<m2::PointD> const & points, cpu_render::ColorArgb color,
                          m2::RectD const & clipRect, ToScreenFn const & toScreen, UserFrame & frame) const
{
  auto const vs = static_cast<float>(m_visualScale);
  float const width = kRouteWidth * kApproachWidthShare * vs;
  AddLine(points, MakeLineStyle(m_look.m_routeOutline, width + 2 * kRouteOutlineWidth * vs), clipRect, toScreen, frame);
  auto style = MakeLineStyle(color, width);
  style.m_dashes = {kApproachDash[0] * vs, kApproachDash[1] * vs};
  style.m_cap = cpu_render::LineCap::Butt;
  AddLine(points, style, clipRect, toScreen, frame);
}

void UserLayer::AddRouteChevrons(std::vector<m2::PointD> const & points, m2::RectD const & clipRect,
                                 ToScreenFn const & toScreen, UserFrame & frame) const
{
  auto const vs = static_cast<float>(m_visualScale);
  float const spacing = kChevronSpacing * vs;
  float const halfLength = kChevronLength * vs / 2;
  float const halfWidth = kChevronWidth * vs / 2;
  auto style = MakeLineStyle(m_look.m_chevron, kChevronStroke * vs);
  // From the line's start, half a spacing in, then each spacing.
  double next = spacing / 2;
  double done = 0;
  m2::PointF from = toScreen(points.front());
  for (size_t i = 1; i < points.size(); ++i)
  {
    m2::PointF const to = toScreen(points[i]);
    double const length = (to - from).Length();
    if (length > 0)
    {
      m2::PointF const direction = (to - from) / static_cast<float>(length);
      m2::PointF const normal(-direction.y, direction.x);
      for (; next <= done + length; next += spacing)
      {
        m2::PointF const center = from + direction * static_cast<float>(next - done);
        if (!clipRect.IsPointInside(m2::PointD(center)))
          continue;
        m2::PointF const back = center - direction * halfLength;
        frame.m_lines.push_back(
            {{back + normal * halfWidth, center + direction * halfLength, back - normal * halfWidth}, style});
      }
    }
    done += length;
    from = to;
  }
}

UserFrame UserLayer::Project(m2::RectF const & screen, ToScreenFn const & toScreen, double zoom) const
{
  auto const vs = static_cast<float>(m_visualScale);
  float const routeWidth = kRouteWidth * vs;
  float const routeOutlineWidth = routeWidth + 2 * kRouteOutlineWidth * vs;
  float const markRadius = kMarkRadius * vs;

  m2::RectD clipRect(screen.minX(), screen.minY(), screen.maxX(), screen.maxY());
  clipRect.Inflate(routeOutlineWidth, routeOutlineWidth);

  UserFrame frame;
  if (zoom < kRegionsMaxZoom && !m_regions.empty())
  {
    m2::RectD const screenRect(screen.minX(), screen.minY(), screen.maxX(), screen.maxY());
    auto & area = frame.m_areas.emplace_back();
    area.m_fillColor = kRegionFillColor;
    // The borders between the maps are not drawn: only the outer edge below.
    area.m_outline = MakeLineStyle(0, 0);
    for (auto const & region : m_regions)
    {
      std::vector<m2::PointF> ring;
      m2::RectD bounds;
      for (auto const & point : region)
      {
        m2::PointF const p = toScreen(point);
        if (!ring.empty() && p.EqualDxDy(ring.back(), kMinPointDistancePx))
          continue;
        ring.push_back(p);
        bounds.Add(m2::PointD(p));
      }
      if (ring.size() > 2 && screenRect.IsIntersect(bounds))
        area.m_rings.push_back(std::move(ring));
    }
    if (area.m_rings.empty())
      frame.m_areas.clear();
  }
  if (!m_regionsOutline.empty())
  {
    bool const zoomedOut = zoom < kRegionsMaxZoom;
    auto style = MakeLineStyle(kRegionOutlineColor, (zoomedOut ? kRegionOutlineWidth : kMapsEdgeWidth) * vs);
    if (!zoomedOut)
      for (float const dash : kMapsEdgeDash)
        style.m_dashes.push_back(dash * vs);
    for (auto const & line : m_regionsOutline)
      AddLine(line, style, clipRect, toScreen, frame);
  }
  // The route's own track is not under it: it would show between the dashes of the way over the ground.
  auto const isRoute = [this](UserLine const & track)
  {
    return std::ranges::equal(track.m_points, m_route, [](m2::PointD const & a, m2::PointD const & b)
    { return a.EqualDxDy(b, kSameLineMercator); });
  };
  // The selected tracks over the others.
  for (bool const selected : {false, true})
  {
    for (auto const & track : m_tracks)
    {
      if (track.m_selected != selected || isRoute(track))
        continue;
      if (selected)
      {
        float const width = kSelectedTrackWidth * vs;
        AddLine(track.m_points, MakeLineStyle(kSelectedTrackCasingColor, width + 2 * kSelectedTrackCasing * vs),
                clipRect, toScreen, frame);
        AddLine(track.m_points, MakeLineStyle(track.m_color, width), clipRect, toScreen, frame);
      }
      else
      {
        AddLine(track.m_points, MakeLineStyle(track.m_color, kTrackWidth * vs), clipRect, toScreen, frame);
      }
    }
  }
  for (auto const & [color, width] : {std::pair(m_look.m_otherWayOutline, kOtherWayWidth + 2 * kRouteOutlineWidth),
                                      {m_look.m_otherWay, kOtherWayWidth}})
    for (auto const & way : m_otherWays)
      AddLine(way.m_points, MakeLineStyle(color, width * vs), clipRect, toScreen, frame);
  AddDashed(m_approach, m_look.m_approach, clipRect, toScreen, frame);
  for (auto const & line : m_breaks)
    AddDashed(line, m_look.m_approach, clipRect, toScreen, frame);
  for (auto const & line : m_ground)
    AddDashed(line, m_look.m_route, clipRect, toScreen, frame);
  for (auto const & line : m_draft)
    if (line.m_isDashed)
      AddDashed(line.m_points, m_look.m_route, clipRect, toScreen, frame);
  for (auto const & style :
       {MakeLineStyle(m_look.m_routeOutline, routeOutlineWidth), MakeLineStyle(m_look.m_route, routeWidth)})
  {
    for (auto const & part : m_routeParts)
      AddLine(part, style, clipRect, toScreen, frame);
    for (auto const & line : m_draft)
      if (!line.m_isDashed)
        AddLine(line.m_points, style, clipRect, toScreen, frame);
  }
  if (zoom >= kChevronMinZoom)
    for (auto const & part : m_routeParts)
      AddRouteChevrons(part, clipRect, toScreen, frame);

  m2::RectD markRect(screen.minX(), screen.minY(), screen.maxX(), screen.maxY());
  markRect.Inflate((kHeartRadius + kMarkOutlineWidth) * vs, (kHeartRadius + kMarkOutlineWidth) * vs);
  auto const addMark = [&](UserMark const & mark)
  {
    m2::PointF const center = toScreen(mark.m_point);
    if (!markRect.IsPointInside(m2::PointD(center)))
      return false;
    switch (mark.m_shape)
    {
    case MarkShape::Dot: frame.m_marks.push_back({center, markRadius, kMarkOutlineWidth * vs, mark.m_color}); break;
    case MarkShape::Heart:
      frame.m_marks.push_back(
          {center, kHeartRadius * vs, kMarkOutlineWidth * vs, kHeartColor, 0xFFFFFFFF, MarkShape::Heart});
      break;
    case MarkShape::Halo:
      frame.m_marks.push_back({center, kHaloRadius * vs, kHaloEdgeWidth * vs,
                               (mark.m_color & 0x00FFFFFF) | kHaloFillAlpha, mark.m_color, MarkShape::Halo});
      break;
    case MarkShape::Finish:
    case MarkShape::Plain: return false;
    }
    return true;
  };

  // The halo of the selection first: under the bookmarks and the icons of the map.
  for (auto const & mark : m_bookmarks)
    if (!mark.m_routePoint && mark.m_shape == MarkShape::Halo)
      addMark(mark);

  auto const isOutingMark = [this](UserMark const & mark)
  {
    return mark.m_shape == MarkShape::Heart && std::ranges::any_of(m_outingMarks, [&mark](m2::PointD const & point)
    { return point.EqualDxDy(mark.m_point, kSamePlaceMercator); });
  };

  for (auto const & mark : m_bookmarks)
  {
    if (mark.m_routePoint || mark.m_shape == MarkShape::Halo || isOutingMark(mark) || !addMark(mark) ||
        mark.m_name.empty() || m_namePlacement == NamePlacement::Hidden ||
        (m_isOuting && !IsOnRoutePoint(mark.m_point)))
      continue;
    auto & label = frame.m_labels.emplace_back();
    label.m_position = frame.m_marks.back().m_center;
    label.m_text = mark.m_name;
    float const fontSize = static_cast<float>(kMarkFontSize * vs * m_fontScale);
    label.m_textStyle = {fontSize, kMarkTextColor, kMarkHaloColor};
    float const radius = frame.m_marks.back().m_radius;
    if (m_namePlacement == NamePlacement::Right)
      label.m_textOffsetX = radius + kMarkOutlineWidth * vs;
    else
      label.m_textOffsetY = radius + fontSize * 0.7f;
    label.m_priority = kBookmarkPriority;
    label.m_kind = cpu_render::OverlayKind::SavedPlace;
  }

  // The form and the colors are the outing's (DressForOuting). Zoomed out the last of those that meet stays.
  for (auto it = m_outingMarks.rbegin(); it != m_outingMarks.rend(); ++it)
  {
    auto & badge = frame.m_labels.emplace_back();
    badge.m_position = toScreen(*it);
    badge.m_priority = kOutingMarkPriority;
    badge.m_isTarget = false;
    badge.m_kind = cpu_render::OverlayKind::Mark;
  }

  if (!m_route.empty())
  {
    m2::PointF const start = toScreen(m_route.front());
    if (markRect.IsPointInside(m2::PointD(start)))
      frame.m_marks.push_back({start, kRouteStartRadius * vs, kRouteStartRingWidth * vs,
                               m_hasPlainMarks ? m_look.m_chevron : kRouteStartFillColor, m_look.m_route});
  }

  auto const addFinish = [&](m2::PointF const & position)
  {
    auto & finish = frame.m_labels.emplace_back();
    finish.m_position = position;
    if (m_hasPlainMarks)
    {
      finish.m_form = cpu_render::OverlayForm::Badge;
      finish.m_isDot = true;
      finish.m_fillColor = m_look.m_route;
      finish.m_textStyle = {kRouteFinishDotSize * vs, m_look.m_chevron, 0 /* haloColor */};
    }
    else
    {
      finish.m_symbol = kRouteFinishSymbol;
    }
    finish.m_priority = kRouteFinishPriority;
    finish.m_kind = cpu_render::OverlayKind::RoutePoint;
  };

  // Over the route and the other marks, their names inside whatever the names setting.
  for (auto const & mark : m_bookmarks)
  {
    if (!mark.m_routePoint)
      continue;
    m2::PointF const center = toScreen(mark.m_point);
    if (!markRect.IsPointInside(m2::PointD(center)))
      continue;
    if (mark.m_shape == MarkShape::Finish)
    {
      addFinish(center);
      continue;
    }
    cpu_render::ColorArgb const color = m_hasPlainMarks ? m_look.m_stop : mark.m_color;
    float const radius = mark.m_isChosen ? kChosenPointRadius : kRoutePointRadius;
    // Its ring under it, apart from it by its outline.
    if (mark.m_isChosen)
      frame.m_marks.push_back({center, (radius + kMarkOutlineWidth) * vs, kChosenPointRingWidth * vs,
                               m_look.m_stopLetter, color, MarkShape::Plain});
    // The letter is a part of the mark: placed as a label it gave way to the finish's flag or to another letter, and
    // its circle stayed empty.
    frame.m_marks.push_back({center, radius * vs, kMarkOutlineWidth * vs, color, m_look.m_stopLetter, MarkShape::Plain,
                             mark.m_name, (mark.m_isChosen ? kChosenPointFontSize : kRoutePointFontSize) * vs});
    auto & place = frame.m_labels.emplace_back();
    place.m_position = center;
    place.m_takenRadius = radius * vs;
    place.m_priority = kRoutePointPriority;
    place.m_kind = cpu_render::OverlayKind::RoutePoint;
  }

  if (!m_route.empty())
    addFinish(toScreen(m_route.back()));
  return frame;
}
}  // namespace wearable
