#import "MWMWatchMap+Core.h"
#import "MWMWatchMapLabels+Core.h"
#import "MWMWatchPlaceInfo+Core.h"

#import "WatchCanvas.hpp"

#include "wearable/navigation_screen.hpp"
#include "wearable/place_search.hpp"
#include "wearable/wearable_framework.hpp"

#include "ge0/url_generator.hpp"

#include "platform/distance.hpp"

#include "indexer/map_style_reader.hpp"

#include "coding/reader.hpp"

#include "geometry/mercator.hpp"

#include "base/logging.hpp"
#include "base/sunrise_sunset.hpp"
#include "base/timer.hpp"

#include <os/proc.h>
#include <os/signpost.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <vector>

namespace
{
// Rasterized tiles kept in memory: 24 tiles of 512x512 pixels take 24 MB. Fewer when the app has little
// memory left, as watchOS ends apps over their limit without a warning; never fewer than a turned frame
// shows with the coarser tiles over it.
size_t constexpr kMaxTileImages = 24;
size_t constexpr kMinTileImages = 12;
// Of the memory left to the app, the most the tiles may take.
size_t constexpr kTileMemoryShare = 4;

m2::RectD ToRect(CGRect rect)
{
  return m2::RectD(CGRectGetMinX(rect), CGRectGetMinY(rect), CGRectGetMaxX(rect), CGRectGetMaxY(rect));
}

// The watch's screen less the controls over the map, each four numbers (left, top, right, bottom) in pixels. The
// screen is a rounded rectangle: its corners are within the marks' margin.
wearable::screen::Screen MakeScreen(NSArray<NSNumber *> * controls, CGSize sizePx, double pxPerPoint)
{
  wearable::screen::Screen screen{m2::RectD(0, 0, sizePx.width, sizePx.height), false /* isRound */, {}, pxPerPoint};
  for (NSUInteger i = 0; i + 3 < controls.count; i += 4)
  {
    double const left = controls[i].doubleValue;
    double const top = controls[i + 1].doubleValue;
    screen.m_controls.emplace_back(left, top, std::max(left, controls[i + 2].doubleValue),
                                   std::max(top, controls[i + 3].doubleValue));
  }
  return screen;
}

wearable::Viewport MakeViewport(CLLocationCoordinate2D center, double zoom, double headingDegrees,
                                CGPoint centerOffsetPx, CGSize sizePx)
{
  wearable::Viewport viewport{mercator::FromLatLon(center.latitude, center.longitude),
                              wearable::WearableFramework::ClampZoom(zoom), static_cast<uint32_t>(sizePx.width),
                              static_cast<uint32_t>(sizePx.height)};
  viewport.m_heading = headingDegrees * M_PI / 180;
  viewport.m_centerOffsetPx = {static_cast<float>(centerOffsetPx.x), static_cast<float>(centerOffsetPx.y)};
  return viewport;
}

size_t GetTileImagesLimit(size_t tileBytes)
{
  size_t const available = os_proc_available_memory();
  if (available == 0 || tileBytes == 0)
    return kMaxTileImages;
  return std::clamp(available / kTileMemoryShare / tileBytes, kMinTileImages, kMaxTileImages);
}
cpu_render::ColorArgb constexpr kDefaultBackground = 0xFFEEEEEE;
// Labels are placed again at most this often while the map moves; between, the placed ones move with it,
// as drape updates its overlay tree every few frames and MapLibre places symbols every 300 ms.
double constexpr kLabelsIntervalSeconds = 0.15;

// Intervals for Instruments' Points of Interest: what a frame costs on the watch.
os_log_t SignpostLog()
{
  static os_log_t const log = os_log_create("app.organicmaps.watch", OS_LOG_CATEGORY_POINTS_OF_INTEREST);
  return log;
}

bool SameScale(wearable::Viewport const & a, wearable::Viewport const & b)
{
  return a.m_zoom == b.m_zoom && a.m_widthPx == b.m_widthPx && a.m_heightPx == b.m_heightPx &&
         a.m_heading == b.m_heading && a.m_centerOffsetPx == b.m_centerOffsetPx;
}

bool SameView(wearable::Viewport const & a, wearable::Viewport const & b)
{
  return SameScale(a, b) && a.m_center == b.m_center;
}

CGImageRef CreateSymbolsAtlasImage() CF_RETURNS_RETAINED
{
  std::string png;
  try
  {
    ReaderPtr<Reader>(GetStyleReader().GetResourceReader("symbols.png", "xhdpi")).ReadAsString(png);
  }
  catch (RootException const & e)
  {
    LOG(LERROR, ("Cannot read symbols.png", e.Msg()));
    return nullptr;
  }
  NSData * data = [NSData dataWithBytes:png.data() length:png.size()];
  CGDataProviderRef const provider = CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
  CGImageRef const image = CGImageCreateWithPNGDataProvider(provider, nullptr, false, kCGRenderingIntentDefault);
  CGDataProviderRelease(provider);
  return image;
}

std::vector<m2::PointD> ToMercator(NSData * latLons)
{
  auto const * floats = static_cast<float const *>(latLons.bytes);
  size_t const count = latLons.length / sizeof(float) / 2;
  std::vector<m2::PointD> points;
  points.reserve(count);
  for (size_t i = 0; i < count; ++i)
    points.push_back(mercator::FromLatLon(floats[2 * i], floats[2 * i + 1]));
  return points;
}

// Draws an image into a rect of the flipped context; images are drawn bottom up otherwise.
void DrawImage(CGContextRef context, CGImageRef image, CGRect rect)
{
  CGContextSaveGState(context);
  CGContextTranslateCTM(context, rect.origin.x, rect.origin.y + rect.size.height);
  CGContextScaleCTM(context, 1, -1);
  CGContextDrawImage(context, CGRectMake(0, 0, rect.size.width, rect.size.height), image);
  CGContextRestoreGState(context);
}
}  // namespace

