#include "wearable/wearable_framework.hpp"

#include "wearable/place_info.hpp"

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
#include "geometry/parametrized_segment.hpp"

#include "base/exception.hpp"
#include "base/file_name_utils.hpp"
#include "base/logging.hpp"

#include "defines.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <numbers>
#include <set>
#include <tuple>

namespace wearable
{
namespace
{
// Symbols are drawn for 2x screens: the Apple Watch and most Wear OS watches.
double constexpr kSymbolsDensityScale = 2.0;

// On an outing, before the visual scale: read at a glance, a little over the map's usual labels.
double constexpr kCapsuleFontSize = 12;
// The points of the ways nearer than this on the screen tell nothing to their labels.
double constexpr kOtherWayPointPx = 3;
// Their labels are placed again after this much of the user's moving.
double constexpr kOtherWaysStepMeters = 3;
// Of the free width of the screen: a round one is narrower at the position.
float constexpr kMaxCapsuleShare = 0.75f;

int GetTileZoom(double zoom)
{
  return static_cast<int>(std::lround(WearableFramework::ClampZoom(zoom)));
}

// Clockwise.
std::vector<m2::PointF> GetCorners(Viewport const & viewport)
{
  float const w = viewport.m_widthPx, h = viewport.m_heightPx;
  return {{0, 0}, {w, 0}, {w, h}, {0, h}};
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

std::string WearableFramework::ReadSymbolsFile(std::string const & extension) const
{
  auto const folder = GetSymbolsFolder(GetView(m_params.m_style));
  std::string content;
  ReaderPtr<Reader>(GetPlatform().GetReader(base::JoinPath("symbols_watch", folder, "symbols." + extension)))
      .ReadAsString(content);
  return content;
}

void WearableFramework::LoadSymbols()
{
  m_symbols = {};
  CHECK(m_symbols.Load(ReadSymbolsFile("xml")), ("No symbols in symbols.xml"));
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
  // Each style takes megabytes of a watch: a view left is loaded again if it is chosen again.
  classificator::FreeStyleRules(m_params.m_style);
  m_params.m_style = style;
  m_renderer->SetStyle(style);
  m_userLayer.SetView(GetView(style));
  UpdateRelations();
  LoadSymbols();
  ClearOverlays();
}

bool WearableFramework::SetOuting(Outing const & outing)
{
  bool changed = outing.m_isActive != m_outing.m_isActive ||
                 (outing.m_isActive &&
                  (outing.m_freeWidthPx != m_outing.m_freeWidthPx || outing.m_screenPx != m_outing.m_screenPx));
  std::string const before = GetWayName();
  m_outing = outing;
  // Their labels keep off the position.
  if (!m_userLayer.GetOtherWays().empty())
  {
    auto const & last = m_otherWaysPosition;
    changed |= last.has_value() != outing.m_position.has_value() ||
               (last && mercator::DistanceOnEarth(*last, *outing.m_position) >= kOtherWaysStepMeters);
  }
  m_userLayer.SetOuting(outing.m_isActive);
  if (outing.m_isActive)
    changed |= m_placesAhead.Update(m_userLayer.GetRoute(), m_userLayer.GetRouteNumber(), outing.m_position);
  else
    m_placesAhead.Reset();
  if (outing.m_isActive && outing.m_position)
  {
    m_followedWay.Update(*m_dataSource, *outing.m_position, m_userLayer.GetRoute(), m_userLayer.GetRouteNumber(),
                         StringUtf8Multilang::GetLangIndex(m_params.m_lang));
  }
  else
  {
    m_followedWay.Reset();
  }
  return changed || GetWayName() != before;
}

std::string WearableFramework::GetWayName() const
{
  if (auto const name = m_followedWay.GetName(); !name.empty() || !m_followedWay.IsOnRoute())
    return name;
  return m_userLayer.GetRouteName();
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

// Whether two convex shapes, each of its points in order, have a point in common: no side of either parts them.
bool Intersect(std::vector<m2::PointD> const & a, std::vector<m2::PointD> const & b)
{
  auto const isParted = [](std::vector<m2::PointD> const & sides, std::vector<m2::PointD> const & other)
  {
    for (size_t i = 0; i < sides.size(); ++i)
    {
      m2::PointD const & from = sides[i];
      m2::PointD const side = sides[(i + 1) % sides.size()] - from;
      double const inner = m2::CrossProduct(side, sides[(i + 2) % sides.size()] - from);
      if (std::all_of(other.begin(), other.end(),
                      [&](m2::PointD const & p) { return m2::CrossProduct(side, p - from) * inner < 0; }))
        return true;
    }
    return false;
  };
  return !isParted(a, b) && !isParted(b, a);
}

// Texts along lines farther away are too small on the leaned ground beside the upright labels: they only crowd it.
double constexpr kMinPathTextScale = 0.7;

// The selected place is the badge this near to its point: a building's label is not where its entrance is.
double constexpr kSelectedPlaceMeters = 15;
// Before the map's own ones, after the user's marks and the route's points (user_layer.cpp).
int32_t constexpr kSelectedPlacePriority = std::numeric_limits<int32_t>::max() - 10;
}  // namespace

Viewport Frame::GetTilted() const
{
  Viewport viewport = m_ground;
  viewport.m_tilt = m_tilt;
  return viewport;
}

bool Frame::IsMoved(Frame const & other) const
{
  return m_ground.m_zoom == other.m_ground.m_zoom && m_ground.m_widthPx == other.m_ground.m_widthPx &&
         m_ground.m_heightPx == other.m_ground.m_heightPx && m_ground.m_heading == other.m_ground.m_heading &&
         m_ground.m_centerOffsetPx == other.m_ground.m_centerOffsetPx && m_tilt == other.m_tilt;
}

Frame WearableFramework::GetFrame(Viewport const & screen, uint32_t marginPx)
{
  Frame frame{screen, screen.m_tilt};
  frame.m_marginPx = marginPx;
  frame.m_ground.m_tilt = {};
  auto const width = static_cast<float>(screen.m_widthPx), height = static_cast<float>(screen.m_heightPx);
  if (screen.m_tilt.IsFlat())
  {
    frame.m_ground.m_widthPx += 2 * marginPx;
    frame.m_ground.m_heightPx += 2 * marginPx;
    frame.m_screen = m2::RectF(marginPx, marginPx, marginPx + width, marginPx + height);
    return frame;
  }

  // The screen's sides on the ground, from the center's place: its top and bottom are level, the others go apart ahead.
  Tilt const & tilt = screen.m_tilt;
  m2::PointD const anchor(GetAnchor(screen));
  double const top = tilt.Unproject({0, -anchor.y}).y - marginPx;
  double const bottom = tilt.Unproject({0, height - anchor.y}).y + marginPx;
  // The margin is across the side.
  auto const sideX = [&](double x, double y)
  {
    double const slope = x * std::sin(tilt.m_pitch) / tilt.m_distancePx;
    return x - slope * y + std::copysign(marginPx * std::hypot(1, slope), x);
  };
  double const left = -anchor.x, right = width - anchor.x;
  double const minX = std::min(sideX(left, top), sideX(left, bottom));
  double const maxX = std::max(sideX(right, top), sideX(right, bottom));
  // The center's place on whole pixels.
  m2::PointD const place(std::ceil(-minX), std::ceil(-top));
  frame.m_ground.m_widthPx = static_cast<uint32_t>(std::ceil(place.x + maxX));
  frame.m_ground.m_heightPx = static_cast<uint32_t>(std::ceil(place.y + bottom));
  frame.m_ground.m_centerOffsetPx =
      m2::PointF(place.x - frame.m_ground.m_widthPx / 2.0, place.y - frame.m_ground.m_heightPx / 2.0);
  frame.m_screen = m2::RectF(0, 0, width, height);
  frame.m_screen.Offset(m2::PointF(place - anchor));
  for (auto const & [x, y] : {std::pair(left, top), {right, top}, {right, bottom}, {left, bottom}})
    frame.m_seen.emplace_back(place.x + sideX(x, y), place.y + y);
  return frame;
}

bool WearableFramework::IsSeen(Frame const & frame, std::vector<m2::PointF> const & points, float sparePx)
{
  auto seen = frame.m_seen;
  if (seen.empty())
    seen = GetCorners(frame.m_ground);
  // Convex and clockwise on the screen: inside is on the right of each side.
  for (size_t i = 0; i < seen.size(); ++i)
  {
    m2::PointF const & from = seen[i];
    m2::PointF const side = (seen[(i + 1) % seen.size()] - from).Normalize();
    if (!std::ranges::all_of(points, [&](m2::PointF const & p) { return CrossProduct(side, p - from) >= sparePx; }))
      return false;
  }
  return true;
}

m2::PointF WearableFramework::ToScreen(Viewport const & viewport, m2::PointD const & mercator) const
{
  double const k = GetPxPerUnit(GetTileSizePx(), viewport.m_zoom);
  m2::PointD const d = viewport.m_tilt.Project(ToHeadingUp(
      {(mercator.x - viewport.m_center.x) * k, (viewport.m_center.y - mercator.y) * k}, viewport.m_heading));
  m2::PointF const anchor = GetAnchor(viewport);
  return {static_cast<float>(anchor.x + d.x), static_cast<float>(anchor.y + d.y)};
}

m2::PointD WearableFramework::FromScreen(Viewport const & viewport, m2::PointF const & px) const
{
  double const k = GetPxPerUnit(GetTileSizePx(), viewport.m_zoom);
  m2::PointF const anchor = GetAnchor(viewport);
  m2::PointD const d = FromHeadingUp(viewport.m_tilt.Unproject({px.x - anchor.x, px.y - anchor.y}), viewport.m_heading);
  return {viewport.m_center.x + d.x / k, viewport.m_center.y - d.y / k};
}

DirectionMarks WearableFramework::GetDirectionMarks(Viewport const & viewport, m2::PointD const & target,
                                                    std::optional<m2::PointD> const & position,
                                                    screen::Screen const & screen, double panelWidth,
                                                    m2::PointD const & textSize,
                                                    std::optional<m2::RectD> const & wayName) const
{
  double const k = GetPxPerUnit(GetTileSizePx(), viewport.m_zoom);
  auto const toGround = [&](m2::PointD const & point)
  {
    return ToHeadingUp({(point.x - viewport.m_center.x) * k, (viewport.m_center.y - point.y) * k}, viewport.m_heading);
  };
  DirectionScene scene{.m_target = toGround(target),
                       .m_center = m2::PointD(GetAnchor(viewport)),
                       .m_tilt = viewport.m_tilt,
                       .m_screen = screen,
                       .m_panelWidth = panelWidth,
                       .m_textSize = textSize,
                       .m_wayName = wayName};
  if (position)
    scene.m_position = toGround(*position);
  return wearable::GetDirectionMarks(scene);
}

TileSpace WearableFramework::GetTileSpace(Viewport const & viewport)
{
  TileSpace space{viewport, GetAnchor(viewport), viewport.m_heading};
  if (viewport.m_heading == 0 && viewport.m_centerOffsetPx == m2::PointF(0, 0))
    return space;
  // The farthest screen corner from the anchor bounds the square at any heading.
  float const dx = std::max(space.m_anchor.x, viewport.m_widthPx - space.m_anchor.x);
  float const dy = std::max(space.m_anchor.y, viewport.m_heightPx - space.m_anchor.y);
  // Even: its center is on a whole pixel, as the anchor is.
  uint32_t const side = 2 * static_cast<uint32_t>(std::ceil(std::hypot(dx, dy)));
  space.m_viewport.m_widthPx = space.m_viewport.m_heightPx = side;
  space.m_viewport.m_heading = 0;
  space.m_viewport.m_centerOffsetPx = {0, 0};
  return space;
}

std::vector<VisibleTile> WearableFramework::GetVisibleTiles(Frame const & frame) const
{
  return GetVisibleTiles(frame, GetTileZoom(frame.m_ground.m_zoom));
}

std::vector<VisibleTile> WearableFramework::GetVisibleTiles(Frame const & frame, int zoom) const
{
  TileSpace const space = GetTileSpace(frame.m_ground);
  Viewport const & viewport = space.m_viewport;
  std::vector<m2::PointD> seen;
  for (auto const & point : frame.m_seen)
    seen.push_back(m2::PointD(GetAnchor(viewport)) +
                   FromHeadingUp(m2::PointD(point - space.m_anchor), space.m_heading));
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
      if (!seen.empty() && !Intersect({m2::PointD(a), {b.x, a.y}, m2::PointD(b), {a.x, b.y}}, seen))
        continue;
      tiles.push_back({key, m2::RectF(a, b)});
    }
  }
  return tiles;
}

TilePlan WearableFramework::GetTilePlan(Viewport const & target, uint32_t marginPx, TileStep step,
                                        std::function<bool(cpu_render::TileKey const &)> const & isRendered) const
{
  Frame const frame = GetFrame(target, marginPx);
  auto view = GetVisibleTiles(frame);
  TileSpace const space = GetTileSpace(frame.m_ground);
  m2::PointF const middle(space.m_viewport.m_widthPx / 2.0f, space.m_viewport.m_heightPx / 2.0f);
  std::ranges::stable_sort(view, {},
                           [&](VisibleTile const & tile) { return tile.m_screenRect.Center().SquaredLength(middle); });

  Viewport farther = target;
  farther.m_zoom = ClampZoom(target.m_zoom - kCoverLevels);
  Frame cover = GetFrame(farther, 0 /* marginPx */);
  // Turned as it is now only: a square for any heading would take twice as many.
  if (cover.m_seen.empty())
    cover.m_seen = GetCorners(cover.m_ground);

  auto const getKeys = [](std::vector<VisibleTile> const & tiles)
  {
    std::vector<cpu_render::TileKey> keys;
    std::ranges::transform(tiles, std::back_inserter(keys), &VisibleTile::m_key);
    return keys;
  };
  int const coverZoom = GetCoverZoom(ClampZoom(target.m_zoom));
  return wearable::GetTilePlan(getKeys(view), getKeys(GetVisibleTiles(cover, coverZoom)), coverZoom, step, isRendered);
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

cpu_render::PlacedOverlays WearableFramework::PlaceOverlays(Frame const & frame, std::vector<VisibleTile> const & tiles,
                                                            cpu_render::TextMeasurer const & measurer,
                                                            std::vector<cpu_render::Overlay> const & userLabels)
{
  Viewport const & ground = frame.m_ground;
  // The labels are placed as the screen shows them.
  Viewport const tilted = frame.GetTilted();
  Tilt const & tilt = frame.m_tilt;
  TileSpace const space = GetTileSpace(ground);
  bool const turned = !tilt.IsFlat() || space.m_viewport.m_widthPx != ground.m_widthPx ||
                      space.m_viewport.m_heightPx != ground.m_heightPx;
  m2::PointD const anchor(space.m_anchor);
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
  {
    if (!tilt.IsFlat())
    {
      auto & overlays = copies.emplace_back(userLabels);
      if (m_outing.m_isActive)
        DressForOuting(overlays, outingStyle, measurer);
      for (auto & overlay : overlays)
        overlay.m_position = m2::PointF(anchor + tilt.Project(m2::PointD(overlay.m_position) - anchor));
      sources.push_back({&overlays, 1, {0, 0}});
    }
    else
    {
      sources.push_back({dressed(userLabels), 1, {0, 0}});
    }
  }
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
    if (!tilt.IsFlat())
    {
      std::erase_if(overlays, [&](cpu_render::Overlay const & overlay)
      {
        if (!overlay.m_bend.empty())
          return true;
        m2::PointD const tilePx(tile.m_screenRect.minX() + overlay.m_position.x * scale,
                                tile.m_screenRect.minY() + overlay.m_position.y * scale);
        return overlay.m_isPathText &&
               tilt.GetScale(ToHeadingUp(tilePx - spaceCenter, space.m_heading).y) < kMinPathTextScale;
      });
    }
    for (auto & overlay : overlays)
    {
      m2::PointD const tilePx(tile.m_screenRect.minX() + overlay.m_position.x * scale,
                              tile.m_screenRect.minY() + overlay.m_position.y * scale);
      m2::PointD const d = ToHeadingUp(tilePx - spaceCenter, space.m_heading);
      m2::PointD const place = tilt.Project(d);
      overlay.m_position = m2::PointF(anchor + place);
      overlay.m_pathLength *= scale;
      for (auto & p : overlay.m_bend)
      {
        m2::PointD const linePx(tile.m_screenRect.minX() + p.x * scale, tile.m_screenRect.minY() + p.y * scale);
        p = m2::PointF(anchor + ToHeadingUp(linePx - spaceCenter, space.m_heading));
      }
      if (overlay.m_isPathText)
      {
        float angle = overlay.m_angle - static_cast<float>(space.m_heading);
        if (!tilt.IsFlat())
        {
          // Along its line as the screen shows it.
          m2::PointD const half = m2::PointD(std::cos(angle), std::sin(angle)) * (overlay.m_pathLength / 2);
          m2::PointD const line = tilt.Project(d + half) - tilt.Project(d - half);
          overlay.m_pathLength = static_cast<float>(line.Length());
          angle = static_cast<float>(std::atan2(line.y, line.x));
        }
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
          places.push_back({GetPlaceKind(overlay.m_kind),
                            FromScreen(tilted, overlay.m_position * source.m_scale + source.m_offset)});
    // The place the user looks at stays whatever its turn, before the others beside it.
    std::optional<size_t> selected;
    if (auto const point = m_userLayer.GetSelected())
    {
      double nearest = kSelectedPlaceMeters;
      for (size_t i = 0; i < places.size(); ++i)
      {
        if (double const meters = mercator::DistanceOnEarth(*point, places[i].m_point); meters <= nearest)
        {
          nearest = meters;
          selected = i;
        }
      }
    }
    auto isTold = m_placesAhead.Pick(std::move(places));
    if (selected)
      isTold[*selected] = true;
    size_t index = 0;
    for (auto & copy : copies)
      for (auto & overlay : copy)
        if (IsPlaceBadge(overlay.m_kind) && index++ == selected)
          overlay.m_priority = kSelectedPlacePriority;
    index = 0;
    for (auto & copy : copies)
      std::erase_if(copy, [&](auto const & overlay) { return IsPlaceBadge(overlay.m_kind) && !isTold[index++]; });
  }
  std::optional<cpu_render::PlacedCapsule> wayName;
  std::vector<m2::RectF> taken;
  if (auto const name = GetWayName(); m_outing.m_isActive && m_outing.m_position && !name.empty())
  {
    m2::PointF const position = ToScreen(tilted, *m_outing.m_position);
    // Of the screen, not of the bigger frame around it.
    wayName = PlaceWayName(name, position - frame.m_screen.LeftBottom(), m_outing, GetView(m_params.m_style),
                           m_fontScale, measurer);
    if (wayName)
    {
      m2::RectF rect = wayName->m_rect;
      rect.Offset(position);
      taken.push_back(rect);
    }
  }
  auto otherWays = PlaceOtherWayLabels(frame, measurer);
  for (auto const & capsule : otherWays)
    taken.push_back(capsule.m_rect);
  m2::RectF shown = frame.m_screen;
  shown.Inflate(frame.m_marginPx, frame.m_marginPx);
  auto placed = cpu_render::OverlayPlacer(measurer, m_symbols, GetSymbolScale()).Place(sources, shown, taken);
  std::ranges::move(otherWays, std::back_inserter(placed.m_capsules));
  if (!tilt.IsFlat())
    placed.Move([&](m2::PointF const & p) { return m2::PointF(anchor + tilt.Unproject(m2::PointD(p) - anchor)); });
  placed.m_wayName = std::move(wayName);
  return placed;
}

std::vector<cpu_render::PlacedCapsule> WearableFramework::PlaceOtherWayLabels(Frame const & frame,
                                                                              cpu_render::TextMeasurer const & measurer)
{
  m_otherWayLabels.clear();
  auto const & ways = m_userLayer.GetOtherWays();
  if (ways.empty())
    return {};
  Viewport const viewport = frame.GetTilted();
  // Of the screen, not of the bigger frame around it.
  m2::PointF const corner = frame.m_screen.LeftBottom();
  auto const toScreen = [&](m2::PointD const & p) { return ToScreen(viewport, p) - corner; };
  auto const toLine = [&](std::vector<m2::PointD> const & points)
  {
    std::vector<m2::PointD> line;
    for (size_t i = 0; i < points.size(); ++i)
      if (m2::PointD const p(toScreen(points[i]));
          line.empty() || i + 1 == points.size() || !p.EqualDxDy(line.back(), kOtherWayPointPx))
        line.push_back(p);
    return line;
  };
  std::vector<std::vector<m2::PointD>> lines = {toLine(m_userLayer.GetRoute())};
  for (auto const & way : ways)
    lines.push_back(toLine(way.m_points));

  auto const & look = GetLook(GetView(m_params.m_style));
  cpu_render::TextStyle const style{static_cast<float>(kCapsuleFontSize * m_params.m_visualScale * m_fontScale),
                                    look.m_noticeText, 0 /* haloColor */};
  std::vector<cpu_render::PlacedCapsule> capsules;
  std::vector<OtherWayLabel> labels;
  for (size_t i = 0; i < ways.size(); ++i)
  {
    auto & capsule =
        capsules.emplace_back(cpu_render::MakeCapsule(measurer, ways[i].m_label, style, look.m_noticeSurface, {0, 0}));
    // Else it is lost on a dark map.
    capsule.m_edgeColor = look.m_panelEdge;
    auto & label = labels.emplace_back();
    label.m_size = {capsule.m_rect.SizeX(), capsule.m_rect.SizeY()};
    for (auto const & part : ways[i].m_ownParts)
      label.m_ownParts.push_back(toLine(part));
    // Its own line is under it.
    label.m_lines = lines;
    label.m_lines.erase(label.m_lines.begin() + static_cast<std::ptrdiff_t>(i) + 1);
  }

  m_otherWaysPosition = m_outing.m_position;
  auto const position = m_otherWaysPosition ? std::optional(m2::PointD(toScreen(*m_otherWaysPosition))) : std::nullopt;
  double const panelPx = m_outing.m_freeWidthPx > 0 ? m_outing.m_screenPx.x - m_outing.m_freeWidthPx : 0;
  auto const places =
      wearable::PlaceOtherWayLabels(labels, m_otherWaysScreen, panelPx, position, m_userLayer.GetMarkRects(toScreen));
  std::vector<cpu_render::PlacedCapsule> placed;
  for (size_t i = 0; i < ways.size(); ++i)
  {
    if (!places[i])
      continue;
    m2::PointF const center = m2::PointF(*places[i]) + corner;
    m_otherWayLabels.push_back({i, FromScreen(viewport, center), labels[i].m_size});
    capsules[i].m_text.m_center = center;
    capsules[i].m_rect.Offset(center);
    placed.push_back(std::move(capsules[i]));
  }
  return placed;
}

std::optional<size_t> WearableFramework::GetOtherWayAt(Viewport const & viewport, m2::PointF const & point,
                                                       float radiusPx) const
{
  m2::PointD const tap(point);
  for (auto const & label : m_otherWayLabels)
  {
    m2::PointD const d = m2::PointD(ToScreen(viewport, label.m_center)) - tap;
    if (std::abs(d.x) <= label.m_sizePx.x / 2 && std::abs(d.y) <= label.m_sizePx.y / 2)
      return label.m_way;
  }
  auto const getDistance = [&](std::vector<m2::PointD> const & line)
  {
    double nearest = std::numeric_limits<double>::max();
    for (size_t i = 1; i < line.size(); ++i)
    {
      m2::ParametrizedSegment<m2::PointD> const segment(m2::PointD(ToScreen(viewport, line[i - 1])),
                                                        m2::PointD(ToScreen(viewport, line[i])));
      nearest = std::min(nearest, std::sqrt(segment.SquaredDistanceToPoint(tap)));
    }
    return nearest;
  };
  std::optional<size_t> nearestWay;
  double nearest = std::min<double>(radiusPx, getDistance(m_userLayer.GetRoute()));
  auto const & ways = m_userLayer.GetOtherWays();
  for (size_t i = 0; i < ways.size(); ++i)
  {
    for (auto const & part : ways[i].m_ownParts)
    {
      if (double const distance = getDistance(part); distance < nearest)
      {
        nearest = distance;
        nearestWay = i;
      }
    }
  }
  return nearestWay;
}

WearableFramework::Tapped WearableFramework::GetTapped(Frame const & frame, cpu_render::PlacedOverlays const & placed,
                                                       m2::PointF const & point, float radiusPx, float iconRadiusPx)
{
  m2::PointD const anchor(GetAnchor(frame.m_ground));
  auto const toScreen = [&](m2::PointF const & p)
  { return m2::PointF(anchor + frame.m_tilt.Project(m2::PointD(p) - anchor)); };
  m2::PointF const tap = toScreen(point);
  Tapped nearest;
  for (auto const & target : placed.m_targets)
  {
    // A nameless icon tells about its object, as on the phone.
    if (target.m_name.empty() && !target.m_featureId.IsValid())
      continue;
    m2::RectF rect = target.m_rect;
    rect.Offset(toScreen(rect.Center()) - rect.Center());
    rect.Inflate(radiusPx, radiusPx);
    if (!rect.IsPointInside(tap))
      continue;
    // By the object's point, so that a line crossing a long caption is nearer than the object.
    float const distance = std::max(static_cast<float>(toScreen(target.m_anchor).Length(tap)) - iconRadiusPx, 0.0f);
    if (!nearest.m_target || distance < nearest.m_distancePx)
      nearest = {&target, distance};
  }
  return nearest;
}

PickedPoint WearableFramework::Pick(Frame const & frame, cpu_render::PlacedOverlays const & placed,
                                    m2::PointD const & mark, double zoom, PickedPoint const & last,
                                    std::vector<PickStop> const & stops,
                                    std::optional<PointDirection::Target> const & direction) const
{
  Viewport const & ground = frame.m_ground;
  m2::PointF const point = ToScreen(ground, mark);
  // The frame's pixels in one of the screen, and in a point of it.
  double const framePx = std::exp2(ground.m_zoom - zoom);
  double const framePoint = framePx * m_params.m_visualScale;
  auto const radiusPx = static_cast<float>(kPickSnapPoints * framePoint);
  double const unitsPerPx = FromScreen(ground, {0, 0}).Length(FromScreen(ground, {1, 0}));
  if (auto const stop = GetNearestStop(stops, mark, radiusPx * unitsPerPx))
    return {PickedPoint::Kind::Stop, stop->m_point, stop->m_name, {}};
  if (direction)
    if (auto const point = mercator::FromLatLon(direction->m_point); point.Length(mark) <= radiusPx * unitsPerPx)
      return {PickedPoint::Kind::Direction, point, direction->m_name, {}};
  // A stop is held by its place in `stops` only: it may be passed meanwhile; so is the direction, which may be cleared.
  if (last.HasTarget() && last.m_kind != PickedPoint::Kind::Stop && last.m_kind != PickedPoint::Kind::Direction &&
      ToScreen(ground, last.m_point).Length(point) <= framePx)
    return last;

  PickedPoint picked;
  picked.m_point = mark;
  double placePx = std::numeric_limits<double>::infinity();
  if (auto const [target, distancePx] = GetTapped(frame, placed, point, radiusPx, 0 /* iconRadiusPx */);
      target && distancePx <= radiusPx)
  {
    placePx = distancePx;
    picked.m_kind = PickedPoint::Kind::Place;
    picked.m_point = FromScreen(ground, target->m_anchor);
    picked.m_featureId = target->m_featureId;
    // Not by its label on the map, which of a house is its number.
    if (!target->m_featureId.IsValid())
      picked.m_name = target->m_name;
    else if (last.m_featureId == target->m_featureId)
      picked.m_name = last.m_name;
    else
      picked.m_name = GetPlaceTitle(*m_dataSource, target->m_featureId, m_params.m_lang);
  }

  auto const junction = FindJunction(*m_dataSource, mark, radiusPx * unitsPerPx, zoom,
                                     StringUtf8Multilang::GetLangIndex(m_params.m_lang));
  if (junction && junction->m_point.Length(mark) / unitsPerPx + kPickPlaceAdvantagePoints * framePoint < placePx)
    return {PickedPoint::Kind::Junction, junction->m_point, junction->m_name, {}};
  return picked;
}

UserFrame WearableFramework::GetUserFrame(Frame const & frame) const
{
  Viewport const & ground = frame.m_ground;
  m2::RectF const picture(0, 0, static_cast<float>(ground.m_widthPx), static_cast<float>(ground.m_heightPx));
  return m_userLayer.Project(picture, [&](m2::PointD const & p) { return ToScreen(ground, p); }, ground.m_zoom);
}
}  // namespace wearable
