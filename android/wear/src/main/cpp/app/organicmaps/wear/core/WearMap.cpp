#include "app/organicmaps/wear/core/WearMap.hpp"

#include "app/organicmaps/wear/core/Bytes.hpp"
#include "app/organicmaps/wear/core/WearCatalog.hpp"
#include "app/organicmaps/wear/core/WearPlatform.hpp"

#include "wearable/place_info.hpp"

#include "geometry/mercator.hpp"

#include "base/logging.hpp"
#include "base/timer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <set>
#include <variant>

namespace wear
{
namespace
{
// Labels are placed again at most this often while the map moves; between, the placed ones move with it,
// as on watchOS (MWMWatchMap.mm).
double constexpr kLabelsIntervalSeconds = 0.15;

class Writer
{
public:
  void U8(uint8_t v) { m_bytes.push_back(v); }
  void I32(int32_t v) { Raw(&v, sizeof(v)); }
  void U32(uint32_t v) { Raw(&v, sizeof(v)); }
  void F32(float v) { Raw(&v, sizeof(v)); }
  void Str(std::string const & s)
  {
    I32(static_cast<int32_t>(s.size()));
    Raw(s.data(), s.size());
  }
  void Points(std::vector<m2::PointF> const & points)
  {
    I32(static_cast<int32_t>(points.size()));
    for (auto const & p : points)
    {
      F32(p.x);
      F32(p.y);
    }
  }
  void Line(cpu_render::LineStyle const & style)
  {
    U32(style.m_color);
    F32(style.m_width);
    U8(static_cast<uint8_t>(style.m_cap));
    U8(static_cast<uint8_t>(style.m_join));
    I32(static_cast<int32_t>(style.m_dashes.size()));
    for (float const d : style.m_dashes)
      F32(d);
    if (!style.m_dashes.empty())
      F32(style.m_dashPhase);
  }
  void F64(double v) { Raw(&v, sizeof(v)); }
  void Rect(m2::RectF const & r)
  {
    F32(r.minX());
    F32(r.minY());
    F32(r.maxX());
    F32(r.maxY());
  }
  void Text(cpu_render::PlacedText const & text)
  {
    Str(text.m_text);
    F32(text.m_style.m_fontSize);
    U32(text.m_style.m_color);
    U32(text.m_style.m_haloColor);
    F32(text.m_center.x);
    F32(text.m_center.y);
    F32(text.m_angle);
    I32(static_cast<int32_t>(text.m_letters.size()));
    for (auto const & letter : text.m_letters)
    {
      Str(letter.m_text);
      F32(letter.m_offset.x);
      F32(letter.m_offset.y);
      F32(letter.m_angle);
    }
  }
  void Capsule(cpu_render::PlacedCapsule const & capsule)
  {
    Text(capsule.m_text);
    F32(static_cast<float>(capsule.m_rect.SizeX()));
    F32(static_cast<float>(capsule.m_rect.SizeY()));
    U32(capsule.m_fillColor);
    U32(capsule.m_edgeColor);
    F32(capsule.m_text.m_style.m_fontSize * cpu_render::kCapsuleEdgeShare);
  }
  std::vector<uint8_t> && Take() { return std::move(m_bytes); }

private:
  // Android's ABIs are all little-endian, as the Kotlin reader expects.
  void Raw(void const * p, size_t size)
  {
    auto const * b = static_cast<uint8_t const *>(p);
    m_bytes.insert(m_bytes.end(), b, b + size);
  }