@implementation MWMWatchMapTrack

- (instancetype)initWithLatLons:(NSData *)latLons argb:(uint32_t)argb selected:(BOOL)selected
{
  self = [super init];
  if (self)
  {
    _latLons = latLons;
    _argb = argb;
    _selected = selected;
  }
  return self;
}

- (instancetype)initWithLatLons:(NSData *)latLons argb:(uint32_t)argb
{
  return [self initWithLatLons:latLons argb:argb selected:NO];
}

@end

@implementation MWMWatchMapBookmark

- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate
                              argb:(uint32_t)argb
                              name:(NSString *)name
                        routePoint:(BOOL)routePoint
                             shape:(MWMWatchMarkShape)shape
{
  self = [super init];
  if (self)
  {
    _coordinate = coordinate;
    _argb = argb;
    _name = name;
    _routePoint = routePoint;
    _shape = shape;
  }
  return self;
}

- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate
                              argb:(uint32_t)argb
                              name:(NSString *)name
                        routePoint:(BOOL)routePoint
{
  return [self initWithCoordinate:coordinate argb:argb name:name routePoint:routePoint shape:MWMWatchMarkShapeDot];
}

- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate
                              argb:(uint32_t)argb
                              name:(NSString *)name
                             shape:(MWMWatchMarkShape)shape
{
  return [self initWithCoordinate:coordinate argb:argb name:name routePoint:NO shape:shape];
}

- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate argb:(uint32_t)argb name:(NSString *)name
{
  return [self initWithCoordinate:coordinate argb:argb name:name routePoint:NO shape:MWMWatchMarkShapeDot];
}

@end

@implementation MWMWatchPlace
{
@package
  FeatureID _featureId;
}

- (instancetype)initWithName:(std::string const &)name
                    mercator:(m2::PointD const &)mercator
                  distancePx:(CGFloat)distancePx
                   featureId:(FeatureID const &)featureId
{
  self = [super init];
  if (self)
  {
    _featureId = featureId;
    ms::LatLon const latLon = mercator::ToLatLon(mercator);
    _coordinate = CLLocationCoordinate2DMake(latLon.m_lat, latLon.m_lon);
    _name = @(name.c_str());
    _distancePx = distancePx;
  }
  return self;
}

@end

@implementation MWMWatchMap
{
  CGFloat _scale;
  std::unique_ptr<wearable::WearableFramework> _framework;
  std::string _language;
  std::unique_ptr<watch::SymbolImages> _symbols;
  watch::CoreTextMeasurer _measurer;
  watch::LabelImages _labelImages;

  // Most recently used first.
  std::list<cpu_render::TileKey> _tileOrder;
  std::map<cpu_render::TileKey, CGImageRef> _tileImages;
  // Missing tiles of the last frame, the closest to the screen center first.
  std::vector<cpu_render::TileKey> _pendingTiles;
  cpu_render::ColorArgb _background;

  double _headingDegrees;
  wearable::Viewport _lastViewport;
  // The labels and icons of the last frame, placed for _placedViewport at _placedTime.
  cpu_render::PlacedOverlays _placed;
  wearable::Viewport _placedViewport;
  double _placedTime;
  // Something drawn changed since the last frame; something that changes the labels did.
  BOOL _needsFrame;
  BOOL _needsPlacement;
  BOOL _hasMovedLabels;
  CGPoint _centerOffsetPx;
}

