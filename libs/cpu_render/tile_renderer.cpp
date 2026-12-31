#include "cpu_render/tile_renderer.hpp"

#include "cpu_render/bent_text.hpp"
#include "cpu_render/hillshade.hpp"
#include "cpu_render/outdoor_places.hpp"

// TODO: include indexer/feature_stylist.hpp after the stylist moves to indexer (docs/WEARABLES.md, seam 1).
#include "drape_frontend/stylist.hpp"

#include "indexer/data_source.hpp"
#include "indexer/drawing_rule_def.hpp"
#include "indexer/drawing_rules.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_algo.hpp"
#include "indexer/feature_data.hpp"
#include "indexer/feature_utils.hpp"
#include "indexer/ftypes_matcher.hpp"
#include "indexer/scales.hpp"

#include "terrain/isolines_tracer.hpp"
#include "terrain/terrain_data.hpp"
#include "terrain/terrain_utils.hpp"

#include "platform/measurement_utils.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"
#include "base/stl_helpers.hpp"
#include "base/string_utils.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <map>
#include <numbers>
#include <optional>
#include <tuple>
#include <utility>

namespace cpu_render
{
namespace
{
double constexpr kMinFontSizePx = 8.0;
// Lengths in points, multiplied by the visual scale to get pixels.
// Lines and area outlines that cross the tile border must still be drawn up to the border.
double constexpr kClipMargin = 16.0;
// Line points closer than this to the previous point are dropped.
float constexpr kMinPointStep = 0.25f;
// Of the contour lines from afar: their many small turns are not seen there.
float constexpr kFarContourPointStep = 3.0f;
// Text along a line is placed only on a nearly straight part of it.
float constexpr kMinPathTextLength = 24.0f;
// Of the font's size, the letters of a name on the average: tiles do not measure texts.
float constexpr kNarrowLetter = 0.4f;
float constexpr kUsualLetter = 0.55f;
float constexpr kWideLetter = 0.7f;
// Between two zooms a tile is drawn bigger and smaller by this.
float constexpr kMaxTileScale = std::numbers::sqrt2_v<float>;
float const kMaxPathTextTurnCos = static_cast<float>(std::cos(15.0 * std::numbers::pi / 180.0));

// Hiking and cycling routes are drawn from this zoom, as in drape.
int constexpr kRelationsMinZoom = 12;
// From here out the dashes of the paths and tracks of a forest run together into noise, and say nothing: only the
// routes along them are drawn.
int constexpr kNoPathsMaxZoom = 12;
// From here out a town's cycleways are but scraps.
int constexpr kNoCyclewaysMaxZoom = 11;
// The terrain is read wider than the tile, as drape's GetTerrainReadRect: contour lines end on the edge
// of the read mesh, and the shading needs the heights around the tile.
double constexpr kTerrainReadScale = 1.6;
// The hill shading is smooth: a pixel per this many tile pixels is enough and four times cheaper.
uint32_t constexpr kShadeDownscale = 2;
// The phone's shadows turn the watch's dark ground black: a share of their opacity.
double constexpr kDarkShadeStrength = 0.7;
// Mixes the color with white by the fraction, keeping its alpha.
ColorArgb Lighten(ColorArgb color, float fraction)
{
  auto const mix = [fraction](uint32_t channel)
  { return static_cast<uint32_t>(channel + (255 - channel) * fraction + 0.5f) & 0xFF; };
  return (color & 0xFF000000) | (mix((color >> 16) & 0xFF) << 16) | (mix((color >> 8) & 0xFF) << 8) | mix(color & 0xFF);
}

// From here out the shading tells the shape of the mountains: a few pale contour lines, none of them an index one.
int constexpr kFarContourZoom = terrain::kMinIsolinesZoom;

// Outdoors every fourth or fifth contour line is an index one, bolder and with its height: their color is of the style,
// all the rest is here. Nearer than some 6 points on a slope of 45 degrees the lines would run together.
struct ContourSteps
{
  int32_t m_step;
  // 0 for none.
  int32_t m_index;
};
struct ContourZoom
{
  int m_minZoom;
  ContourSteps m_meters;
  ContourSteps m_feet;
};
// At zoom 14 each 200 m, not 250: rounder heights, and all of them are index lines at zoom 15 too.
std::array<ContourZoom, 6> constexpr kContourSteps = {{{16, {10, 50}, {20, 100}},
                                                       {15, {20, 100}, {50, 250}},
                                                       {14, {50, 200}, {100, 500}},
                                                       {13, {100, 500}, {200, 1000}},
                                                       {12, {200, 1000}, {500, 2500}},
                                                       {kFarContourZoom, {500, 0}, {2000, 0}}}};
// Of the coarsest class both in meters and in feet (terrain::IsolinesStyle).
int32_t constexpr kCoarsestContour = 2000;

double constexpr kIndexContourWidth = 1.1;
double constexpr kContourWidth = 0.7;

ColorArgb GetContourAlpha(MapStyle style, bool isIndex)
{
  // Its lines are of light sand, the brightest over their ground.
  if (style == MapStyleOutdoorsWatchDark)
    return isIndex ? 0x80 : 0x3A;
  return isIndex ? 0xB4 : 0x5C;
}

// The other styles, as the phone's, but its lines are hardly seen on a watch screen, above all the dark style's: wider
// here, and in the dark style mixed with white.
float constexpr kIsolineWidthScale = 1.5f;
float constexpr kDarkIsolineLighten = 0.35f;
// As drape: the contour lines just below the shading, which starts the foreground.
double constexpr kIsolinesDepth = drule::kMinLayeredDepthFg - 1;
double constexpr kShadeDepth = drule::kMinLayeredDepthFg;
// 3D buildings: from the zoom where buildings show, seen from the south: a meter of height raises the
// roof by this many meters of the map. The query reaches this far south for the roofs of the next tile.
int constexpr kBuildings3dMinZoom = 16;
double constexpr kBuildings3dLift = 0.6;
double constexpr kBuildings3dMaxRoofPx = 96;
// As drape's RuleDrawer: heights from the metadata, a level is 3 m, and 3 m without either.
double constexpr kMetersPerLevel = 3.0;
double constexpr kDefaultBuildingHeight = 3.0;
// The walls are darker than the roof.
double constexpr kWallShade = 0.78;

double GetHeightMeters(FeatureType & f, feature::Metadata::EType heightType, feature::Metadata::EType levelsType,
                       double defaultMeters)
{
  double meters = 0;
  if (auto const height = f.GetMetadata(heightType); !height.empty() && strings::to_double(height, meters))
    return meters;
  if (auto const levels = f.GetMetadata(levelsType); !levels.empty() && strings::to_double(levels, meters))
    return meters * kMetersPerLevel;
  return defaultMeters;
}

ColorArgb Darken(ColorArgb color, double factor)
{
  auto const channel = [&](int shift)
  { return static_cast<ColorArgb>(std::lround(((color >> shift) & 0xFF) * factor)) << shift; };
  return (color & 0xFF000000) | channel(16) | channel(8) | channel(0);
}

// drules keep alpha inverted: 0 is opaque.
ColorArgb ToArgb(uint32_t ruleColor)
{
  return (ruleColor & 0x00FFFFFF) | ((255 - (ruleColor >> 24)) << 24);
}

TextStyle ToTextStyle(drule::CaptionDef const & def, double visualScale)
{
  TextStyle style;
  style.m_fontSize = static_cast<float>(std::max(kMinFontSizePx, def.height * visualScale));
  style.m_color = ToArgb(def.color);
  if (def.stroke_color != 0)
    style.m_haloColor = ToArgb(def.stroke_color);
  return style;
}

// Several routes take turns along one band; more than three are not told apart (our choice).
size_t constexpr kMaxTrailColors = 3;
float constexpr kTrailsOpacity = 0.62f;
// The bright dashes of Neon Blue's paths would be seen before the band under them.
ColorArgb constexpr kNeonPathOnTrailAlpha = 0x70;
// Over the relief, under every road.
double constexpr kTrailsDepth = kShadeDepth + 0.5;

LineStyle ToLineStyle(drule::LineDef const & def, double visualScale)
{
  LineStyle style;
  style.m_color = ToArgb(def.color);
  style.m_width = static_cast<float>(std::max(def.width * visualScale, 1.0));
  if (def.dashdot)
    for (float const d : def.dashdot->dd)
      style.m_dashes.push_back(static_cast<float>(d * visualScale));
  switch (def.cap)
  {
  case drule::LineCap::Round: style.m_cap = LineCap::Round; break;
  case drule::LineCap::Butt: style.m_cap = LineCap::Butt; break;
  case drule::LineCap::Square: style.m_cap = LineCap::Square; break;
  }
  switch (def.join)
  {
  case drule::LineJoin::Round: style.m_join = LineJoin::Round; break;
  case drule::LineJoin::Bevel:
  case drule::LineJoin::No: style.m_join = LineJoin::Bevel; break;
  }
  return style;
}

// Edges that belong to one triangle only: the outline of a triangulated area.
std::vector<m2::PointF> GetBoundarySegments(std::vector<m2::PointF> const & triangles)
{
  auto const less = [](m2::PointF const & a, m2::PointF const & b) { return std::tie(a.x, a.y) < std::tie(b.x, b.y); };
  using Edge = std::pair<m2::PointF, m2::PointF>;
  std::vector<Edge> edges;
  edges.reserve(triangles.size());
  for (size_t i = 0; i + 2 < triangles.size(); i += 3)
  {
    for (size_t j = 0; j < 3; ++j)
    {
      m2::PointF a = triangles[i + j];
      m2::PointF b = triangles[i + (j + 1) % 3];
      if (less(b, a))
        std::swap(a, b);
      edges.emplace_back(a, b);
    }
  }
  auto const edgeLess = [&](Edge const & l, Edge const & r)
  {
    if (less(l.first, r.first))
      return true;
    if (less(r.first, l.first))
      return false;
    return less(l.second, r.second);
  };
  std::sort(edges.begin(), edges.end(), edgeLess);

  std::vector<m2::PointF> segments;
  for (size_t i = 0; i < edges.size();)
  {
    size_t j = i + 1;
    while (j < edges.size() && edges[j] == edges[i])
      ++j;
    if (j - i == 1)
    {
      segments.push_back(edges[i].first);
      segments.push_back(edges[i].second);
    }
    i = j;
  }
  return segments;
}

// The longest chord over consecutive segments that keep the direction of the first one.
void FindStraightestPart(std::vector<m2::PointF> const & points, m2::PointF & bestFrom, m2::PointF & bestTo,
                         float & bestLength)
{
  for (size_t i = 0; i + 1 < points.size(); ++i)
  {
    m2::PointF const dir = points[i + 1] - points[i];
    float const dirLength = static_cast<float>(dir.Length());
    if (dirLength == 0)
      continue;
    size_t j = i + 1;
    while (j + 1 < points.size())
    {
      m2::PointF const next = points[j + 1] - points[j];
      float const nextLength = static_cast<float>(next.Length());
      if (nextLength > 0 && m2::DotProduct(dir, next) < kMaxPathTextTurnCos * dirLength * nextLength)
        break;
      ++j;
    }
    float const length = static_cast<float>(points[i].Length(points[j]));
    if (length > bestLength)
    {
      bestLength = length;
      bestFrom = points[i];
      bestTo = points[j];
    }
  }
}

class TileBuilder
{
public:
  TileBuilder(TileRenderer::Params const & params, TileKey const & key, uint32_t tileSizePx)
    : m_params(params)
    , m_zoom(key.m_zoom)
    , m_dataScale(std::min(key.m_zoom, scales::GetUpperScale()))
    , m_rect(GetTileRect(key))
    , m_pxPerUnit(tileSizePx / m_rect.SizeX())
  {
    m_clipRect = m_rect;
    double const margin = kClipMargin * params.m_visualScale / m_pxPerUnit;
    m_clipRect.Inflate(margin, margin);
    m_queryRect = m_rect;
    m_buildings3d = params.m_buildings3d && key.m_zoom >= kBuildings3dMinZoom;
    if (m_buildings3d)
    {
      m2::PointD const center = m_rect.Center();
      m_pxPerMeter = m_pxPerUnit / mercator::DistanceOnEarth({center.x - 0.5, center.y}, {center.x + 0.5, center.y});
      // The roofs of the buildings to the south reach into this tile.
      m_queryRect.setMinY(m_rect.minY() - kBuildings3dMaxRoofPx * params.m_visualScale / m_pxPerUnit);
    }
    m_minPointStepPx = static_cast<float>(kMinPointStep * params.m_visualScale);
    m_list.m_tileSizePx = tileSizePx;
    m_list.m_backgroundColor = 0xFF000000 | drule::GetRules(params.m_style).GetBgColor(key.m_zoom);
  }

