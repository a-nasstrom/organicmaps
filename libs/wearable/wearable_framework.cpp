#include "wearable/wearable_framework.hpp"

#include "indexer/classificator_loader.hpp"
#include "indexer/data_source.hpp"
#include "indexer/map_style_reader.hpp"

#include "terrain/terrain_provider.hpp"
#include "terrain/twm_set.hpp"

#include "platform/local_country_file.hpp"
#include "platform/measurement_utils.hpp"
#include "platform/platform.hpp"
#include "platform/settings.hpp"

#include "coding/endianness.hpp"
#include "coding/reader.hpp"
#include "coding/string_utf8_multilang.hpp"
#include "coding/transliteration.hpp"

#include "geometry/mercator.hpp"

#include "base/exception.hpp"
#include "base/file_name_utils.hpp"
#include "base/logging.hpp"

#include "defines.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <numbers>
#include <set>
#include <tuple>

namespace wearable
{
namespace
{
// Symbols are drawn for this density: 2x screens, the Apple Watch and most Wear OS watches.
std::string_view constexpr kSymbolsDensity = "xhdpi";
double constexpr kSymbolsDensityScale = 2.0;

// On an outing, before the visual scale: read at a glance, a little over the map's usual labels.
double constexpr kCapsuleFontSize = 12;
// Of the free width of the screen: a round one is narrower at the position.
float constexpr kMaxCapsuleShare = 0.75f;
// The followed way's name goes below the position's mark, the way's arrow too.
double constexpr kWayNameOffset = 26;

int GetTileZoom(double zoom)
{
  return static_cast<int>(std::lround(WearableFramework::ClampZoom(zoom)));
}

double GetPxPerUnit(double tileSizePx, double zoom)
{
  return tileSizePx * std::exp2(zoom) / mercator::Bounds::kRangeX;
}

// Reads a varint as coding/varint.hpp writes it; false past the end or beyond 64 bits.
bool ReadVarUint(std::string_view data, size_t & pos, uint64_t & value)
{
  value = 0;
  for (int shift = 0; shift < 64; shift += 7)
  {
    if (pos >= data.size())
      return false;
    auto const byte = static_cast<uint8_t>(data[pos++]);
    value |= static_cast<uint64_t>(byte & 0x7F) << shift;
    if ((byte & 0x80) == 0)
      return true;
  }
  return false;
}
}  // namespace

bool IsMapFileComplete(std::string const & path)
{
  // The container's layout (coding/files_container.cpp): the offset of its section table in the first 8 bytes,
  // the table after the sections, at the end of the file as the generators write it. A file cut in its transfer or
  // garbage fails here, before ReaderSource's debug asserts would abort the app.
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file)
    return false;
  auto const fileSize = static_cast<uint64_t>(file.tellg());
  uint64_t tableOffset = 0;
  if (fileSize < sizeof(tableOffset) ||
      !file.seekg(0).read(reinterpret_cast<char *>(&tableOffset), sizeof(tableOffset)))
    return false;
  tableOffset = SwapIfBigEndianMacroBased(tableOffset);
  // A real table is a few hundred bytes.
  uint64_t constexpr kMaxTableSize = 64 * 1024;
  if (tableOffset < sizeof(tableOffset) || tableOffset >= fileSize || fileSize - tableOffset > kMaxTableSize)
    return false;

  std::string table(fileSize - tableOffset, '\0');
  if (!file.seekg(static_cast<std::streamoff>(tableOffset))
           .read(table.data(), static_cast<std::streamsize>(table.size())))
    return false;
  size_t pos = 0;
  uint64_t count = 0;
  if (!ReadVarUint(table, pos, count))
    return false;
  bool hasHeader = false;
  bool hasVersion = false;
  for (uint64_t i = 0; i < count; ++i)
  {
    uint64_t tagSize = 0;
    if (!ReadVarUint(table, pos, tagSize) || tagSize > table.size() - pos)
      return false;
    std::string_view const tag(table.data() + pos, tagSize);
    pos += tagSize;
    uint64_t offset = 0;
    uint64_t size = 0;
    if (!ReadVarUint(table, pos, offset) || !ReadVarUint(table, pos, size))
      return false;
    if (offset > tableOffset || size > tableOffset - offset)
      return false;
    hasHeader = hasHeader || tag == HEADER_FILE_TAG;
    hasVersion = hasVersion || tag == VERSION_FILE_TAG;
  }
  // Bytes after the table are not read, by FilesContainerR either: no reason to refuse the map.
  return hasHeader && hasVersion;
}