+ (double)minZoom
{
  return wearable::WearableFramework::kMinZoom;
}

+ (double)maxZoom
{
  return wearable::WearableFramework::kMaxZoom;
}

- (instancetype)initWithScale:(CGFloat)scale language:(NSString *)language
{
  self = [super init];
  if (self)
  {
    _scale = scale;
    _background = kDefaultBackground;
    wearable::WearableFramework::Params params;
    params.m_visualScale = scale;
    params.m_lang = language.UTF8String;
    _language = params.m_lang;
    _framework = std::make_unique<wearable::WearableFramework>(params);

    CGImageRef const atlas = CreateSymbolsAtlasImage();
    _symbols = std::make_unique<watch::SymbolImages>(atlas, _framework->GetSymbolAtlas());
    CGImageRelease(atlas);
  }
  return self;
}

- (void)dealloc
{
  [self clearTileImages];
}

- (void)clearTileImages
{
  [self setNeedsPlacement];
  for (auto const & [key, image] : _tileImages)
    CGImageRelease(image);
  _tileImages.clear();
  _tileOrder.clear();
}

- (NSInteger)registerMapsInDirectory:(NSString *)directory
{
  size_t const count = _framework->RegisterMaps(directory.UTF8String);
  LOG(LINFO, ("Registered", count, "maps in", directory.UTF8String));
  [self clearTileImages];
  return static_cast<NSInteger>(count);
}

- (BOOL)registerMapAtPath:(NSString *)path
{
  _framework->DeregisterMap(path.UTF8String);
  BOOL const registered = _framework->RegisterMap(path.UTF8String);
  [self clearTileImages];
  return registered;
}

- (BOOL)deregisterMapAtPath:(NSString *)path
{
  BOOL const deregistered = _framework->DeregisterMap(path.UTF8String);
  [self clearTileImages];
  return deregistered;
}

- (wearable::WearableFramework &)framework
{
  return *_framework;
}

- (NSArray<NSString *> *)countryMapIds
{
  NSMutableArray<NSString *> * ids = [NSMutableArray array];
  for (auto const & country : _framework->GetCountries())
    [ids addObject:@(country.c_str())];
  return ids;
}

- (NSArray<NSString *> *)brokenMapIds
{
  NSMutableArray<NSString *> * ids = [NSMutableArray array];
  for (auto const & id : _framework->GetBrokenMaps())
    [ids addObject:@(id.c_str())];
  return ids;
}

- (NSDictionary<NSString *, NSNumber *> *)mapVersions
{
  NSMutableDictionary<NSString *, NSNumber *> * versions = [NSMutableDictionary dictionary];
  for (auto const & [name, version] : _framework->GetMapVersions())
    versions[@(name.c_str())] = @(version);
  return versions;
}

- (BOOL)hasCountryMaps
{
  return !_framework->GetCountryMapsBounds().IsEmptyInterior();
}

- (CLLocationCoordinate2D)countryMapsCenter
{
  if (!self.hasCountryMaps)
    return CLLocationCoordinate2DMake(0, 0);
  ms::LatLon const center = mercator::ToLatLon(_framework->GetCountryMapsBounds().Center());
  return CLLocationCoordinate2DMake(center.m_lat, center.m_lon);
}

- (void)setNeedsPlacement
{
  _needsFrame = YES;
  _needsPlacement = YES;
}

- (void)setRouteLatLons:(NSData *)latLons
{
  [self setNeedsPlacement];
  _framework->GetUserLayer().SetRoute(latLons ? ToMercator(latLons) : std::vector<m2::PointD>());
}

- (void)setApproachLatLons:(NSData *)latLons
{
  [self setNeedsPlacement];
  _framework->GetUserLayer().SetApproach(latLons ? ToMercator(latLons) : std::vector<m2::PointD>());
}

- (BOOL)setOuting:(BOOL)isActive
         position:(CLLocationCoordinate2D)position
      freeWidthPx:(CGFloat)freeWidthPx
         screenPx:(CGSize)screenPx
{
  wearable::Outing outing{static_cast<bool>(isActive),
                          {},
                          static_cast<float>(freeWidthPx),
                          false /* m_isRoundScreen */,
                          {static_cast<float>(screenPx.width), static_cast<float>(screenPx.height)}};
  if (CLLocationCoordinate2DIsValid(position))
    outing.m_position = mercator::FromLatLon(position.latitude, position.longitude);
  if (!_framework->SetOuting(outing))
    return NO;
  [self setNeedsPlacement];
  return YES;
}