  int GetDataScale() const { return m_dataScale; }
  m2::RectD const & GetQueryRect() const { return m_queryRect; }

  void operator()(FeatureType & f)
  {
    feature::TypesHolder const types(f);
    // As drape: building parts only for 3D buildings; contour lines come from the terrain files (see
    // AddTerrain).
    if (m_isIsoline(types) || (!m_buildings3d && m_isBuildingPart(types) && !m_isBuilding(types)))
      return;
    if (m_isCoastline(types) && IsCoveredByCountryMap(f))
      return;

    feature::GeomType const geomType = f.GetGeomType();
    // As in drape: roads of hiking and cycling routes take the outdoors rules, so that a route stays
    // continuous where its roads are hidden in the base style.
    std::vector<ColorArgb> trails;
    MapStyle style = m_params.m_style;
    // As drape's ApplyFeatureParams::IsRelationRoutes.
    if (m_zoom >= kRelationsMinZoom && geomType == feature::GeomType::Line && !m_params.m_relations.IsEmpty())
    {
      trails = GetTrailColors(f);
      if (!trails.empty() && !MapStyleIsOutdoors(style))
        style = MapStyleIsDark(style) ? MapStyleOutdoorsDark : MapStyleOutdoorsLight;
    }

    df::Stylist const s(f, static_cast<uint8_t>(m_zoom), m_params.m_lang, style);
    bool const hasPointStyle = s.m_symbolRule || s.m_captionRule || s.m_houseNumberRule;
    if (!s.m_areaRule && !hasPointStyle && s.m_lineRules.empty())
      return;
    // Reads the whole geometry, so goes after the cheap checks.
    m2::RectD const limitRect = f.GetLimitRect(m_dataScale);
    bool const is3d = geomType == feature::GeomType::Area && Is3dBuilding(f, types);
    if (!m_rect.IsIntersect(limitRect) && !(is3d && m_queryRect.IsIntersect(limitRect)))
      return;
    if (is3d)
    {
      if (s.m_areaRule)
        Add3dBuilding(f, *s.m_areaRule);
      if (hasPointStyle)
        AddPointOverlay(f, s, types, feature::GetCenter(f, m_dataScale));
      return;
    }

    if (geomType == feature::GeomType::Area)
      ProcessArea(f, s, types);
    else if (!s.m_lineRules.empty())
      ProcessLine(f, s, types, trails, style);
    else if (geomType == feature::GeomType::Point)
      AddPointOverlay(f, s, types, f.GetCenter());
  }

