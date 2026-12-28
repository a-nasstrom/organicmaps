#include "cpu_render/tile_renderer.hpp"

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

#include "base/string_utils.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <tuple>
#include <utility>

namespace cpu_render
{
namespace
{
double constexpr kMinFontSizePx = 8.0;
// Lengths in points, multiplied by the visual scale to get pixels.
// Lines and area outlines that cross the tile border must still be drawn up to the border.
// Also the half of the widest band of route stripes, so that their offset lines reach past the border.
double constexpr kClipMargin = 16.0;
// Line points closer than this to the previous point are dropped.
float constexpr kMinPointStep = 0.25f;
// Text along a line is placed only on a nearly straight part of it.
float constexpr kMinPathTextLength = 24.0f;
float const kMaxPathTextTurnCos = static_cast<float>(std::cos(15.0 * std::numbers::pi / 180.0));

// Hiking and cycling routes are drawn from this zoom, as in drape.
int constexpr kRelationsMinZoom = 12;
// From here out the dashes of the paths and tracks of a forest run together into noise, and say nothing: only the
// routes along them are drawn.
int constexpr kNoPathsMaxZoom = 12;
// The terrain is read wider than the tile, as drape's GetTerrainReadRect: contour lines end on the edge
// of the read mesh, and the shading needs the heights around the tile.
double constexpr kTerrainReadScale = 1.6;
// The hill shading is smooth: a pixel per this many tile pixels is enough and four times cheaper.
uint32_t constexpr kShadeDownscale = 2;
// Mixes the color with white by the fraction, keeping its alpha.
ColorArgb Lighten(ColorArgb color, float fraction)
{
  auto const mix = [fraction](uint32_t channel)
  { return static_cast<uint32_t>(channel + (255 - channel) * fraction + 0.5f) & 0xFF; };
  return (color & 0xFF000000) | (mix((color >> 16) & 0xFF) << 16) | (mix((color >> 8) & 0xFF) << 8) | mix(color & 0xFF);
}

// The phone's contour lines are hardly seen on a watch screen, above all the dark style's on dark forest:
// wider here, and in the dark styles mixed with white.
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

// Hiking and cycling route stripes, points per route, and their depth over the road. Thinner than the
// phone's 3: a watch shows the map smaller, where its stripes look heavy.
double constexpr kRelationStripeWidth = 2;
double constexpr kRelationDepthOffset = 10;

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
    df::RelationsDrawInfo relations(m_params.m_relations);
    MapStyle style = m_params.m_style;
    // As drape's ApplyFeatureParams::IsRelationRoutes.
    if (m_zoom >= kRelationsMinZoom && geomType == feature::GeomType::Line && !m_params.m_relations.IsEmpty())
    {
      relations.Init(f);
      if (relations.HasColors() && !MapStyleIsOutdoors(style))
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
      ProcessLine(f, s, types, relations);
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
                   df::RelationsDrawInfo const & relations)
  {
    m2::PointD first, last;
    auto const parts = MakeParts([&](auto const & fn) { f.ForEachPoint(fn, m_dataScale); }, &first, &last);
    if (parts.empty())
      return;

    bool const isFarPath = m_zoom <= kNoPathsMaxZoom && IsPath(types);
    double topDepth = std::numeric_limits<double>::lowest();
    LineStyle topStyle;
    for (drule::LineRule const * rule : s.m_lineRules)
    {
      // Symbols along lines are not supported yet.
      if (rule->pathsym)
        continue;
      LineStyle const style = ToLineStyle(*rule, m_params.m_visualScale);
      double const depth = GetDepth(f, rule->priority, 0);
      if (depth > topDepth)
      {
        topDepth = depth;
        topStyle = style;
      }
      if (isFarPath && !style.m_dashes.empty())
        continue;
      for (auto const & points : parts)
        m_items.push_back({depth, LinePrimitive{points, style}});
    }
    if (relations.HasColors() && topDepth > std::numeric_limits<double>::lowest())
      AddRelationStripes(relations, topDepth, topStyle, parts, first, last);

    if (s.m_pathtextRule && s.m_pathtextRule->primary && s.m_captionDescriptor.IsNameExists())
    {
      AddPathText(OverlayKind::Way, *s.m_pathtextRule, s.m_captionDescriptor.GetMainText(), f.GetRank(),
                  ToTextStyle(*s.m_pathtextRule->primary, m_textScale), parts);
    }
  }