- (void)setRegions:(NSArray<NSData *> *)rings
{
  [self setNeedsPlacement];
  std::vector<std::vector<m2::PointD>> regions;
  regions.reserve(rings.count);
  for (NSData * ring in rings)
    regions.push_back(ToMercator(ring));
  _framework->GetUserLayer().SetRegions(std::move(regions));
}

- (void)setTracks:(NSArray<MWMWatchMapTrack *> *)tracks bookmarks:(NSArray<MWMWatchMapBookmark *> *)bookmarks
{
  [self setNeedsPlacement];
  std::vector<wearable::UserLine> lines;
  lines.reserve(tracks.count);
  for (MWMWatchMapTrack * track in tracks)
    lines.push_back({ToMercator(track.latLons), track.argb, static_cast<bool>(track.selected)});
  std::vector<wearable::UserMark> marks;
  marks.reserve(bookmarks.count);
  for (MWMWatchMapBookmark * bookmark in bookmarks)
  {
    marks.push_back({mercator::FromLatLon(bookmark.coordinate.latitude, bookmark.coordinate.longitude), bookmark.argb,
                     bookmark.name.UTF8String, static_cast<bool>(bookmark.routePoint),
                     static_cast<wearable::MarkShape>(bookmark.shape)});
  }
  _framework->GetUserLayer().SetTracksAndBookmarks(std::move(lines), std::move(marks));
}

- (void)setTrailsHiking:(BOOL)hiking cycling:(BOOL)cycling
{
  [self setNeedsPlacement];
  _framework->SetTrailsVisible(hiking, cycling);
  [self clearTileImages];
}

- (NSInteger)registerTerrainInDirectory:(NSString *)directory
{
  [self setNeedsPlacement];
  size_t const count = _framework->RegisterTerrain(directory.UTF8String);
  [self clearTileImages];
  return static_cast<NSInteger>(count);
}

- (NSString *)outingName:(NSString *)name latitude:(double)latitude longitude:(double)longitude
{
  return
      @(wearable::GetOutingName(_framework->GetDataSource(), name.UTF8String, mercator::FromLatLon(latitude, longitude))
            .c_str());
}

- (nullable NSNumber *)elevationAt:(CLLocationCoordinate2D)coordinate
{
  auto const elevation = _framework->GetElevation(mercator::FromLatLon(coordinate.latitude, coordinate.longitude));
  return elevation ? @(*elevation) : nil;
}

- (void)deregisterTerrain:(NSArray<NSString *> *)blockIds
{
  [self setNeedsPlacement];
  std::vector<std::string> ids;
  for (NSString * blockId in blockIds)
    ids.emplace_back(blockId.UTF8String);
  _framework->DeregisterTerrain(ids);
  [self clearTileImages];
}

- (void)setTerrainVisible:(BOOL)visible
{
  [self setNeedsPlacement];
  _framework->SetTerrainVisible(visible);
  [self clearTileImages];
}

- (void)invalidateTiles
{
  [self setNeedsPlacement];
  // The labels of the tiles go with them.
  _framework->SetTerrainVisible(_framework->IsTerrainVisible());
  [self clearTileImages];
}

- (void)setLargeFont:(BOOL)large
{
  [self setNeedsPlacement];
  _framework->SetLargeFont(large);
  [self clearTileImages];
}

- (void)setNamePlacement:(MWMWatchNamePlacement)placement
{
  [self setNeedsPlacement];
  using Placement = wearable::UserLayer::NamePlacement;
  switch (placement)
  {
  case MWMWatchNamePlacementBottom: _framework->GetUserLayer().SetNamePlacement(Placement::Bottom); break;
  case MWMWatchNamePlacementRight: _framework->GetUserLayer().SetNamePlacement(Placement::Right); break;
  case MWMWatchNamePlacementHidden: _framework->GetUserLayer().SetNamePlacement(Placement::Hidden); break;
  }
}

+ (void)setImperialUnits:(BOOL)imperial
{
  wearable::WearableFramework::SetImperialUnits(imperial);
}

+ (NSString *)formattedDistance:(double)meters
{
  return @(platform::Distance::CreateFormatted(meters).ToString().c_str());
}

- (void)setStyleOutdoors:(BOOL)outdoors view:(MWMWatchView)view
{
  MapStyle const style = wearable::GetMapStyle(static_cast<wearable::View>(view), outdoors);
  if (style == _framework->GetStyle())
    return;
  [self setNeedsPlacement];
  _framework->SetStyle(style);
  // The views' symbols differ.
  CGImageRef const atlas = CreateSymbolsAtlasImage();
  _symbols = std::make_unique<watch::SymbolImages>(atlas, _framework->GetSymbolAtlas());
  CGImageRelease(atlas);
  [self clearTileImages];
}