  void ReadTerrain()
  {
    if (!m_params.m_readTerrain || m_zoom < terrain::kMinIsolinesZoom || MapStyleIsVehicle(m_params.m_style))
      return;
    m2::RectD rect = m_rect;
    rect.Scale(kTerrainReadScale);
    terrain::TerrainData data;
    m_params.m_readTerrain(rect, m_zoom, data);
    if (!data.IsEmpty())
      AddTerrain(data);
  }

  DisplayList Finish()
  {
    auto bands = m_trailBands.Finish();
    if (!bands.empty())
    {
      // The dashes go over all the bands.
      m_trails.m_lines.insert(m_trails.m_lines.begin(), std::make_move_iterator(bands.begin()),
                              std::make_move_iterator(bands.end()));
      m_trails.m_opacity = kTrailsOpacity;
      m_items.push_back({kTrailsDepth, std::move(m_trails)});
    }
    std::stable_sort(m_items.begin(), m_items.end(),
                     [](Item const & l, Item const & r) { return l.m_depth < r.m_depth; });
    m_list.m_geometry.reserve(m_items.size());
    for (auto & item : m_items)
      m_list.m_geometry.push_back(std::move(item.m_primitive));
    m_items.clear();
    return std::move(m_list);
  }

private:
  struct Item
  {
    double m_depth;
    GeometryPrimitive m_primitive;
  };

  m2::PointF ToPx(m2::PointD const & p) const
  {
    return {static_cast<float>((p.x - m_rect.minX()) * m_pxPerUnit),
            static_cast<float>((m_rect.maxY() - p.y) * m_pxPerUnit)};
  }

  bool IsInsideTile(m2::PointF const & px) const
  {
    float const size = static_cast<float>(m_list.m_tileSizePx);
    return px.x >= 0 && px.y >= 0 && px.x < size && px.y < size;
  }

  // See RuleDrawer::CheckCoastlines.
  bool IsCoveredByCountryMap(FeatureType & f) const
  {
    if (m_zoom <= scales::GetUpperWorldScale() || !m_params.m_isCountryLoaded ||
        f.GetID().m_mwmId.GetInfo()->GetType() != MwmInfo::COASTS)
    {
      return false;
    }
    for (auto const & name : strings::Tokenize(f.GetDefaultName(), ";"))
      if (m_params.m_isCountryLoaded(name))
        return true;
    return false;
  }