  std::vector<uint8_t> m_bytes;
};

// Background color, tile size, then the primitives in draw order: 0 area (fill, triangles, outline segments
// and their style when there are any), 1 line (style, points), 2 shade (width, height, premultiplied RGBA), 3 line
// layer (opacity, the rect covered, lines).
std::vector<uint8_t> WriteDisplayList(cpu_render::DisplayList const & list)
{
  Writer w;
  w.U32(list.m_backgroundColor);
  w.U32(list.m_tileSizePx);
  w.I32(static_cast<int32_t>(list.m_geometry.size()));
  for (auto const & primitive : list.m_geometry)
  {
    if (auto const * area = std::get_if<cpu_render::AreaPrimitive>(&primitive))
    {
      w.U8(0);
      w.U32(area->m_fillColor);
      w.Points(area->m_triangles);
      w.Points(area->m_outlineSegments);
      if (!area->m_outlineSegments.empty())
        w.Line(area->m_outline);
    }
    else if (auto const * line = std::get_if<cpu_render::LinePrimitive>(&primitive))
    {
      w.U8(1);
      w.Line(line->m_style);
      w.Points(line->m_points);
    }
    else if (auto const * layer = std::get_if<cpu_render::LineLayerPrimitive>(&primitive))
    {
      w.U8(3);
      w.F32(layer->m_opacity);
      w.Rect(layer->m_rect);
      w.I32(static_cast<int32_t>(layer->m_lines.size()));
      for (auto const & l : layer->m_lines)
      {
        w.Line(l.m_style);
        w.Points(l.m_points);
      }
    }
    else
    {
      auto const & shade = std::get<cpu_render::ShadePrimitive>(primitive);
      w.U8(2);
      w.U32(shade.m_width);
      w.U32(shade.m_height);
      w.I32(static_cast<int32_t>(shade.m_rgba.size()));
      for (uint8_t const b : shade.m_rgba)
        w.U8(b);
    }
  }
  return w.Take();
}

// Areas (rings of points, fill, outline style), lines (style, points), marks (center, radius, outline width, color,
// outline color, shape: wearable::MarkShape, letter, its size).
std::vector<uint8_t> WriteUserFrame(wearable::UserFrame const & frame)
{
  Writer w;
  w.I32(static_cast<int32_t>(frame.m_areas.size()));
  for (auto const & area : frame.m_areas)
  {
    w.I32(static_cast<int32_t>(area.m_rings.size()));
    for (auto const & ring : area.m_rings)
      w.Points(ring);
    w.U32(area.m_fillColor);
    w.Line(area.m_outline);
  }
  w.I32(static_cast<int32_t>(frame.m_lines.size()));
  for (auto const & line : frame.m_lines)
  {
    w.Line(line.m_style);
    w.Points(line.m_points);
  }
  w.I32(static_cast<int32_t>(frame.m_marks.size()));
  for (auto const & mark : frame.m_marks)
  {
    w.F32(mark.m_center.x);
    w.F32(mark.m_center.y);
    w.F32(mark.m_radius);
    w.F32(mark.m_outlineWidth);
    w.U32(mark.m_color);
    w.U32(mark.m_outlineColor);
    w.U8(static_cast<uint8_t>(mark.m_shape));
    w.Str(mark.m_letter);
    w.F32(mark.m_letterSize);
  }
  return w.Take();
}

std::vector<uint8_t> WriteMarkParts(std::vector<wearable::PickMarkPart> const & parts)
{
  Writer w;
  w.I32(static_cast<int32_t>(parts.size()));
  for (auto const & part : parts)
  {
    w.I32(static_cast<int32_t>(part.m_color));
    w.F32(static_cast<float>(part.m_width));
    w.I32(static_cast<int32_t>(part.m_line.size()));
    for (auto const & p : part.m_line)
    {
      w.F32(static_cast<float>(p.x));
      w.F32(static_cast<float>(p.y));
    }
  }
  return w.Take();
}
}  // namespace

WearMap::WearMap(float visualScale, std::string const & language)
  : m_framework([&]
{
  wearable::WearableFramework::Params params;
  params.m_visualScale = visualScale;
  params.m_lang = language;
  return params;
}())
{}

size_t WearMap::RegisterMaps(std::string const & dir)
{
  size_t const count = m_framework.RegisterMaps(dir);
  LOG(LINFO, ("Registered", count, "maps in", dir));
  UpdateRegions();
  if (m_search)
    m_search->OnMapsChanged();
  m_needsPlacement = true;
  return count;
}

bool WearMap::RegisterMap(std::string const & path)
{
  bool const registered = m_framework.RegisterMap(path);
  UpdateRegions();
  if (m_search)
    m_search->OnMapsChanged();
  m_needsPlacement = true;
  return registered;
}

bool WearMap::DeregisterMap(std::string const & path)
{
  bool const deregistered = m_framework.DeregisterMap(path);
  UpdateRegions();
  if (m_search)
    m_search->OnMapsChanged();
  m_needsPlacement = true;
  return deregistered;
}

std::vector<double> WearMap::GetCountryMapsBounds() const
{
  m2::RectD const rect = m_framework.GetCountryMapsBounds();
  if (rect.IsEmptyInterior())
    return {};
  ms::LatLon const sw = mercator::ToLatLon(rect.LeftBottom());
  ms::LatLon const ne = mercator::ToLatLon(rect.RightTop());
  return {sw.m_lat, sw.m_lon, ne.m_lat, ne.m_lon};
}

std::string WearMap::GetSymbolsPng() const
{
  return m_framework.ReadSymbolsPng();
}

wearable::Viewport WearMap::MakeViewport(View const & view)
{
  wearable::Viewport viewport{mercator::FromLatLon(view.m_lat, view.m_lon),
                              wearable::WearableFramework::ClampZoom(view.m_zoom), view.m_widthPx, view.m_heightPx};
  viewport.m_heading = view.m_headingDegrees * M_PI / 180;
  viewport.m_centerOffsetPx = view.m_centerOffsetPx;
  viewport.m_tilt = wearable::MakeTilt(view.m_tiltDegrees, view.m_heightPx);
  return viewport;
}

wearable::Frame WearMap::MakeFrame(View const & view)
{
  return wearable::WearableFramework::GetFrame(MakeViewport(view), view.m_marginPx);
}

bool WearMap::SetStyle(bool outdoors, wearable::View view)
{
  MapStyle const style = wearable::GetMapStyle(view, outdoors);
  if (style == m_framework.GetStyle())
    return false;
  m_framework.SetStyle(style);
  m_needsPlacement = true;
  return true;
}

bool WearMap::SetOuting(wearable::Outing const & outing)
{
  if (!m_framework.SetOuting(outing))
    return false;
  m_needsPlacement = true;
  return true;
}

void WearMap::SetTrails(bool hiking, bool cycling)
{
  m_framework.SetTrailsVisible(hiking, cycling);
  m_needsPlacement = true;
}

void WearMap::SetTerrainVisible(bool visible)
{
  m_framework.SetTerrainVisible(visible);
  m_needsPlacement = true;
}

size_t WearMap::RegisterTerrain(std::string const & dir)
{
  m_needsPlacement = true;
  return m_framework.RegisterTerrain(dir);
}

void WearMap::DeregisterTerrain(std::vector<std::string> const & ids)
{
  m_framework.DeregisterTerrain(ids);
  m_needsPlacement = true;
}

std::vector<uint8_t> WearMap::GetMapVersions() const
{
  auto const versions = m_framework.GetMapVersions();
  Writer w;
  w.I32(static_cast<int32_t>(versions.size()));
  for (auto const & [id, version] : versions)
  {
    w.Str(id);
    w.F64(static_cast<double>(version));
  }
  return w.Take();
}

void WearMap::SetLargeFont(bool large)
{
  m_framework.SetLargeFont(large);
  m_needsPlacement = true;
}

void WearMap::InvalidateTiles()
{
  // The labels of the tiles go with them (MWMWatchMap.invalidateTiles).
  m_framework.SetTerrainVisible(m_framework.IsTerrainVisible());
  m_needsPlacement = true;
}

std::vector<float> WearMap::GetFrame(View const & view)
{
  auto const ground = MakeFrame(view).m_ground;
  return {static_cast<float>(ground.m_widthPx), static_cast<float>(ground.m_heightPx), ground.m_centerOffsetPx.x,
          ground.m_centerOffsetPx.y};
}

bool WearMap::IsSeen(View const & view, std::vector<float> const & px, float sparePx)
{
  std::vector<m2::PointF> points;
  for (size_t i = 0; i + 1 < px.size(); i += 2)
    points.emplace_back(px[i], px[i + 1]);
  return wearable::WearableFramework::IsSeen(MakeFrame(view), points, sparePx);
}

std::vector<float> WearMap::GetVisibleTiles(View const & view) const
{
  wearable::Frame const frame = MakeFrame(view);
  wearable::TileSpace const space = wearable::WearableFramework::GetTileSpace(frame.m_ground);
  auto const tiles = m_framework.GetVisibleTiles(frame);
  std::vector<float> out = {space.m_anchor.x, space.m_anchor.y, static_cast<float>(space.m_heading),
                            static_cast<float>(space.m_viewport.m_widthPx),
                            static_cast<float>(space.m_viewport.m_heightPx)};
  out.reserve(out.size() + tiles.size() * 7);
  for (auto const & tile : tiles)
  {
    auto const & r = tile.m_screenRect;
    out.insert(out.end(), {static_cast<float>(tile.m_key.m_x), static_cast<float>(tile.m_key.m_y),
                           static_cast<float>(tile.m_key.m_zoom), r.minX(), r.minY(), r.maxX(), r.maxY()});
  }
  return out;
}

std::vector<int32_t> WearMap::GetTilePlan(View const & end, wearable::TileStep step,
                                          std::vector<int32_t> const & rendered) const
{
  std::set<cpu_render::TileKey> keys;
  for (size_t i = 0; i + 2 < rendered.size(); i += 3)
    keys.insert({rendered[i], rendered[i + 1], rendered[i + 2]});
  auto const plan = m_framework.GetTilePlan(MakeViewport(end), end.m_marginPx, step,
                                            [&](cpu_render::TileKey const & key) { return keys.contains(key); });
  std::vector<int32_t> out = {static_cast<int32_t>(plan.m_awaited), static_cast<int32_t>(plan.m_toRender.size())};
  for (auto const * tiles : {&plan.m_toRender, &plan.m_kept})
    for (auto const & key : *tiles)
      out.insert(out.end(), {key.m_x, key.m_y, key.m_zoom});
  return out;
}

std::vector<uint8_t> WearMap::RenderTile(int x, int y, int zoom)
{
  base::Timer timer;
  cpu_render::DisplayList const list = m_framework.RenderTile({x, y, zoom});
  LOG(LDEBUG, ("Tile", x, y, zoom, timer.ElapsedSeconds() * 1000, "ms,", list.m_geometry.size(), "primitives"));
  m_needsPlacement = true;
  return WriteDisplayList(list);
}

// Moved flag, then the icons (rect in the atlas, rect on the screen), the labels (text, font size, color, halo color,
// center, angle, the letters of a name along a bend: text, place from the center, angle), the capsules (a label, width,
// height, fill, the color and the width of its edge), the badges (whether a dot, center, radius, the symbol's size,
// fill, the symbol's color) and, after its flag, the capsule of the way's name, its center from the user's position.
std::vector<uint8_t> WearMap::PlaceOverlays(View const & view, cpu_render::TextMeasurer const & measurer)
{
  wearable::Frame const frame = MakeFrame(view);
  wearable::Viewport const & ground = frame.m_ground;
  double const now = base::Timer::LocalTime();
  bool const isMoved = !m_needsPlacement && frame.IsMoved(m_placedFrame);
  m2::PointD const & placedCenter = m_placedFrame.m_ground.m_center;
  if (isMoved && ground.m_center == placedCenter && !m_hasMovedLabels)
  {
    // The same frame: the labels stay.
  }
  else if (isMoved && now - m_placedTime < kLabelsIntervalSeconds)
  {
    m2::PointF const from = m_framework.ToScreen(m_placedFrame.m_ground, placedCenter);
    m2::PointF const to = m_framework.ToScreen(ground, placedCenter);
    m_placed.Shift(to - from);
    m_hasMovedLabels = true;
  }
  else
  {
    auto const tiles = m_framework.GetVisibleTiles(frame);
    // The marks' names first, as the watchOS app places them before the map's labels.
    m_placed = m_framework.PlaceOverlays(frame, tiles, measurer, m_framework.GetUserFrame(frame).m_labels);
    m_placedTime = now;
    m_needsPlacement = false;
    m_hasMovedLabels = false;
  }
  m_placedFrame = frame;

  Writer w;
  w.U8(m_hasMovedLabels ? 1 : 0);
  auto const & atlas = m_framework.GetSymbolAtlas();
  w.I32(static_cast<int32_t>(m_placed.m_symbols.size()));
  for (auto const & symbol : m_placed.m_symbols)
  {
    auto const * rect = atlas.Find(symbol.m_name);
    w.Rect(rect ? *rect : m2::RectF());
    w.Rect(symbol.m_rect);
  }
  w.I32(static_cast<int32_t>(m_placed.m_texts.size()));
  for (auto const & text : m_placed.m_texts)
    w.Text(text);
  w.I32(static_cast<int32_t>(m_placed.m_capsules.size()));
  for (auto const & capsule : m_placed.m_capsules)
    w.Capsule(capsule);
  w.I32(static_cast<int32_t>(m_placed.m_badges.size()));
  for (auto const & badge : m_placed.m_badges)
  {
    w.U8(badge.m_isDot ? 1 : 0);
    w.F32(badge.m_center.x);
    w.F32(badge.m_center.y);
    w.F32(badge.m_radius);
    w.F32(badge.m_symbolSize);
    w.U32(badge.m_fillColor);
    w.U32(badge.m_symbolColor);
  }
  w.U8(m_placed.m_wayName ? 1 : 0);
  if (m_placed.m_wayName)
    w.Capsule(*m_placed.m_wayName);
  return w.Take();
}
void WearMap::SetMarks(std::vector<wearable::UserMark> && marks)
{
  m_marks = std::move(marks);
  UpdateUserLayer();
}

void WearMap::SetHighlight(std::vector<std::vector<m2::PointD>> && lines, uint32_t argb)
{
  m_highlight.clear();
  for (auto & line : lines)
    m_highlight.push_back({std::move(line), argb, true /* selected */});
  UpdateUserLayer();
}

void WearMap::SetTracks(std::vector<wearable::UserLine> && tracks)
{
  m_tracks = std::move(tracks);
  UpdateUserLayer();
}

void WearMap::SetNamePlacement(wearable::UserLayer::NamePlacement placement)
{
  m_framework.GetUserLayer().SetNamePlacement(placement);
  m_needsPlacement = true;
}

void WearMap::UpdateUserLayer()
{
  auto lines = m_tracks;
  lines.insert(lines.end(), m_highlight.begin(), m_highlight.end());
  auto marks = m_marks;
  m_framework.GetUserLayer().SetTracksAndBookmarks(std::move(lines), std::move(marks));
  m_needsPlacement = true;
}

std::vector<uint8_t> WearMap::GetUserFrame(View const & view) const
{
  return WriteUserFrame(m_framework.GetUserFrame(MakeFrame(view)));
}

std::vector<uint8_t> WearMap::PlaceAt(float x, float y, float radiusPx, float iconRadiusPx)
{
  auto const [nearest, distance] =
      wearable::WearableFramework::GetTapped(m_placedFrame, m_placed, {x, y}, radiusPx, iconRadiusPx);
  Writer w;
  if (!nearest)
  {
    w.U8(0);
    return w.Take();
  }
  m_picked = nearest->m_featureId;
  ms::LatLon const latLon = mercator::ToLatLon(m_framework.FromScreen(m_placedFrame.m_ground, nearest->m_anchor));
  w.U8(1);
  w.Str(nearest->m_name);
  w.F64(latLon.m_lat);
  w.F64(latLon.m_lon);
  w.F32(distance);
  w.U8(nearest->m_featureId.IsValid() ? 1 : 0);
  return w.Take();
}

std::vector<uint8_t> WearMap::Pick(double lat, double lon, double zoom, std::optional<ms::LatLon> const & position,
                                   std::vector<wearable::PickStop> const & stops,
                                   std::optional<wearable::PointDirection::Target> const & direction)
{
  m_pick = m_framework.Pick(m_placedFrame, m_placed, mercator::FromLatLon(lat, lon), zoom, m_pick, stops, direction);
  m_picked = m_pick.m_featureId;
  std::optional<m2::PointD> user;
  if (position)
    user = mercator::FromLatLon(*position);
  ms::LatLon const latLon = mercator::ToLatLon(m_pick.m_point);
  Writer w;
  w.U8(static_cast<uint8_t>(m_pick.m_kind));
  w.Str(m_pick.m_name);
  w.F64(latLon.m_lat);
  w.F64(latLon.m_lon);
  w.Str(wearable::GetPickDetail(m_pick, user));
  w.U8(m_pick.m_featureId.IsValid() ? 1 : 0);
  return w.Take();
}

std::vector<uint8_t> WearMap::GetPickMark(wearable::View view, bool hasTarget)
{
  return WriteMarkParts(wearable::GetPickMark(view, hasTarget));
}

std::vector<double> WearMap::GetDirectionMarks(View const & view, ms::LatLon const & target,
                                               std::optional<ms::LatLon> const & position,
                                               wearable::screen::Screen const & screen, double panelWidth,
                                               m2::PointD const & textSize,
                                               std::optional<m2::RectD> const & wayName) const
{
  std::optional<m2::PointD> user;
  if (position)
    user = mercator::FromLatLon(*position);
  auto const marks = m_framework.GetDirectionMarks(MakeViewport(view), mercator::FromLatLon(target), user, screen,
                                                   panelWidth, textSize, wayName);
  // Told by a flag: -ffast-math makes nothing of a NaN.
  std::vector<double> values;
  for (auto const & mark : {marks.m_target, marks.m_edge, marks.m_text})
  {
    auto const point = mark.value_or(m2::PointD::Zero());
    values.insert(values.end(), {mark ? 1.0 : 0.0, point.x, point.y});
  }
  values.push_back(marks.m_angle);
  return values;
}

std::vector<uint8_t> WearMap::GetDirectionMark(wearable::View view, bool isEdge)
{
  return WriteMarkParts(isEdge ? wearable::GetDirectionEdgeMark(view) : wearable::GetDirectionTargetMark(view));
}

// Title, secondary title, types, cuisines, opening hours, phones, operator, level, wheelchair, internet
// (feature::Internet), ATM, elevation, description, Wikipedia HTML.
std::vector<uint8_t> WearMap::GetPickedInfo(std::string const & language)
{
  if (!m_picked.IsValid())
    return {};
  auto const info = wearable::GetPlaceInfo(m_framework.GetDataSource(), m_picked, language);
  if (!info)
    return {};
  Writer w;
  w.Str(info->m_title);
  w.Str(info->m_secondaryTitle);
  w.Str(info->m_types);
  w.Str(info->m_cuisines);
  w.Str(info->m_openingHours);
  w.I32(static_cast<int32_t>(info->m_phones.size()));
  for (auto const & phone : info->m_phones)
    w.Str(phone);
  w.Str(info->m_operator);
  w.Str(info->m_level);
  w.Str(info->m_wheelchair);
  w.U8(static_cast<uint8_t>(info->m_internet));
  w.U8(info->m_hasAtm ? 1 : 0);
  w.Str(info->m_elevation);
  w.Str(info->m_description);
  w.Str(info->m_wikiDescription);
  return w.Take();
}

double WearMap::GetElevation(double lat, double lon) const
{
  auto const elevation = m_framework.GetElevation(mercator::FromLatLon(lat, lon));
  return elevation ? *elevation : std::numeric_limits<double>::quiet_NaN();
}
wearable::PlaceSearch & WearMap::GetSearch()
{
  if (!m_search)
    m_search =
        std::make_unique<wearable::PlaceSearch>(m_framework.GetDataSource(), WearPlatform::Instance().Language());
  return *m_search;
}

void WearMap::SetRoute(std::vector<m2::PointD> && points, std::vector<wearable::RouteBreak> const & breaks,
                       std::string const & name, std::vector<uint32_t> const & ground)
{
  m_framework.GetUserLayer().SetRoute(std::move(points), breaks, name, ground);
  m_needsPlacement = true;
}

void WearMap::SetApproach(std::vector<m2::PointD> && points)
{
  m_framework.GetUserLayer().SetApproach(std::move(points));
  m_needsPlacement = true;
}

void WearMap::SetOtherWays(std::vector<uint8_t> && ways, std::vector<std::string> && labels)
{
  std::vector<wearable::OtherWayLine> lines;
  if (!ways.empty())
  {
    ByteReader reader(std::move(ways));
    lines.resize(static_cast<size_t>(reader.Raw<int32_t>()));
    for (size_t i = 0; i < lines.size(); ++i)
    {
      lines[i].m_points = reader.LatLons();
      lines[i].m_ownParts.resize(static_cast<size_t>(reader.Raw<int32_t>()));
      for (auto & part : lines[i].m_ownParts)
        part = reader.LatLons();
      reader.Raw<int32_t>();
      lines[i].m_label = std::move(labels[i]);
    }
  }
  m_framework.GetUserLayer().SetOtherWays(std::move(lines));
  m_needsPlacement = true;
}

int WearMap::GetOtherWayAt(float x, float y, float radiusPx) const
{
  auto const way = m_framework.GetOtherWayAt(m_placedFrame.GetTilted(), {x, y}, radiusPx);
  return way ? static_cast<int>(*way) : -1;
}

void WearMap::SetOutingMarks(std::vector<m2::PointD> && marks)
{
  m_framework.GetUserLayer().SetOutingMarks(std::move(marks));
  m_needsPlacement = true;
}

void WearMap::UpdateRegions()
{
  std::vector<std::vector<m2::PointD>> rings;
  WearCatalog::With([&](wearable::MapsCatalog & catalog)
  {
    for (auto const & id : m_framework.GetCountries())
      for (auto & ring : catalog.GetBorders(id))
        rings.push_back(std::move(ring));
  });
  m_framework.GetUserLayer().SetRegions(std::move(rings));
}

std::vector<uint8_t> WearMap::GetMissingMapAt(double lat, double lon)
{
  Writer w;
  auto const node = WearCatalog::With([&](wearable::MapsCatalog & catalog)
  { return catalog.GetMapAt(mercator::FromLatLon(lat, lon)); });
  auto const countries = m_framework.GetCountries();
  if (!node || std::find(countries.begin(), countries.end(), node->m_id) != countries.end())
  {
    w.U8(0);
    return w.Take();
  }
  w.U8(1);
  w.Str(node->m_id);
  w.Str(node->m_name);
  w.F64(static_cast<double>(node->m_sizeBytes));
  return w.Take();
}
}  // namespace wear