+ (BOOL)isNightAt:(CLLocationCoordinate2D)coordinate
{
  switch (GetDayTime(time(nullptr), coordinate.latitude, coordinate.longitude))
  {
  case DayTimeType::Day:
  case DayTimeType::PolarDay: return NO;
  case DayTimeType::Night:
  case DayTimeType::PolarNight: return YES;
  }
  return NO;
}

+ (CGRect)freeAreaWithControls:(NSArray<NSNumber *> *)controls sizePx:(CGSize)sizePx pxPerPoint:(double)pxPerPoint
{
  auto const free = wearable::screen::GetFreeArea(MakeScreen(controls, sizePx, pxPerPoint));
  return CGRectMake(free.minX(), free.minY(), free.SizeX(), free.SizeY());
}

+ (CGRect)zoomButtonsFrameWithControls:(NSArray<NSNumber *> *)controls
                                sizePx:(CGSize)sizePx
                            pxPerPoint:(double)pxPerPoint
                            pairSizePx:(CGSize)pairSizePx
{
  auto const frame = wearable::screen::GetZoomButtonsFrame(MakeScreen(controls, sizePx, pxPerPoint),
                                                           {pairSizePx.width, pairSizePx.height});
  if (frame.IsEmptyInterior())
    return CGRectNull;
  return CGRectMake(frame.minX(), frame.minY(), frame.SizeX(), frame.SizeY());
}

- (MWMWatchCamera)fitSouthWest:(CLLocationCoordinate2D)southWest
                     northEast:(CLLocationCoordinate2D)northEast
                         marks:(NSArray<NSNumber *> *)marks
                      controls:(NSArray<NSNumber *> *)controls
                    freeAreaPx:(CGRect)freeAreaPx
                        sizePx:(CGSize)sizePx
                    pxPerPoint:(double)pxPerPoint
{
  std::vector<ms::LatLon> points;
  for (NSUInteger i = 0; i + 1 < marks.count; i += 2)
    points.emplace_back(marks[i].doubleValue, marks[i + 1].doubleValue);
  auto const camera = wearable::screen::FitOnScreen({southWest.latitude, southWest.longitude},
                                                    {northEast.latitude, northEast.longitude}, points,
                                                    MakeScreen(controls, sizePx, pxPerPoint), ToRect(freeAreaPx),
                                                    _framework->GetTileSizePx(), wearable::WearableFramework::kMinZoom);
  return {CLLocationCoordinate2DMake(camera.m_center.m_lat, camera.m_center.m_lon), camera.m_zoom};
}

+ (BOOL)followsControlsSecondsAfterFit:(double)sinceFit shown:(double)sinceShown
{
  return wearable::screen::FollowsControls(sinceFit, sinceShown);
}

+ (CGPoint)followedAnchorInSizePx:(CGSize)sizePx panelWidth:(double)panelWidth outing:(BOOL)isOuting
{
  auto const anchor =
      wearable::screen::GetFollowedAnchor({sizePx.width, sizePx.height}, false /* isRound */, panelWidth, isOuting);
  return CGPointMake(anchor.x, anchor.y);
}

+ (double)guidedZoomByBicycle:(BOOL)isBicycle speed:(double)speedMps
{
  return wearable::screen::GetGuidedZoom(isBicycle, speedMps);
}

+ (double)autoZoomFrom:(double)zoom byBicycle:(BOOL)isBicycle speed:(double)speedMps secondsAfterZoom:(double)seconds
{
  return wearable::screen::GetAutoZoom(zoom, isBicycle, speedMps, seconds);
}

+ (double)doubleTapZoomFrom:(double)zoom routeWhole:(BOOL)isRouteWhole
{
  return wearable::screen::GetDoubleTapZoom(zoom, isRouteWhole);
}

+ (CGPoint)moveOfPoint:(CGPoint)point
              controls:(NSArray<NSNumber *> *)controls
            freeAreaPx:(CGRect)freeAreaPx
                sizePx:(CGSize)sizePx
            pxPerPoint:(double)pxPerPoint
{
  auto const move =
      wearable::screen::GetMoveClear({point.x, point.y}, MakeScreen(controls, sizePx, pxPerPoint), ToRect(freeAreaPx));
  return CGPointMake(move.x, move.y);
}

- (wearable::Viewport)viewportWithCenter:(CLLocationCoordinate2D)center zoom:(double)zoom sizePx:(CGSize)sizePx
{
  return MakeViewport(center, zoom, _headingDegrees, _centerOffsetPx, sizePx);
}

- (void)setHeading:(double)heading centerOffsetPx:(CGPoint)centerOffsetPx
{
  _headingDegrees = heading;
  _centerOffsetPx = centerOffsetPx;
}