  // See BaseApplyFeature::PriorityToDepth.
  double GetDepth(FeatureType & f, int priority, double areaDepth) const
  {
    double depth = priority;
    if (depth < drule::kBasePriorityBgTop)
      depth = areaDepth;
    else if (depth < drule::kBasePriorityFg)
      depth = drule::kBaseDepthBgTop + (depth - drule::kBasePriorityBgTop) * drule::kBgTopRangeFraction;
    int8_t const layer = f.GetLayer();
    if (layer != feature::LAYER_EMPTY)
      depth += layer * drule::kLayerPriorityRange;
    return depth;
  }

  // As drape's RuleDrawer: a building or its part, not on a bridge or in a tunnel, and not the outline of a
  // building drawn by its parts.
  bool Is3dBuilding(FeatureType & f, feature::TypesHolder const & types) const
  {
    if (!m_buildings3d || f.GetLayer() < 0)
      return false;
    bool const isPart = m_isBuildingPart(types);
    if (!(isPart || m_isBuilding(types)) || m_isBridgeOrTunnel(types))
      return false;
    return isPart || !m_isBuildingHasParts(types);
  }

  // The walls and the raised roof, drawn after the buildings to the north of it.
  void Add3dBuilding(FeatureType & f, drule::AreaRule const & rule)
  {
    std::vector<m2::PointF> base;
    f.ForEachTriangle([&](m2::PointD const & a, m2::PointD const & b, m2::PointD const & c)
    {
      base.push_back(ToPx(a));
      base.push_back(ToPx(b));
      base.push_back(ToPx(c));
    }, m_dataScale);
    if (base.empty())
      return;
    double const height = GetHeightMeters(f, feature::Metadata::FMD_HEIGHT, feature::Metadata::FMD_BUILDING_LEVELS,
                                          kDefaultBuildingHeight);
    double const minHeight =
        GetHeightMeters(f, feature::Metadata::FMD_MIN_HEIGHT, feature::Metadata::FMD_BUILDING_MIN_LEVEL, 0);
    auto const lift = [&](double meters)
    {
      return static_cast<float>(
          std::min(meters * kBuildings3dLift * m_pxPerMeter, kBuildings3dMaxRoofPx * m_params.m_visualScale));
    };
    float const top = lift(height), bottom = lift(minHeight);
    auto const raise = [](m2::PointF p, float dy) { return m2::PointF(p.x, p.y - dy); };

    AreaPrimitive roof;
    roof.m_fillColor = ToArgb(rule.color);
    m2::RectF bounds;
    for (auto const & p : base)
    {
      roof.m_triangles.push_back(raise(p, top));
      bounds.Add(p);
      bounds.Add(roof.m_triangles.back());
    }
    m2::RectF const tile(0, 0, m_list.m_tileSizePx, m_list.m_tileSizePx);
    if (!bounds.IsIntersect(tile))
      return;
    auto const outline = GetBoundarySegments(base);
    AreaPrimitive walls;
    walls.m_fillColor = Darken(roof.m_fillColor, kWallShade);
    for (size_t i = 0; i + 1 < outline.size(); i += 2)
    {
      m2::PointF const a0 = raise(outline[i], bottom), b0 = raise(outline[i + 1], bottom);
      m2::PointF const a1 = raise(outline[i], top), b1 = raise(outline[i + 1], top);
      walls.m_triangles.insert(walls.m_triangles.end(), {a0, b0, b1, a0, b1, a1});
    }
    if (rule.border && rule.border->width > 0)
    {
      roof.m_outline = ToLineStyle(*rule.border, m_params.m_visualScale);
      for (auto const & p : outline)
        roof.m_outlineSegments.push_back(raise(p, top));
      walls.m_outline = roof.m_outline;
      for (size_t i = 0; i + 1 < outline.size(); i += 2)
        walls.m_outlineSegments.insert(walls.m_outlineSegments.end(),
                                       {raise(outline[i], bottom), raise(outline[i], top)});
    }
    // Painter's order: the buildings to the south cover the ones to the north.
    double const depth = GetDepth(f, rule.priority, 0) + 0.5 * bounds.maxY() / (2 * m_list.m_tileSizePx);
    m_items.push_back({depth, std::move(walls)});
    m_items.push_back({depth + 1e-6, std::move(roof)});
  }

  void ProcessArea(FeatureType & f, df::Stylist const & s, feature::TypesHolder const & types)
  {
    if (s.m_areaRule)
    {
      AreaPrimitive area;
      area.m_fillColor = ToArgb(s.m_areaRule->color);
      f.ForEachTriangle([&](m2::PointD const & a, m2::PointD const & b, m2::PointD const & c)
      {
        m2::RectD bounds(a, b);
        bounds.Add(c);
        if (!m_clipRect.IsIntersect(bounds))
          return;
        area.m_triangles.push_back(ToPx(a));
        area.m_triangles.push_back(ToPx(b));
        area.m_triangles.push_back(ToPx(c));
      }, m_dataScale);

      if (!area.m_triangles.empty())
      {
        auto const & border = s.m_areaRule->border;
        // Drape outlines buildings only.
        if (border && border->width > 0 && border->color != s.m_areaRule->color && m_isBuilding(types))
        {
          area.m_outline = ToLineStyle(*border, m_params.m_visualScale);
          area.m_outlineSegments = GetBoundarySegments(area.m_triangles);
        }
        double const areaDepth = s.m_areaRule->priority < drule::kBasePriorityBgTop ? drule::CalcAreaBySizeDepth(f)
                                                                                    : drule::kBaseDepthBgBySize - 1;
        m_items.push_back({GetDepth(f, s.m_areaRule->priority, areaDepth), std::move(area)});
      }
    }

    if (s.m_symbolRule || s.m_captionRule || s.m_houseNumberRule)
      AddPointOverlay(f, s, types, feature::GetCenter(f, m_dataScale));
  }