WearableFramework::WearableFramework(Params const & params)
  : m_params(params)
  , m_dataSource(std::make_unique<FrozenDataSource>())
  , m_userLayer(params.m_visualScale)
  , m_terrain(std::make_unique<terrain::TerrainProvider>())
{
  m_userLayer.SetView(GetView(params.m_style));
  Transliteration::Instance().Init(GetPlatform().ResourcesDir());
  // Names in other scripts stay as they are: the watches have no Latin letters setting (run fixes S4).
  Transliteration::Instance().SetMode(Transliteration::Mode::Disabled);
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
  std::string name = path;
  base::GetNameFromFullPath(name);
  base::GetNameWithoutExt(name);
  // A broken file is skipped and remembered, not a crash at every start (as FeaturesFetcher::RegisterMap on the
  // phone). The file is checked first: shared code asserts on a cut container in Debug before it throws.
  if (!IsMapFileComplete(path))
  {
    LOG(LWARNING, ("Incomplete map file", path));
    m_brokenMaps.insert(name);
    return false;
  }
  MwmSet::MwmId id;
  MwmSet::RegResult result;
  try
  {
    std::tie(id, result) = m_dataSource->RegisterMap(platform::LocalCountryFile::MakeTemporary(path));
  }
  catch (RootException const & ex)
  {
    LOG(LWARNING, ("Cannot read", path, ex.Msg()));
    m_brokenMaps.insert(name);
    return false;
  }
  if (result != MwmSet::RegResult::Success)
  {
    LOG(LWARNING, ("Cannot register", path, result));
    // The same map registered already, from this or a newer file, is not a broken one.
    if (result == MwmSet::RegResult::UnsupportedFileFormat || result == MwmSet::RegResult::BadFile)
      m_brokenMaps.insert(name);
    return false;
  }
  m_brokenMaps.erase(name);

  if (name != WORLD_FILE_NAME && name != WORLD_COASTS_FILE_NAME)
  {
    // The header's bounds, read in the guarded registration: opening the map's value here could throw past it.
    m2::RectD const bounds = id.GetInfo()->m_bordersRect;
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
  // A broken file is forgotten as well: it is deleted or replaced next.
  m_brokenMaps.erase(name);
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

std::vector<std::string> WearableFramework::GetBrokenMaps() const
{
  return {m_brokenMaps.begin(), m_brokenMaps.end()};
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

std::optional<double> WearableFramework::GetElevation(m2::PointD const & point) const
{
  return m_terrain->GetElevation(point);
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
  m_fontScale = scale;
  ClearOverlays();
}

void WearableFramework::Set3dBuildings(bool enabled)
{
  m_renderer->Set3dBuildings(enabled);
  ClearOverlays();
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
  m_userLayer.SetView(GetView(style));
  UpdateRelations();
  LoadSymbols();
  ClearOverlays();
}

bool WearableFramework::SetOuting(Outing const & outing)
{
  bool changed =
      outing.m_isActive != m_outing.m_isActive || (outing.m_isActive && outing.m_freeWidthPx != m_outing.m_freeWidthPx);
  m_outing = outing;
  if (outing.m_isActive)
    m_placesAhead.Update(m_userLayer.GetRoute(), outing.m_position);
  else
    m_placesAhead.Reset();
  if (outing.m_isActive && outing.m_position)
  {
    changed |= m_followedWay.Update(*m_dataSource, *outing.m_position, m_userLayer.GetRoute(),
                                    StringUtf8Multilang::GetLangIndex(m_params.m_lang));
  }
  else
  {
    changed |= m_followedWay.Reset();
  }
  return changed;
}

OutingStyle WearableFramework::GetOutingStyle() const
{
  return {GetView(m_params.m_style), static_cast<float>(kCapsuleFontSize * m_params.m_visualScale * m_fontScale),
          kMaxCapsuleShare * m_outing.m_freeWidthPx};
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
  return m2::PointF(viewport.m_widthPx / 2.0f, viewport.m_heightPx / 2.0f) + viewport.m_centerOffsetPx;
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
  if (viewport.m_heading == 0 && viewport.m_centerOffsetPx == m2::PointF(0, 0))
    return space;
  // The farthest screen corner from the anchor bounds the square at any heading.
  float const dx = std::max(space.m_anchor.x, viewport.m_widthPx - space.m_anchor.x);
  float const dy = std::max(space.m_anchor.y, viewport.m_heightPx - space.m_anchor.y);
  auto const side = static_cast<uint32_t>(std::ceil(2 * std::hypot(dx, dy)));
  space.m_viewport.m_widthPx = space.m_viewport.m_heightPx = side;
  space.m_viewport.m_heading = 0;
  space.m_viewport.m_centerOffsetPx = {0, 0};
  return space;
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
  // Holds the changed copies while placing; a list keeps them in place.
  std::list<std::vector<cpu_render::Overlay>> copies;
  OutingStyle const outingStyle = GetOutingStyle();
  auto const dressed =
      [&](std::vector<cpu_render::Overlay> const & overlays) -> std::vector<cpu_render::Overlay> const *
  {
    if (!m_outing.m_isActive)
      return &overlays;
    auto & copy = copies.emplace_back(overlays);
    DressForOuting(copy, outingStyle, measurer);
    return &copy;
  };
  std::vector<cpu_render::OverlaySource> sources;
  if (!userLabels.empty())
    sources.push_back({dressed(userLabels), 1, {0, 0}});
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
      sources.push_back({dressed(it->second), scale, {tile.m_screenRect.minX(), tile.m_screenRect.minY()}});
      continue;
    }
    // Labels are placed on the screen upright: only their places turn, and the labels along roads
    // with the roads, then made readable again.
    auto & overlays = copies.emplace_back(it->second);
    if (m_outing.m_isActive)
      DressForOuting(overlays, outingStyle, measurer);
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
  if (m_outing.m_isActive)
  {
    // Each source has its own copy, in the same order.
    std::vector<route_ahead::Place> places;
    for (auto const & source : sources)
      for (auto const & overlay : *source.m_overlays)
        if (IsPlaceBadge(overlay.m_kind))
          places.push_back({GetBadgeSymbol(overlay.m_kind),
                            FromScreen(viewport, overlay.m_position * source.m_scale + source.m_offset)});
    auto const isTold = m_placesAhead.Pick(places);
    size_t index = 0;
    for (auto & copy : copies)
      std::erase_if(copy, [&](auto const & overlay) { return IsPlaceBadge(overlay.m_kind) && !isTold[index++]; });
  }
  m2::RectF const screen(0, 0, static_cast<float>(viewport.m_widthPx), static_cast<float>(viewport.m_heightPx));
  std::optional<cpu_render::PlacedCapsule> wayName;
  std::vector<m2::RectF> taken;
  if (auto const name = m_followedWay.GetName(); m_outing.m_isActive && m_outing.m_position && !name.empty())
  {
    m2::PointF const position = ToScreen(viewport, *m_outing.m_position);
    auto const place = GetWayNamePlace(position, screen.RightTop(), m_outing.m_isRoundScreen,
                                       static_cast<float>(kWayNameOffset * m_params.m_visualScale), outingStyle);
    if (place)
    {
      OutingStyle nameStyle = outingStyle;
      nameStyle.m_maxCapsuleWidthPx = place->m_maxWidthPx;
      wayName = MakeWayCapsule(name, {0, place->m_offsetY}, nameStyle, measurer);
      m2::RectF rect = wayName->m_rect;
      rect.Offset(position);
      taken.push_back(rect);
    }
  }
  auto placed = cpu_render::OverlayPlacer(measurer, m_symbols, GetSymbolScale()).Place(sources, screen, taken);
  placed.m_wayName = std::move(wayName);
  return placed;
}

UserFrame WearableFramework::GetUserFrame(Viewport const & viewport) const
{
  m2::RectF const screen(0, 0, static_cast<float>(viewport.m_widthPx), static_cast<float>(viewport.m_heightPx));
  return m_userLayer.Project(screen, [&](m2::PointD const & p) { return ToScreen(viewport, p); }, viewport.m_zoom);
}
}  // namespace wearable