- (CGImageRef)tileImage:(cpu_render::TileKey const &)key
{
  auto const it = _tileImages.find(key);
  if (it == _tileImages.end())
    return nullptr;
  _tileOrder.remove(key);
  _tileOrder.push_front(key);
  return it->second;
}

- (CLLocationCoordinate2D)coordinateAtPoint:(CGPoint)pointPx
                                     center:(CLLocationCoordinate2D)center
                                       zoom:(double)zoom
                                    heading:(double)heading
                             centerOffsetPx:(CGPoint)centerOffsetPx
                                     sizePx:(CGSize)sizePx
{
  wearable::Viewport const viewport = MakeViewport(center, zoom, heading, centerOffsetPx, sizePx);
  ms::LatLon const latLon = mercator::ToLatLon(
      _framework->FromScreen(viewport, {static_cast<float>(pointPx.x), static_cast<float>(pointPx.y)}));
  return CLLocationCoordinate2DMake(latLon.m_lat, latLon.m_lon);
}

- (CGPoint)pointAtCoordinate:(CLLocationCoordinate2D)coordinate
                      center:(CLLocationCoordinate2D)center
                        zoom:(double)zoom
                     heading:(double)heading
              centerOffsetPx:(CGPoint)centerOffsetPx
                      sizePx:(CGSize)sizePx
{
  wearable::Viewport const viewport = MakeViewport(center, zoom, heading, centerOffsetPx, sizePx);
  m2::PointF const point =
      _framework->ToScreen(viewport, mercator::FromLatLon(coordinate.latitude, coordinate.longitude));
  return CGPointMake(point.x, point.y);
}

- (MWMWatchPlace *)placeAtPoint:(CGPoint)pointPx radiusPx:(CGFloat)radiusPx
{
  m2::PointF const point(static_cast<float>(pointPx.x), static_cast<float>(pointPx.y));
  cpu_render::PlacedTarget const * nearest = nullptr;
  // Within the fingertip of its icon and label; the nearest by its icon (the anchor), so that a line
  // crossing a long caption is nearer than the object.
  float constexpr kIconRadius = 8;
  float const iconRadiusPx = kIconRadius * static_cast<float>(_scale);
  float nearestDistance = std::numeric_limits<float>::max();
  for (auto const & target : _placed.m_targets)
  {
    // A nameless icon tells about its object, as on the phone.
    if (target.m_name.empty() && !target.m_featureId.IsValid())
      continue;
    m2::RectF rect = target.m_rect;
    rect.Inflate(static_cast<float>(radiusPx), static_cast<float>(radiusPx));
    if (!rect.IsPointInside(point))
      continue;
    float const distance = std::max(static_cast<float>(target.m_anchor.Length(point)) - iconRadiusPx, 0.0f);
    if (distance < nearestDistance)
    {
      nearest = &target;
      nearestDistance = distance;
    }
  }
  if (!nearest)
    return nil;
  m2::PointD const mercator = _framework->FromScreen(_lastViewport, nearest->m_anchor);
  return [[MWMWatchPlace alloc] initWithName:nearest->m_name
                                    mercator:mercator
                                  distancePx:nearestDistance
                                   featureId:nearest->m_featureId];
}

- (nullable MWMWatchPlaceInfo *)infoOfPlace:(MWMWatchPlace *)place
{
  auto const info = wearable::GetPlaceInfo(_framework->GetDataSource(), place->_featureId, _language);
  return info ? [[MWMWatchPlaceInfo alloc] initWithInfo:*info] : nil;
}
+ (NSString *)shareURLAt:(CLLocationCoordinate2D)coordinate zoom:(double)zoom name:(NSString *)name
{
  return @(ge0::GenerateHttpShowMapUrl(coordinate.latitude, coordinate.longitude, zoom, name.UTF8String).c_str());
}