  void ProcessLine(FeatureType & f, df::Stylist const & s, feature::TypesHolder const & types,
                   std::vector<ColorArgb> const & trails, MapStyle roadStyle)
  {
    auto const parts = MakeParts([&](auto const & fn) { f.ForEachPoint(fn, m_dataScale); }, m_minPointStepPx);
    if (parts.empty())
      return;

    bool const isPath = IsPath(types);
    float roadWidth = 0;
    for (drule::LineRule const * rule : s.m_lineRules)
    {
      // Symbols along lines are not supported yet.
      if (rule->pathsym)
        continue;
      bool const isCalmed = !trails.empty() && IsCycleLine(*rule, roadStyle);
      if (isCalmed)
      {
        // The line of a path for bicycles too goes under the path's own dashes, which are enough on a band.
        if (isPath)
          continue;
        rule = GetTrailRoads(roadStyle).m_footway;
      }
      LineStyle style = ToLineStyle(*rule, m_params.m_visualScale);
      if (!trails.empty() && isPath && roadStyle == MapStyleOutdoorsNeonBlue)
        style.m_color = (style.m_color & 0xFFFFFF) | (kNeonPathOnTrailAlpha << 24);
      roadWidth = std::max(roadWidth, style.m_width);
      if (m_zoom <= kNoPathsMaxZoom && (isPath || isCalmed) && !style.m_dashes.empty())
        continue;
      if (m_zoom <= kNoCyclewaysMaxZoom && types.HasWithSubclass(m_cycleway))
        continue;
      for (auto const & part : parts)
        m_items.push_back({GetDepth(f, rule->priority, 0), LinePrimitive{part.m_points, style}});
    }
    if (!trails.empty() && roadWidth > 0)
      AddTrails(trails, roadWidth, parts);

    if (s.m_pathtextRule && s.m_pathtextRule->primary && s.m_captionDescriptor.IsNameExists())
    {
      AddPathText(OverlayKind::Way, *s.m_pathtextRule, s.m_captionDescriptor.GetMainText(), f.GetRank(),
                  ToTextStyle(*s.m_pathtextRule->primary, m_textScale), parts);
    }
  }

  // How cycleways and footways are drawn at the tile's zoom; from the first zoom of trails on both are.
  struct TrailRoads
  {
    drule::LineRule const * m_cycleway = nullptr;
    drule::LineRule const * m_footway = nullptr;
  };

  TrailRoads const & GetTrailRoads(MapStyle style)
  {
    if (m_trailRoads.m_footway)
      return m_trailRoads;
    auto const & c = classif(style);
    auto const getLine = [&](char const * way)
    {
      drule::KeysT keys;
      c.GetObject(c.GetTypeByPath({"highway", way}))->GetSuitable(m_zoom, feature::GeomType::Line, keys);
      auto const key = std::find_if(keys.begin(), keys.end(), [](auto const & k) { return k.m_type == drule::line; });
      CHECK(key != keys.end(), (way, m_zoom, style));
      return drule::GetRules(style).Find(*key)->GetLine();
    };
    m_trailRoads = {getLine("cycleway"), getLine("footway")};
    return m_trailRoads;
  }

  // The blue or violet line of a cycleway fights with the band of a trail under it: there it is drawn as a footway.
  bool IsCycleLine(drule::LineRule const & rule, MapStyle style)
  {
    uint32_t constexpr kRgb = 0xFFFFFF;
    return (rule.color & kRgb) == (GetTrailRoads(style).m_cycleway->color & kRgb);
  }

  // `forEachPoint` calls its argument with the mercator points of the line.
  template <typename ForEachPoint>
  std::vector<LinePart> MakeParts(ForEachPoint && forEachPoint, float minStepPx) const
  {
    LineCutter cutter(m_rect, m_clipRect, m_pxPerUnit, minStepPx);
    forEachPoint([&](m2::PointD const & p) { cutter.Add(p); });
    return cutter.Finish();
  }

  // Contour lines and hill shading from the terrain files, as drape's RuleDrawer::DrawTerrain.
  void AddTerrain(terrain::TerrainData const & data)
  {
    auto shade = RenderHillshade(data, m_rect, m_list.m_tileSizePx / kShadeDownscale,
                                 m_params.m_style == MapStyleOutdoorsWatchDark ? kDarkShadeStrength : 1);
    if (!shade.m_rgba.empty())
      m_items.push_back({kShadeDepth, std::move(shade)});

    auto const units = measurement_utils::GetMeasurementUnits();
    terrain::IsolinesStyle const style(m_params.m_style, m_zoom, units);
    if (style.GetStep() == 0)
      return;
    bool const isRanked = MapStyleIsOutdoors(m_params.m_style);
    auto const zoom = std::find_if(kContourSteps.begin(), kContourSteps.end(),
                                   [&](ContourZoom const & z) { return m_zoom >= z.m_minZoom; });
    CHECK(zoom != kContourSteps.end(), (m_zoom));
    bool const isImperial = units == measurement_utils::Units::Imperial;
    ContourSteps const & steps = isImperial ? zoom->m_feet : zoom->m_meters;
    int32_t const step = isRanked ? steps.m_step : style.GetStep();
    // As drape: feet are marked with the prime, meters go without a unit.
    char const * const unitSuffix = isImperial ? "′" : "";
    float const minStepPx =
        m_zoom > kFarContourZoom ? m_minPointStepPx : static_cast<float>(kFarContourPointStep * m_params.m_visualScale);
    terrain::TraceIsolines(data, step, units, [&](terrain::Isoline && isoline)
    {
      bool const isIndex = steps.m_index != 0 && isoline.m_altitude % steps.m_index == 0;
      // One color and one text of the style for all the ranked ones, those of its coarsest class.
      int32_t const styled = isRanked ? kCoarsestContour : isoline.m_altitude;
      auto const * lineRule = style.GetLineRule(styled);
      if (lineRule == nullptr)
        return;
      auto const parts = MakeParts(
          [&](auto const & fn) { std::for_each(isoline.m_points.begin(), isoline.m_points.end(), fn); }, minStepPx);
      if (parts.empty())
        return;
      LineStyle line = ToLineStyle(*lineRule, m_params.m_visualScale);
      // Sea depths take the style's depth colors.
      bool const isDepth = isoline.m_altitude < 0;
      if (isDepth)
        line.m_color = (line.m_color & 0xFF000000) | (ToArgb(style.GetDepthLineColor()) & 0x00FFFFFF);
      if (isRanked)
      {
        line.m_width = static_cast<float>((isIndex ? kIndexContourWidth : kContourWidth) * m_params.m_visualScale);
        line.m_color = (line.m_color & 0xFFFFFF) | (GetContourAlpha(m_params.m_style, isIndex) << 24);
      }
      else
      {
        line.m_width *= kIsolineWidthScale;
        if (MapStyleIsDark(m_params.m_style))
          line.m_color = Lighten(line.m_color, kDarkIsolineLighten);
      }
      for (auto const & part : parts)
        m_items.push_back({kIsolinesDepth, LinePrimitive{part.m_points, line}});

      auto const * textRule = !isRanked || isIndex ? style.GetPathTextRule(styled) : nullptr;
      if (textRule == nullptr)
        return;
      TextStyle text = ToTextStyle(*textRule->primary, m_textScale);
      if (isDepth)
        text.m_color = ToArgb(style.GetDepthTextColor());
      AddPathText(OverlayKind::ContourHeight, *textRule, strings::to_string(isoline.m_altitude) + unitSuffix,
                  0 /* rank */, text, parts);
    });
  }