  // Parts of the line inside the clip rect, in tile pixels. `forEachPoint` calls its argument with the
  // mercator points of the line.
  template <typename ForEachPoint>
  std::vector<std::vector<m2::PointF>> MakeParts(ForEachPoint && forEachPoint, m2::PointD * first = nullptr,
                                                 m2::PointD * last = nullptr) const
  {
    std::vector<std::vector<m2::PointF>> parts;
    std::vector<m2::PointF> part;
    auto const flush = [&]()
    {
      if (part.size() >= 2)
        parts.push_back(std::move(part));
      part.clear();
    };

    // Points too close to the last kept one are dropped along the whole line, not per part: neighbour
    // tiles then keep the same points and lines, the offset ones too, meet without a step.
    float const minStep2 = m_minPointStepPx * m_minPointStepPx;
    m2::PointD prev;
    m2::PointF prevPx;
    bool hasPrev = false;
    m2::PointD pending;
    bool hasPending = false;
    auto const addSegment =
        [&](m2::PointD const & a, m2::PointF const & aPx, m2::PointD const & b, m2::PointF const & bPx)
    {
      if (m_clipRect.IsIntersect(m2::RectD(a, b)))
      {
        if (part.empty())
          part.push_back(aPx);
        part.push_back(bPx);
      }
      else
      {
        flush();
      }
    };
    forEachPoint([&](m2::PointD const & p)
    {
      if (!hasPrev)
      {
        prev = p;
        prevPx = ToPx(p);
        hasPrev = true;
        if (first)
          *first = p;
        return;
      }
      m2::PointF const px = ToPx(p);
      if (prevPx.SquaredLength(px) < minStep2)
      {
        // Kept only if it is the last point of the line.
        pending = p;
        hasPending = true;
        return;
      }
      hasPending = false;
      addSegment(prev, prevPx, p, px);
      prev = p;
      prevPx = px;
    });
    if (hasPending)
    {
      addSegment(prev, prevPx, pending, ToPx(pending));
      prev = pending;
    }
    if (last && hasPrev)
      *last = prev;
    flush();
    return parts;
  }

  // Contour lines and hill shading from the terrain files, as drape's RuleDrawer::DrawTerrain.
  void AddTerrain(terrain::TerrainData const & data)
  {
    auto shade = RenderHillshade(data, m_rect, m_list.m_tileSizePx / kShadeDownscale);
    if (!shade.m_rgba.empty())
      m_items.push_back({kShadeDepth, std::move(shade)});

    auto const units = measurement_utils::GetMeasurementUnits();
    terrain::IsolinesStyle const style(m_params.m_style, m_zoom, units);
    if (style.GetStep() == 0)
      return;
    // As drape: feet are marked with the prime, meters go without a unit.
    char const * const unitSuffix = units == measurement_utils::Units::Imperial ? "′" : "";
    terrain::TraceIsolines(data, style.GetStep(), units, [&](terrain::Isoline && isoline)
    {
      auto const * lineRule = style.GetLineRule(isoline.m_altitude);
      if (lineRule == nullptr)
        return;
      auto const parts =
          MakeParts([&](auto const & fn) { std::for_each(isoline.m_points.begin(), isoline.m_points.end(), fn); });
      if (parts.empty())
        return;
      LineStyle line = ToLineStyle(*lineRule, m_params.m_visualScale);
      // Sea depths take the style's depth colors.
      bool const isDepth = isoline.m_altitude < 0;
      if (isDepth)
        line.m_color = (line.m_color & 0xFF000000) | (ToArgb(style.GetDepthLineColor()) & 0x00FFFFFF);
      line.m_width *= kIsolineWidthScale;
      if (MapStyleIsDark(m_params.m_style))
        line.m_color = Lighten(line.m_color, kDarkIsolineLighten);
      for (auto const & points : parts)
        m_items.push_back({kIsolinesDepth, LinePrimitive{points, line}});

      auto const * textRule = style.GetPathTextRule(isoline.m_altitude);
      if (textRule == nullptr)
        return;
      TextStyle text = ToTextStyle(*textRule->primary, m_textScale);
      if (isDepth)
        text.m_color = ToArgb(style.GetDepthTextColor());
      AddPathText(OverlayKind::ContourHeight, *textRule, strings::to_string(isoline.m_altitude) + unitSuffix,
                  0 /* rank */, text, parts);
    });
  }

