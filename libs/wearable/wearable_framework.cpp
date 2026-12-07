#include "wearable/wearable_framework.hpp"

#include "indexer/classificator_loader.hpp"
#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_algo.hpp"
#include "indexer/map_style_reader.hpp"
#include "indexer/scales.hpp"

#include "terrain/terrain_provider.hpp"
#include "terrain/twm_set.hpp"

#include "platform/local_country_file.hpp"
#include "platform/measurement_utils.hpp"
#include "platform/platform.hpp"
#include "platform/settings.hpp"

#include "coding/reader.hpp"
#include "coding/string_utf8_multilang.hpp"
#include "coding/transliteration.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"
#include "base/logging.hpp"

#include "defines.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>

namespace wearable
{
namespace
{
// Symbols are drawn for this density: 2x screens, the Apple Watch and most Wear OS watches.
std::string_view constexpr kSymbolsDensity = "xhdpi";
double constexpr kSymbolsDensityScale = 2.0;

int GetTileZoom(double zoom)
{
  return static_cast<int>(std::lround(WearableFramework::ClampZoom(zoom)));
}

double GetPxPerUnit(double tileSizePx, double zoom)
{
  return tileSizePx * std::exp2(zoom) / mercator::Bounds::kRangeX;
}
}  // namespace

WearableFramework::WearableFramework(Params const & params)
  : m_params(params)
  , m_dataSource(std::make_unique<FrozenDataSource>())
  , m_userLayer(params.m_visualScale)
  , m_terrain(std::make_unique<terrain::TerrainProvider>())
{
  Transliteration::Instance().Init(GetPlatform().ResourcesDir());
  // As the phone: names in other scripts stay as they are until the user asks for Latin letters.
  SetTransliteration(false);
  // Loads the current style family and the outdoors one, which hiking and cycling routes use.
  GetStyleReader().SetCurrentStyle(params.m_style);
  classificator::Load();

  LoadSymbols();

  cpu_render::TileRenderer::Params rendererParams;
  rendererParams.m_visualScale = params.m_visualScale;
  rendererParams.m_style = params.m_style;
  rendererParams.m_lang = StringUtf8Multilang::GetLangIndex(params.m_lang);
  if (rendererParams.m_lang == StringUtf8Multilang::kUnsupportedLanguageCode)
    rendererParams.m_lang = StringUtf8Multilang::GetLangIndex("en");
  rendererParams.m_isCountryLoaded = [this](std::string_view name) { return m_countries.contains(name); };
  m_renderer = std::make_unique<cpu_render::TileRenderer>(*m_dataSource, std::move(rendererParams));
}

WearableFramework::~WearableFramework() = default;

size_t WearableFramework::RegisterMaps(std::string const & dir)
{
  Platform::FilesList files;
  Platform::GetFilesByExt(dir, DATA_FILE_EXTENSION, files);
  size_t count = 0;
  for (auto const & file : files)
    if (RegisterMap(base::JoinPath(dir, file)))
      ++count;
  return count;
}

bool WearableFramework::RegisterMap(std::string const & path)
{
  if (!Platform::IsFileExistsByFullPath(path))
    return false;
  auto const [id, result] = m_dataSource->RegisterMap(platform::LocalCountryFile::MakeTemporary(path));
  if (result != MwmSet::RegResult::Success)
  {
    LOG(LWARNING, ("Cannot register", path, result));
    return false;
  }

  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  if (name != WORLD_FILE_NAME && name != WORLD_COASTS_FILE_NAME)
  {
    m2::RectD const bounds = m_dataSource->GetMwmHandleById(id).GetValue()->GetHeader().GetBounds();
    m_countries[name] = bounds;
    m_countryBounds.Add(bounds);
  }
  // Tiles rendered before may lack this map.
  ClearOverlays();
  return true;
}

bool WearableFramework::DeregisterMap(std::string const & path)
{
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  if (!m_dataSource->DeregisterMap(platform::CountryFile(name)))
    return false;
  if (m_countries.erase(name))
  {
    m_countryBounds.MakeEmpty();
    for (auto const & [country, bounds] : m_countries)
      m_countryBounds.Add(bounds);
  }
  ClearOverlays();
  return true;
}

std::vector<std::string> WearableFramework::GetCountries() const
{
  std::vector<std::string> countries;
  countries.reserve(m_countries.size());
  for (auto const & [name, bounds] : m_countries)
    countries.push_back(name);
  return countries;
}

std::map<std::string, int64_t> WearableFramework::GetMapVersions() const
{
  std::vector<std::shared_ptr<MwmInfo>> mwms;
  m_dataSource->GetMwmsInfo(mwms);
  std::map<std::string, int64_t> versions;
  for (auto const & mwm : mwms)
    versions[mwm->GetCountryName()] = mwm->m_version.GetVersion();
  return versions;
}

DataSource & WearableFramework::GetDataSource()
{
  return *m_dataSource;
}

void WearableFramework::LoadSymbols()
{
  // The light or dark symbols of the current style.
  std::string symbolsXml;
  ReaderPtr<Reader>(GetStyleReader().GetResourceReader("symbols.xml", kSymbolsDensity)).ReadAsString(symbolsXml);
  m_symbols = {};
  CHECK(m_symbols.Load(symbolsXml), ("No symbols in symbols.xml"));
}

void WearableFramework::UpdateRelations()
{
  df::RelationsDrawSettings relations;
  relations.hiking = m_hikingTrails;
  relations.cycling = m_cyclingTrails;
  relations.dark = MapStyleIsDark(m_params.m_style);
  m_renderer->SetRelations(relations);
}

void WearableFramework::SetTrailsVisible(bool hiking, bool cycling)
{
  m_hikingTrails = hiking;
  m_cyclingTrails = cycling;
  UpdateRelations();
  ClearOverlays();
}

size_t WearableFramework::RegisterTerrain(std::string const & terrainDir)
{
  // As Storage::ScanTerrainFiles, newest versions first; an older copy of a block is skipped.
  std::set<terrain::TerrainId> registered;
  for (auto const & file : m_terrain->GetRegisteredFiles())
    registered.insert(file.m_id);
  for (auto const & [dir, version] : terrain::ListVersionDirs(terrainDir))
  {
    Platform::FilesList files;
    Platform::GetFilesByExt(dir, TERRAIN_FILE_EXT, files);
    for (auto const & name : files)
    {
      terrain::TwmFile file;
      auto const path = base::JoinPath(dir, name);
      if (terrain::TwmSet::ReadFile(path, version, file) != terrain::TwmSet::RegResult::Success)
      {
        LOG(LWARNING, ("Cannot read terrain", path));
        continue;
      }
      if (registered.insert(file.m_id).second)
        m_terrain->RegisterBlock(file);
    }
  }
  ClearOverlays();
  return registered.size();
}

void WearableFramework::DeregisterTerrain(std::vector<std::string> const & ids)
{
  m2::RectD invalidRect;
  m_terrain->DeleteBlocks(ids, invalidRect);
  ClearOverlays();
}

bool WearableFramework::HasTerrain(m2::RectD const & rect) const
{
  return m_terrain->HasTerrain(rect);
}

void WearableFramework::SetTerrainVisible(bool visible)
{
  m_terrainVisible = visible;
  cpu_render::TileRenderer::Params::ReadTerrainFn readTerrain;
  if (visible)
  {
    readTerrain = [this](m2::RectD const & rect, int zoom, terrain::TerrainData & data)
    {
      if (m_terrain->HasTerrain(rect))
        m_terrain->ReadTerrain(rect, zoom, data);
    };
  }
  m_renderer->SetTerrainReader(std::move(readTerrain));
  ClearOverlays();
}

namespace
{
// As Framework::kLargeFontsScaleFactor.
double constexpr kLargeFontScale = 1.6;
}  // namespace

void WearableFramework::SetLargeFont(bool large)
{
  double const scale = large ? kLargeFontScale : 1.0;
  m_renderer->SetFontScale(scale);
  m_userLayer.SetFontScale(scale);
  ClearOverlays();
}

void WearableFramework::Set3dBuildings(bool enabled)
{
  m_renderer->Set3dBuildings(enabled);
  ClearOverlays();
}

void WearableFramework::SetTransliteration(bool enabled)
{
  Transliteration::Instance().SetMode(enabled ? Transliteration::Mode::Enabled : Transliteration::Mode::Disabled);
}

void WearableFramework::SetImperialUnits(bool imperial)
{
  settings::Set(settings::kMeasurementUnits,
                imperial ? measurement_utils::Units::Imperial : measurement_utils::Units::Metric);
}

void WearableFramework::SetStyle(MapStyle style)
{
  ASSERT(!MapStyleIsVehicle(style) && style != MapStyleMerged, (style));
  if (style == m_params.m_style)
    return;
  // As Framework::MarkMapStyle: the classificator stays, the rules of another family load once.
  classificator::EnsureStyleLoaded(style);
  GetStyleReader().SetCurrentStyle(style);
  m_params.m_style = style;
  m_renderer->SetStyle(style);
  UpdateRelations();
  LoadSymbols();
  ClearOverlays();
}

void WearableFramework::ClearOverlays()
{
  m_overlays.clear();
  m_overlayOrder.clear();
}

float WearableFramework::GetSymbolScale() const
{
  return static_cast<float>(m_params.m_visualScale / kSymbolsDensityScale);
}

double WearableFramework::ClampZoom(double zoom)
{
  return std::clamp(zoom, kMinZoom, kMaxZoom);
}

namespace
{
m2::PointF GetAnchor(Viewport const & viewport)
{
  return {viewport.m_widthPx / 2.0f, viewport.m_heightPx / 2.0f + viewport.m_centerOffsetPx};
}

// North-up pixels relative to the anchor turned to the screen: the heading goes up.
m2::PointD ToHeadingUp(m2::PointD const & d, double heading)
{
  double const c = std::cos(heading), s = std::sin(heading);
  return {d.x * c + d.y * s, -d.x * s + d.y * c};
}

m2::PointD FromHeadingUp(m2::PointD const & d, double heading)
{
  double const c = std::cos(heading), s = std::sin(heading);
  return {d.x * c - d.y * s, d.x * s + d.y * c};
}
}  // namespace

m2::PointF WearableFramework::ToScreen(Viewport const & viewport, m2::PointD const & mercator) const
{
  double const k = GetPxPerUnit(GetTileSizePx(), viewport.m_zoom);
  m2::PointD const d =
      ToHeadingUp({(mercator.x - viewport.m_center.x) * k, (viewport.m_center.y - mercator.y) * k}, viewport.m_heading);
  m2::PointF const anchor = GetAnchor(viewport);
  return {static_cast<float>(anchor.x + d.x), static_cast<float>(anchor.y + d.y)};
}

m2::PointD WearableFramework::FromScreen(Viewport const & viewport, m2::PointF const & px) const
{
  double const k = GetPxPerUnit(GetTileSizePx(), viewport.m_zoom);
  m2::PointF const anchor = GetAnchor(viewport);
  m2::PointD const d = FromHeadingUp({px.x - anchor.x, px.y - anchor.y}, viewport.m_heading);
  return {viewport.m_center.x + d.x / k, viewport.m_center.y - d.y / k};
}

TileSpace WearableFramework::GetTileSpace(Viewport const & viewport)
{
  TileSpace space{viewport, GetAnchor(viewport), viewport.m_heading};
  if (viewport.m_heading == 0 && viewport.m_centerOffsetPx == 0)
    return space;
  // The farthest screen corner from the anchor bounds the square at any heading.
  float const dx = std::max(space.m_anchor.x, viewport.m_widthPx - space.m_anchor.x);
  float const dy = std::max(space.m_anchor.y, viewport.m_heightPx - space.m_anchor.y);
  auto const side = static_cast<uint32_t>(std::ceil(2 * std::hypot(dx, dy)));
  space.m_viewport.m_widthPx = space.m_viewport.m_heightPx = side;
  space.m_viewport.m_heading = 0;
  space.m_viewport.m_centerOffsetPx = 0;
  return space;
}

double WearableFramework::GetZoomToFit(m2::RectD const & rect, uint32_t widthPx, uint32_t heightPx) const
{
  // Share of the screen the rect takes: the round watch screen and the buttons hide the corners.
  double constexpr kFill = 0.7;
  double constexpr kStreetZoom = 16;
  double const tileSizePx = GetTileSizePx();
  double zoom = kStreetZoom;
  if (rect.SizeX() > 0)
    zoom = std::log2(kFill * widthPx * mercator::Bounds::kRangeX / (tileSizePx * rect.SizeX()));
  if (rect.SizeY() > 0)
    zoom = std::min(zoom, std::log2(kFill * heightPx * mercator::Bounds::kRangeY / (tileSizePx * rect.SizeY())));
  return ClampZoom(std::min(zoom, kStreetZoom + 1));
}

std::vector<VisibleTile> WearableFramework::GetVisibleTiles(Viewport const & screenViewport) const
{
  Viewport const viewport = GetTileSpace(screenViewport).m_viewport;
  int const zoom = GetTileZoom(viewport.m_zoom);
  int const maxIndex = (1 << zoom) - 1;
  double const tileSize = mercator::Bounds::kRangeX / (1 << zoom);

  m2::PointD const topLeft = FromScreen(viewport, {0, 0});
  m2::PointD const bottomRight =
      FromScreen(viewport, {static_cast<float>(viewport.m_widthPx), static_cast<float>(viewport.m_heightPx)});
  auto const toIndex = [&](double v) { return std::clamp(static_cast<int>(std::floor(v / tileSize)), 0, maxIndex); };
  int const x0 = toIndex(topLeft.x - mercator::Bounds::kMinX);
  int const x1 = toIndex(bottomRight.x - mercator::Bounds::kMinX);
  int const y0 = toIndex(mercator::Bounds::kMaxY - topLeft.y);
  int const y1 = toIndex(mercator::Bounds::kMaxY - bottomRight.y);

  std::vector<VisibleTile> tiles;
  for (int y = y0; y <= y1; ++y)
  {
    for (int x = x0; x <= x1; ++x)
    {
      cpu_render::TileKey const key{x, y, zoom};
      m2::RectD const rect = cpu_render::GetTileRect(key);
      m2::PointF const a = ToScreen(viewport, {rect.minX(), rect.maxY()});
      m2::PointF const b = ToScreen(viewport, {rect.maxX(), rect.minY()});
      tiles.push_back({key, m2::RectF(a, b)});
    }
  }
  return tiles;
}

cpu_render::DisplayList WearableFramework::RenderTile(cpu_render::TileKey const & key)
{
  cpu_render::DisplayList list = m_renderer->Render(key);
  CacheOverlays(key, std::move(list.m_overlays));
  list.m_overlays.clear();
  return list;
}

void WearableFramework::CacheOverlays(cpu_render::TileKey const & key, std::vector<cpu_render::Overlay> && overlays)
{
  if (m_overlays.erase(key))
    m_overlayOrder.remove(key);
  m_overlays.emplace(key, std::move(overlays));
  m_overlayOrder.push_front(key);
  while (m_overlayOrder.size() > m_params.m_overlayCacheTiles)
  {
    m_overlays.erase(m_overlayOrder.back());
    m_overlayOrder.pop_back();
  }
}

cpu_render::PlacedOverlays WearableFramework::PlaceOverlays(Viewport const & viewport,
                                                            std::vector<VisibleTile> const & tiles,
                                                            cpu_render::TextMeasurer const & measurer,
                                                            std::vector<cpu_render::Overlay> const & userLabels)
{
  TileSpace const space = GetTileSpace(viewport);
  bool const turned =
      space.m_viewport.m_widthPx != viewport.m_widthPx || space.m_viewport.m_heightPx != viewport.m_heightPx;
  m2::PointD const spaceCenter(space.m_viewport.m_widthPx / 2.0, space.m_viewport.m_heightPx / 2.0);
  // Holds the turned copies while placing; a list keeps them in place.
  std::list<std::vector<cpu_render::Overlay>> turnedOverlays;
  std::vector<cpu_render::OverlaySource> sources;
  if (!userLabels.empty())
    sources.push_back({&userLabels, 1, {0, 0}});
  for (auto const & tile : tiles)
  {
    auto const it = m_overlays.find(tile.m_key);
    if (it == m_overlays.end())
      continue;
    m_overlayOrder.remove(tile.m_key);
    m_overlayOrder.push_front(tile.m_key);
    float const scale = tile.m_screenRect.SizeX() / GetTileSizePx();
    if (!turned)
    {
      sources.push_back({&it->second, scale, {tile.m_screenRect.minX(), tile.m_screenRect.minY()}});
      continue;
    }
    // Labels are placed on the screen upright: only their places turn, and the labels along roads
    // with the roads, then made readable again.
    auto & overlays = turnedOverlays.emplace_back(it->second);
    for (auto & overlay : overlays)
    {
      m2::PointD const tilePx(tile.m_screenRect.minX() + overlay.m_position.x * scale,
                              tile.m_screenRect.minY() + overlay.m_position.y * scale);
      m2::PointD const d = ToHeadingUp(tilePx - spaceCenter, space.m_heading);
      overlay.m_position = {static_cast<float>(space.m_anchor.x + d.x), static_cast<float>(space.m_anchor.y + d.y)};
      overlay.m_pathLength *= scale;
      if (overlay.m_isPathText)
      {
        float angle = overlay.m_angle - static_cast<float>(space.m_heading);
        float constexpr kPi = std::numbers::pi_v<float>;
        while (angle > kPi / 2)
          angle -= kPi;
        while (angle <= -kPi / 2)
          angle += kPi;
        overlay.m_angle = angle;
      }
    }
    sources.push_back({&overlays, 1, {0, 0}});
  }
  m2::RectF const screen(0, 0, static_cast<float>(viewport.m_widthPx), static_cast<float>(viewport.m_heightPx));
  return cpu_render::OverlayPlacer(measurer, m_symbols, GetSymbolScale()).Place(sources, screen);
}

std::optional<Place> WearableFramework::GetPlaceAt(m2::PointD const & point, double radiusMeters)
{
  std::optional<Place> place;
  double nearest = radiusMeters;
  int8_t const lang = StringUtf8Multilang::GetLangIndex(m_params.m_lang);
  m_dataSource->ForEachInRect([&](FeatureType & f)
  {
    if (f.GetGeomType() == feature::GeomType::Line)
      return;
    std::string_view name = f.GetName(lang);
    if (name.empty())
      name = f.GetDefaultName();
    if (name.empty())
      return;
    m2::PointD const center = feature::GetCenter(f);
    double const distance = mercator::DistanceOnEarth(point, center);
    if (distance <= nearest)
    {
      nearest = distance;
      place = Place{center, std::string(name)};
    }
  }, mercator::RectByCenterXYAndSizeInMeters(point, 2 * radiusMeters), scales::GetUpperScale());
  return place;
}

UserFrame WearableFramework::GetUserFrame(Viewport const & viewport) const
{
  m2::RectF const screen(0, 0, static_cast<float>(viewport.m_widthPx), static_cast<float>(viewport.m_heightPx));
  return m_userLayer.Project(screen, [&](m2::PointD const & p) { return ToScreen(viewport, p); });
}
}  // namespace wearable