  // The colors of the hiking and cycling routes along a road, in one order on every road.
  std::vector<ColorArgb> GetTrailColors(FeatureType & f)
  {
    std::vector<ColorArgb> colors;
    for (uint32_t const id : f.GetRelations())
      if (auto const color = GetTrailColor(f, id))
        colors.push_back(*color);
    base::SortUnique(colors);
    if (colors.size() > kMaxTrailColors)
      colors.resize(kMaxTrailColors);
    return colors;
  }

  // None for a route of another kind. A route is read once for all its roads in the tile.
  std::optional<ColorArgb> GetTrailColor(FeatureType & f, uint32_t relationId)
  {
    auto const [it, isNew] = m_trailColors.try_emplace({f.GetID().m_mwmId, relationId});
    if (isNew)
    {
      auto relation = f.ReadRelation(relationId);
      if (auto const type = relation.GetType(); m_params.m_relations.MatchHikingOrCycling(type))
        it->second = SoftenTrailColor(cpu_render::GetTrailColor(type, relation.GetColor()), m_params.m_style).GetARGB();
    }
    return it->second;
  }

  void AddTrails(std::vector<ColorArgb> const & colors, float roadWidth, std::vector<LinePart> const & parts)
  {
    double const scale = m_params.m_visualScale;
    TrailSize const size = GetTrailSize(m_zoom);
    float const width =
        std::max(static_cast<float>(size.m_width * scale), roadWidth + static_cast<float>(size.m_overRoad * scale));
    for (auto const & part : parts)
    {
      m2::RectF rect;
      for (auto const & p : part.m_points)
        rect.Add(p);
      rect.Inflate(width / 2, width / 2);
      if (!rect.Intersect(m2::RectF(0, 0, m_list.m_tileSizePx, m_list.m_tileSizePx)))
        continue;
      m_trails.m_rect.Add(rect);
      for (auto & line : MakeTrailBand(part, colors, width, static_cast<float>(size.m_dash * scale)))
        if (line.m_style.m_dashes.empty())
          m_trailBands.Add(std::move(line));
        else
          m_trails.m_lines.push_back(std::move(line));
    }
  }

  void AddPathText(OverlayKind kind, drule::PathTextRule const & rule, std::string const & text, uint8_t rank,
                   TextStyle const & style, std::vector<LinePart> const & parts)
  {
    m2::PointF from, to;
    float length = 0;
    for (auto const & part : parts)
      FindStraightestPart(part.m_points, from, to, length);
    if (kind == OverlayKind::Way)
      AddBentText(rule, text, rank, style, parts, (from + to) * 0.5f, length);
    if (length < kMinPathTextLength * m_params.m_visualScale)
      return;

    Overlay overlay;
    overlay.m_position = (from + to) * 0.5f;
    // The same road crosses several tiles: each tile labels only its own part.
    if (!IsInsideTile(overlay.m_position))
      return;
    float angle = std::atan2(to.y - from.y, to.x - from.x);
    float constexpr kHalfPi = std::numbers::pi_v<float> / 2;
    if (angle > kHalfPi)
      angle -= std::numbers::pi_v<float>;
    else if (angle <= -kHalfPi)
      angle += std::numbers::pi_v<float>;

    overlay.m_text = text;
    overlay.m_textStyle = style;
    overlay.m_kind = kind;
    overlay.m_isPathText = true;
    overlay.m_angle = angle;
    overlay.m_pathLength = length;
    overlay.m_priority = rule.priority;
    overlay.m_rank = rank;
    m_list.m_overlays.push_back(std::move(overlay));
  }

  // The name of a way that may have no straight place for it.
  void AddBentText(drule::PathTextRule const & rule, std::string const & text, uint8_t rank, TextStyle const & style,
                   std::vector<LinePart> const & parts, m2::PointF const & straightMiddle, float straightLength)
  {
    float const letters = style.m_fontSize * strings::MakeUniString(text).size();
    NameLengths const lengths = {letters * kNarrowLetter / kMaxTileScale, letters * kUsualLetter,
                                 letters * kWideLetter * kMaxTileScale};
    if (straightLength >= lengths.m_max || !HasSeparateLetters(text))
      return;
    std::optional<GentlePart> best;
    for (auto const & part : parts)
    {
      auto found = FindGentlePart(part.m_points, lengths, style.m_fontSize / 2,
                                  straightLength > 0 ? straightMiddle : part.m_points.front(),
                                  [this](m2::PointF const & p) { return IsInsideTile(p); });
      if (found && (!best || found->m_score < best->m_score))
        best = std::move(found);
    }
    if (!best)
      return;

    Overlay overlay;
    overlay.m_position = best->m_center;
    overlay.m_text = text;
    overlay.m_textStyle = style;
    overlay.m_kind = OverlayKind::Way;
    overlay.m_isPathText = true;
    overlay.m_pathLength = best->m_length;
    overlay.m_bend = std::move(best->m_line);
    overlay.m_priority = rule.priority;
    overlay.m_rank = rank;
    m_list.m_overlays.push_back(std::move(overlay));
  }