  // A stripe per route color over the road, side by side as drape's rainbow lines: one line as wide as
  // all the stripes, colored across.
  void AddRelationStripes(df::RelationsDrawInfo const & relations, double roadDepth, LineStyle const & road,
                          std::vector<std::vector<m2::PointF>> const & parts, m2::PointD const & first,
                          m2::PointD const & last)
  {
    // The same order on every road of the routes, unlike drape's most frequent color first, so that the
    // stripes do not swap places where the set of routes stays the same.
    auto colors = relations.GetColors();
    std::sort(colors.begin(), colors.end(), [](auto const & l, auto const & r) { return l.GetARGB() < r.GetARGB(); });
    float const stripeWidth = static_cast<float>(kRelationStripeWidth * m_params.m_visualScale);
    size_t const count = colors.size();
    // The stripes keep their sides whichever way a road is drawn: the first one goes to the left looking
    // east, or north for a road running north-south. Of the whole road, so that every tile agrees.
    m2::PointD const d = last - first;
    float const side = (d.x < 0 || (d.x == 0 && d.y < 0)) ? -1.0f : 1.0f;
    for (auto const & points : parts)
    {
      for (size_t i = 0; i < count; ++i)
      {
        // As drape: the road's pattern, ends and joins, so the stripes are dashed over paths as the
        // paths are, and meet the stripes of the next road without a gap.
        LineStyle style = road;
        style.m_color = colors[i].GetARGB();
        style.m_width = stripeWidth;
        float const offset = side * (static_cast<float>(i) - static_cast<float>(count - 1) / 2) * stripeWidth;
        // As in drape: just over the road's own lines.
        double const depth = roadDepth + kRelationDepthOffset + static_cast<double>(i) / count;
        m_items.push_back({depth, LinePrimitive{offset == 0 ? points : OffsetPolyline(points, offset), style}});
      }
    }
  }

  void AddPathText(OverlayKind kind, drule::PathTextRule const & rule, std::string const & text, uint8_t rank,
                   TextStyle const & style, std::vector<std::vector<m2::PointF>> const & parts)
  {
    m2::PointF from, to;
    float length = 0;
    for (auto const & points : parts)
      FindStraightestPart(points, from, to, length);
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

  ftypes::IsIsolineChecker const & m_isIsoline = ftypes::IsIsolineChecker::Instance();
  ftypes::IsBuildingChecker const & m_isBuilding = ftypes::IsBuildingChecker::Instance();
  ftypes::IsBuildingPartChecker const & m_isBuildingPart = ftypes::IsBuildingPartChecker::Instance();
  ftypes::IsCoastlineChecker const & m_isCoastline = ftypes::IsCoastlineChecker::Instance();
  ftypes::IsBuildingHasPartsChecker const & m_isBuildingHasParts = ftypes::IsBuildingHasPartsChecker::Instance();
  ftypes::IsBridgeOrTunnelChecker const m_isBridgeOrTunnel;
  ftypes::IsPlaceChecker const & m_isPlace = ftypes::IsPlaceChecker::Instance();
  ftypes::IsSquareChecker const & m_isSquare = ftypes::IsSquareChecker::Instance();
};
}  // namespace

std::vector<m2::PointF> OffsetPolyline(std::vector<m2::PointF> const & points, float offset)
{
  float constexpr kMaxMiter = 2.0f;
  auto const normal = [](m2::PointF const & a, m2::PointF const & b)
  {
    m2::PointF const d = b - a;
    float const length = d.Length();
    // Screen y goes down: (-dy, dx) is to the right of the direction.
    return length > 0 ? m2::PointF(-d.y / length, d.x / length) : m2::PointF(0, 0);
  };
  std::vector<m2::PointF> result;
  result.reserve(points.size() + 4);
  size_t const n = points.size();
  for (size_t i = 0; i < n; ++i)
  {
    m2::PointF const prev = i > 0 ? normal(points[i - 1], points[i]) : normal(points[i], points[i + 1]);
    m2::PointF const next = i + 1 < n ? normal(points[i], points[i + 1]) : prev;
    m2::PointF bisector = prev + next;
    float const length = bisector.Length();
    float const cosHalf = length / 2;  // of the angle between the normals
    if (length < 1e-6f || 1 / cosHalf > kMaxMiter)
    {
      // A sharp corner or a U-turn. Inside the turn, two points would cross and leave a notch: one point
      // at the clamped miter instead, as MapLibre does. Outside, a bevel.
      m2::PointF const turn = i + 1 < n ? points[i + 1] - points[i] : m2::PointF(0, 0);
      bool const inner = m2::DotProduct(turn, prev) * offset > 0;
      if (inner && length >= 1e-6f)
      {
        result.push_back(points[i] + bisector / length * (offset * kMaxMiter));
        continue;
      }
      result.push_back(points[i] + prev * offset);
      result.push_back(points[i] + next * offset);
      continue;
    }
    bisector = bisector / length;
    result.push_back(points[i] + bisector * (offset / cosHalf));
  }
  return result;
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