- (CGImageRef)newFrameWithCenter:(CLLocationCoordinate2D)center
                            zoom:(double)zoom
                          sizePx:(CGSize)sizePx
                    pendingTiles:(NSInteger *)pendingTiles
{
  wearable::Viewport const viewport = [self viewportWithCenter:center zoom:zoom sizePx:sizePx];
  // Nothing new to show: the frame on the screen stays, as drape stops drawing when idle.
  if (!_needsFrame && !_hasMovedLabels && SameView(viewport, _lastViewport))
  {
    if (pendingTiles)
      *pendingTiles = static_cast<NSInteger>(_pendingTiles.size());
    return nullptr;
  }
  _needsFrame = NO;
  os_signpost_id_t const signpost = os_signpost_id_generate(SignpostLog());
  os_signpost_interval_begin(SignpostLog(), signpost, "Frame");
  auto const tiles = _framework->GetVisibleTiles(viewport);

  CGContextRef const context = watch::CreateFlippedContext(viewport.m_widthPx, viewport.m_heightPx);
  watch::SetFillColor(context, _background);
  CGContextFillRect(context, CGRectMake(0, 0, sizePx.width, sizePx.height));
  CGContextSetInterpolationQuality(context, kCGInterpolationMedium);

  // Tiles go to their north-up square, turned by the heading around the center's point on the screen.
  wearable::TileSpace const space = wearable::WearableFramework::GetTileSpace(viewport);
  m2::PointF const screenCenter(space.m_viewport.m_widthPx / 2.0f, space.m_viewport.m_heightPx / 2.0f);
  CGContextSaveGState(context);
  CGContextTranslateCTM(context, space.m_anchor.x, space.m_anchor.y);
  CGContextRotateCTM(context, -space.m_heading);
  CGContextTranslateCTM(context, -screenCenter.x, -screenCenter.y);
  _pendingTiles.clear();
  for (auto const & tile : tiles)
  {
    // Whole pixels, so that neighbour tiles share edges without seams.
    auto const & r = tile.m_screenRect;
    CGFloat const x0 = std::round(r.minX()), y0 = std::round(r.minY());
    CGRect const rect = CGRectMake(x0, y0, std::round(r.maxX()) - x0, std::round(r.maxY()) - y0);
    CGImageRef const image = [self tileImage:tile.m_key];
    if (!image)
    {
      _pendingTiles.push_back(tile.m_key);
      [self drawFallbackOf:tile.m_key inRect:rect context:context];
      continue;
    }
    DrawImage(context, image, rect);
  }
  CGContextRestoreGState(context);
  auto const distance = [&](cpu_render::TileKey const & key)
  {
    auto const it = std::find_if(tiles.begin(), tiles.end(), [&](auto const & t) { return t.m_key == key; });
    return it->m_screenRect.Center().SquaredLength(screenCenter);
  };
  std::sort(_pendingTiles.begin(), _pendingTiles.end(),
            [&](auto const & l, auto const & r) { return distance(l) < distance(r); });

  wearable::UserFrame const user = _framework->GetUserFrame(viewport);
  watch::DrawUserFrame(context, user);
  [self placeOverlaysFor:viewport tiles:tiles userLabels:user.m_labels];
  _labels = [[MWMWatchMapLabels alloc] initWithPlaced:_placed symbols:*_symbols images:_labelImages];
  _lastViewport = viewport;

  CGImageRef const frame = CGBitmapContextCreateImage(context);
  CGContextRelease(context);
  if (pendingTiles)
    *pendingTiles = static_cast<NSInteger>(_pendingTiles.size());
  os_signpost_interval_end(SignpostLog(), signpost, "Frame");
  return frame;
}

/// The labels and icons of the frame, also what a tap may select. While the map only moves, the last ones
/// move with it until kLabelsIntervalSeconds passes; then they are placed again, also for new tiles.
- (void)placeOverlaysFor:(wearable::Viewport const &)viewport
                   tiles:(std::vector<wearable::VisibleTile> const &)tiles
              userLabels:(std::vector<cpu_render::Overlay> const &)userLabels
{
  double const now = base::Timer::LocalTime();
  if (!_needsPlacement && SameScale(viewport, _placedViewport))
  {
    if (viewport.m_center == _placedViewport.m_center && !_hasMovedLabels)
      return;
    if (now - _placedTime < kLabelsIntervalSeconds)
    {
      m2::PointF const from = _framework->ToScreen(_placedViewport, _placedViewport.m_center);
      m2::PointF const to = _framework->ToScreen(viewport, _placedViewport.m_center);
      _placed.Shift(to - from);
      _placedViewport = viewport;
      _hasMovedLabels = YES;
      return;
    }
  }
  os_signpost_id_t const signpost = os_signpost_id_generate(SignpostLog());
  os_signpost_interval_begin(SignpostLog(), signpost, "Labels");
  _placed = _framework->PlaceOverlays(viewport, tiles, _measurer, userLabels);
  os_signpost_interval_end(SignpostLog(), signpost, "Labels");
  _placedViewport = viewport;
  _placedTime = now;
  _needsPlacement = NO;
  _hasMovedLabels = NO;
}