  OverlayKind GetKind(feature::TypesHolder const & types) const
  {
    if (auto const place = GetOutdoorPlace(types))
    {
      switch (*place)
      {
      case OutdoorPlace::Water: return OverlayKind::Water;
      case OutdoorPlace::Toilets: return OverlayKind::Toilets;
      case OutdoorPlace::Shelter:
      case OutdoorPlace::Hut: return OverlayKind::Shelter;
      case OutdoorPlace::Peak: return OverlayKind::Peak;
      case OutdoorPlace::Viewpoint: break;
      }
    }
    // A square is a part of a town's streets.
    if (m_isPlace(types) && !m_isSquare(types))
      return OverlayKind::Place;
    return IsPass(types) ? OverlayKind::Pass : OverlayKind::Other;
  }

  void AddPointOverlay(FeatureType & f, df::Stylist const & s, feature::TypesHolder const & types,
                       m2::PointD const & center)
  {
    if (!m_rect.IsPointInside(center))
      return;

    Overlay overlay;
    overlay.m_position = ToPx(center);
    overlay.m_rank = f.GetRank();
    overlay.m_featureId = f.GetID();
    overlay.m_kind = GetKind(types);
    if (overlay.m_kind == OverlayKind::Peak)
      overlay.m_elevation = feature::FormatElevation(f.GetMetadata(feature::Metadata::FMD_ELE));
    bool hasPriority = false;
    auto const usePriority = [&](int32_t priority)
    {
      overlay.m_priority = hasPriority ? std::max(overlay.m_priority, priority) : priority;
      hasPriority = true;
    };

    if (s.m_symbolRule)
    {
      overlay.m_symbol = s.m_symbolRule->name;
      usePriority(s.m_symbolRule->priority);
    }

    auto const & captions = s.m_captionDescriptor;
    if (s.m_captionRule && s.m_captionRule->primary && captions.IsNameExists())
    {
      auto const & primary = *s.m_captionRule->primary;
      overlay.m_text = captions.GetMainText();
      overlay.m_textStyle = ToTextStyle(primary, m_textScale);
      overlay.m_textOffsetY = static_cast<float>(primary.offset_y * m_params.m_visualScale);
      if (s.m_captionRule->secondary && !captions.GetAuxText().empty())
      {
        overlay.m_auxText = captions.GetAuxText();
        overlay.m_auxTextStyle = ToTextStyle(*s.m_captionRule->secondary, m_textScale);
      }
      usePriority(s.m_captionRule->priority);
    }
    else if (s.m_houseNumberRule && s.m_houseNumberRule->primary && captions.IsHouseNumberExists() &&
             overlay.m_symbol.empty())
    {
      overlay.m_text = captions.GetHouseNumberText();
      // An outdoor place without a name keeps its kind: it has a symbol, and no house number then.
      overlay.m_kind = OverlayKind::HouseNumber;
      overlay.m_textStyle = ToTextStyle(*s.m_houseNumberRule->primary, m_textScale);
      usePriority(s.m_houseNumberRule->priority);
    }

    if (overlay.m_symbol.empty() && overlay.m_text.empty())
      return;
    m_list.m_overlays.push_back(std::move(overlay));
  }

  TileRenderer::Params const & m_params;
  int const m_zoom;
  int const m_dataScale;
  m2::RectD const m_rect;
  double const m_pxPerUnit;
  m2::RectD m_clipRect;
  // The tile, and to the south of it for the roofs of 3D buildings.
  m2::RectD m_queryRect;
  bool m_buildings3d = false;
  double m_pxPerMeter = 0;
  double const m_textScale = m_params.m_visualScale * m_params.m_fontScale;
  float m_minPointStepPx = 0;

  DisplayList m_list;
  std::vector<Item> m_items;
  LineLayerPrimitive m_trails;
  LineChains m_trailBands;
  TrailRoads m_trailRoads;
  std::map<std::pair<MwmSet::MwmId, uint32_t>, std::optional<ColorArgb>> m_trailColors;

  ftypes::IsIsolineChecker const & m_isIsoline = ftypes::IsIsolineChecker::Instance();
  ftypes::IsBuildingChecker const & m_isBuilding = ftypes::IsBuildingChecker::Instance();
  ftypes::IsBuildingPartChecker const & m_isBuildingPart = ftypes::IsBuildingPartChecker::Instance();
  ftypes::IsCoastlineChecker const & m_isCoastline = ftypes::IsCoastlineChecker::Instance();
  ftypes::IsBuildingHasPartsChecker const & m_isBuildingHasParts = ftypes::IsBuildingHasPartsChecker::Instance();
  ftypes::IsBridgeOrTunnelChecker const m_isBridgeOrTunnel;
  ftypes::IsPlaceChecker const & m_isPlace = ftypes::IsPlaceChecker::Instance();
  ftypes::IsSquareChecker const & m_isSquare = ftypes::IsSquareChecker::Instance();
  uint32_t const m_cycleway = classif().GetTypeByPath({"highway", "cycleway"});
};
}  // namespace

LineCutter::LineCutter(m2::RectD const & tileRect, m2::RectD const & clipRect, double pxPerUnit, float minStepPx)
  : m_tileRect(tileRect)
  , m_clipRect(clipRect)
  , m_pxPerUnit(pxPerUnit)
  , m_minStepPx(minStepPx)
{}

void LineCutter::Add(m2::PointD const & point)
{
  if (!m_prev)
  {
    m_prev = point;
    return;
  }
  m_pending.reset();
  if (m_prev->SquaredLength(point) * m_pxPerUnit * m_pxPerUnit < m_minStepPx * m_minStepPx)
    m_pending = point;
  else
    AddSegment(point);
}

std::vector<LinePart> LineCutter::Finish()
{
  if (m_pending)
    AddSegment(*m_pending);
  Flush();
  return std::move(m_parts);
}

void LineCutter::AddSegment(m2::PointD const & to)
{
  if (m_clipRect.IsIntersect(m2::RectD(*m_prev, to)))
  {
    if (m_part.m_points.empty())
      m_part = {{ToPx(*m_prev)}, m_length};
    m_part.m_points.push_back(ToPx(to));
  }
  else
  {
    Flush();
  }
  m_length += m_prev->Length(to) * m_pxPerUnit;
  m_prev = to;
}

void LineCutter::Flush()
{
  if (!m_part.m_points.empty())
    m_parts.push_back(std::move(m_part));
  m_part = {};
}

m2::PointF LineCutter::ToPx(m2::PointD const & p) const
{
  return {static_cast<float>((p.x - m_tileRect.minX()) * m_pxPerUnit),
          static_cast<float>((m_tileRect.maxY() - p.y) * m_pxPerUnit)};
}

void LineChains::Add(LinePrimitive && line)
{
  auto & added = line.m_points;
  auto const key = [&](m2::PointF const & p) { return End{p.x, p.y, line.m_style.m_color, line.m_style.m_width}; };
  auto it = m_ends.find(key(added.front()));
  if (it == m_ends.end())
  {
    it = m_ends.find(key(added.back()));
    if (it == m_ends.end())
    {
      m_ends[key(added.front())] = m_ends[key(added.back())] = m_lines.size();
      m_lines.push_back(std::move(line));
      return;
    }
    std::reverse(added.begin(), added.end());
  }

  size_t const index = it->second;
  m_ends.erase(it);
  auto & points = m_lines[index].m_points;
  if (points.back() != added.front())
    std::reverse(points.begin(), points.end());
  ASSERT_EQUAL(points.back(), added.front(), ());
  points.insert(points.end(), added.begin() + 1, added.end());
  m_ends[key(points.back())] = index;
}

std::vector<LinePrimitive> MakeTrailBand(LinePart const & part, std::vector<ColorArgb> const & colors, float width,
                                         float dash)
{
  float const period = static_cast<float>(colors.size()) * dash;
  std::vector<LinePrimitive> lines;
  for (size_t i = 0; i < colors.size(); ++i)
  {
    LineStyle style;
    style.m_color = colors[i];
    style.m_width = width;
    if (i > 0)
    {
      // The last color is on top with one dash of the period, the one under it shows one more, and so on.
      float const on = static_cast<float>(colors.size() - i) * dash;
      style.m_cap = LineCap::Butt;
      style.m_dashes = {on, period - on};
      style.m_dashPhase = static_cast<float>(std::fmod(part.m_start, period));
    }
    lines.push_back({part.m_points, std::move(style)});
  }
  return lines;
}

dp::Color GetTrailColor(feature::RouteRelationBase::Type type, dp::Color marked)
{
  using Type = feature::RouteRelationBase::Type;
  if (marked != feature::RouteRelationBase::kEmptyColor)
    return marked;
  return type == Type::Bicycle || type == Type::MTB ? dp::Color(0x8A, 0x4F, 0xE0) : dp::Color(0xE0, 0x6A, 0x1F);
}

dp::Color SoftenTrailColor(dp::Color color, MapStyle style)
{
  bool const isDark = MapStyleIsDark(style);
  auto hsl = dp::Color2HSL(color);
  float const strong = hsl.s * 0.85f;
  hsl.s *= 0.65f;
  hsl.l = isDark ? 0.60f : 0.50f;
  if (hsl.h > 200 && hsl.h < 250)
  {
    hsl.h = 226;
    // Lost on the blue streets otherwise.
    if (style == MapStyleOutdoorsNeonBlue)
      hsl.s = strong;
  }
  else if (hsl.h > 45 && hsl.h < 70)
  {
    hsl.h = 46;
    // Lost on the green otherwise.
    hsl.s = strong;
    hsl.l -= isDark ? 0 : 0.02f;
  }
  else if (hsl.h > 85 && hsl.h < 165)
  {
    hsl.h = 145;
    hsl.l -= 0.08f;
  }
  else if (style == MapStyleOutdoorsRoadster && (hsl.h < 15 || hsl.h > 345))
  {
    // Lighter than the red streets: a stronger one is lost on them.
    hsl.l = 0.68f;
  }
  return dp::HSL2Color(hsl);
}

TrailSize GetTrailSize(int zoom)
{
  if (zoom <= 12)
    return {2.6, 1.4, 11};
  if (zoom == 13)
    return {3.2, 1.8, 13};
  return {3.6, 2.2, 15};
}

std::string DebugPrint(TileKey const & key)
{
  return "TileKey{" + std::to_string(key.m_x) + ", " + std::to_string(key.m_y) + ", z" + std::to_string(key.m_zoom) +
         "}";
}

m2::RectD GetTileRect(TileKey const & key)
{
  double const size = mercator::Bounds::kRangeX / (1 << key.m_zoom);
  double const minX = mercator::Bounds::kMinX + key.m_x * size;
  double const maxY = mercator::Bounds::kMaxY - key.m_y * size;
  return {minX, maxY - size, minX + size, maxY};
}

TileRenderer::TileRenderer(DataSource const & dataSource, Params params)
  : m_dataSource(dataSource)
  , m_params(std::move(params))
{}

uint32_t TileRenderer::GetTileSizePx() const
{
  return static_cast<uint32_t>(std::lround(256 * m_params.m_visualScale));
}

DisplayList TileRenderer::Render(TileKey const & key) const
{
  TileBuilder builder(m_params, key, GetTileSizePx());
  m_dataSource.ForEachInRect([&](FeatureType & f) { builder(f); }, builder.GetQueryRect(), builder.GetDataScale());
  builder.ReadTerrain();
  return builder.Finish();
}
}  // namespace cpu_render