/// Until a tile is rendered, the cached tiles of the zooms around it, as the phone keeps the previous zoom's
/// tiles: a coarser one stretched, then finer ones shrunk over it. Zooming then shows no empty squares.
- (void)drawFallbackOf:(cpu_render::TileKey const &)key inRect:(CGRect)rect context:(CGContextRef)context
{
  int constexpr kMaxLevelsUp = 3;
  CGContextSaveGState(context);
  CGContextClipToRect(context, rect);
  for (int up = 1; up <= kMaxLevelsUp && key.m_zoom - up >= 0; ++up)
  {
    cpu_render::TileKey const parent{key.m_x >> up, key.m_y >> up, key.m_zoom - up};
    CGImageRef const image = [self tileImage:parent];
    if (!image)
      continue;
    int const count = 1 << up;
    CGFloat const w = rect.size.width, h = rect.size.height;
    DrawImage(context, image,
              CGRectMake(rect.origin.x - (key.m_x - (parent.m_x << up)) * w,
                         rect.origin.y - (key.m_y - (parent.m_y << up)) * h, w * count, h * count));
    break;
  }
  CGFloat const w = rect.size.width / 2, h = rect.size.height / 2;
  for (int i = 0; i < 4; ++i)
  {
    cpu_render::TileKey const child{key.m_x * 2 + i % 2, key.m_y * 2 + i / 2, key.m_zoom + 1};
    if (CGImageRef const image = [self tileImage:child])
      DrawImage(context, image, CGRectMake(rect.origin.x + (i % 2) * w, rect.origin.y + (i / 2) * h, w, h));
  }
  CGContextRestoreGState(context);
}

- (void)evictTilesOver:(size_t)limit
{
  while (_tileOrder.size() > limit)
  {
    CGImageRelease(_tileImages[_tileOrder.back()]);
    _tileImages.erase(_tileOrder.back());
    _tileOrder.pop_back();
  }
}

- (void)trimCaches
{
  // The tiles of the last frame are drawn first again when the app comes back: they are the most recent.
  size_t const visible = _framework->GetVisibleTiles(_lastViewport).size();
  [self evictTilesOver:std::min(visible, _tileOrder.size())];
  _labelImages.Clear();
  LOG(LINFO, ("Kept", _tileOrder.size(), "tile images"));
}

- (BOOL)hasMovedLabels
{
  return _hasMovedLabels;
}

- (NSInteger)renderPendingTilesFor:(NSTimeInterval)seconds
{
  base::Timer timer;
  NSInteger rendered = 0;
  // At least one, then as many as fit: each frame composed costs as much as a simple tile.
  while (!_pendingTiles.empty() && (rendered == 0 || timer.ElapsedSeconds() < seconds))
    if ([self renderPendingTile])
      ++rendered;
  return rendered;
}

- (BOOL)renderPendingTile
{
  if (_pendingTiles.empty())
    return NO;
  cpu_render::TileKey const key = _pendingTiles.front();
  _pendingTiles.erase(_pendingTiles.begin());
  if (_tileImages.contains(key))
    return NO;
  [self setNeedsPlacement];
  os_signpost_id_t const signpost = os_signpost_id_generate(SignpostLog());
  os_signpost_interval_begin(SignpostLog(), signpost, "Tile");

  base::Timer timer;
  cpu_render::DisplayList const list = _framework->RenderTile(key);
  double const renderMs = timer.ElapsedSeconds() * 1000;
  _background = list.m_backgroundColor;
  _tileImages.emplace(key, watch::CreateTileImage(list));
  os_signpost_interval_end(SignpostLog(), signpost, "Tile");
  LOG(LDEBUG, (key, "features to display list", renderMs, "ms, rasterized", timer.ElapsedSeconds() * 1000 - renderMs,
               "ms,", list.m_geometry.size(), "primitives"));
  _tileOrder.push_front(key);
  CGImageRef const image = _tileImages[key];
  [self evictTilesOver:GetTileImagesLimit(CGImageGetBytesPerRow(image) * CGImageGetHeight(image))];
  return YES;
}

- (CLLocationCoordinate2D)centerByDragging:(CLLocationCoordinate2D)center
                                      zoom:(double)zoom
                                   heading:(double)heading
                                   deltaPx:(CGPoint)deltaPx
{
  wearable::Viewport viewport{mercator::FromLatLon(center.latitude, center.longitude),
                              wearable::WearableFramework::ClampZoom(zoom), 0, 0};
  viewport.m_heading = heading * M_PI / 180;
  m2::PointD moved =
      _framework->FromScreen(viewport, m2::PointF(static_cast<float>(-deltaPx.x), static_cast<float>(-deltaPx.y)));
  mercator::ClampPoint(moved);
  ms::LatLon const latLon = mercator::ToLatLon(moved);
  return CLLocationCoordinate2DMake(latLon.m_lat, latLon.m_lon);
}

@end
