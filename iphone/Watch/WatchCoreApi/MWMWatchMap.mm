#import "MWMWatchMap+Core.h"
#import "MWMWatchMapLabels+Core.h"
#import "MWMWatchPlaceInfo+Core.h"
#import "MWMWatchRouteDraft.h"
#import "MWMWatchRouter.h"

#import "WatchCanvas.hpp"

#include "wearable/navigation_screen.hpp"
#include "wearable/pick_point.hpp"
#include "wearable/place_search.hpp"
#include "wearable/point_direction.hpp"
#include "wearable/scale_ring.hpp"
#include "wearable/wearable_framework.hpp"

#include "ge0/url_generator.hpp"

#include "platform/distance.hpp"

#include "geometry/mercator.hpp"

#include "base/logging.hpp"
#include "base/timer.hpp"

#include <os/proc.h>
#include <os/signpost.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <list>
#include <map>
#include <memory>
#include <optional>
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
                                CGPoint centerOffsetPx, double tiltDegrees, CGSize sizePx)
{
  wearable::Viewport viewport{mercator::FromLatLon(center.latitude, center.longitude),
                              wearable::WearableFramework::ClampZoom(zoom), static_cast<uint32_t>(sizePx.width),
                              static_cast<uint32_t>(sizePx.height)};
  viewport.m_heading = headingDegrees * M_PI / 180;
  viewport.m_centerOffsetPx = {static_cast<float>(centerOffsetPx.x), static_cast<float>(centerOffsetPx.y)};
  viewport.m_tilt = wearable::MakeTilt(tiltDegrees, sizePx.height);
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

bool SameView(wearable::Frame const & a, wearable::Frame const & b)
{
  return a.IsMoved(b) && a.m_ground.m_center == b.m_ground.m_center;
}

CGImageRef CreateSymbolsAtlasImage(wearable::WearableFramework const & framework) CF_RETURNS_RETAINED
{
  std::string png;
  try
  {
    png = framework.ReadSymbolsPng();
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
  // Set on any thread: the tiles being rendered may not be the ones needed.
  std::atomic<bool> _isInterrupted;
  cpu_render::ColorArgb _background;

  double _headingDegrees;
  double _tiltDegrees;
  wearable::Frame _lastFrame;
  // The labels and icons of the last frame, placed for _placedFrame at _placedTime.
  cpu_render::PlacedOverlays _placed;
  wearable::Frame _placedFrame;
  double _placedTime;
  // What the mark of -pickAt: was drawn to last.
  wearable::PickedPoint _picked;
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

    CGImageRef const atlas = CreateSymbolsAtlasImage(*_framework);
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
                 breaks:(NSArray<NSNumber *> *)breaks
                 ground:(NSArray<NSNumber *> *)ground
                   name:(NSString *)name
{
  [self setNeedsPlacement];
  std::vector<wearable::RouteBreak> routeBreaks;
  for (NSUInteger i = 0; i + 1 < breaks.count; i += 2)
    routeBreaks.push_back({breaks[i].doubleValue, breaks[i + 1].doubleValue});
  std::vector<uint32_t> groundSegments;
  for (NSNumber * segment in ground)
    groundSegments.push_back(segment.unsignedIntValue);
  _framework->GetUserLayer().SetRoute(latLons ? ToMercator(latLons) : std::vector<m2::PointD>(), routeBreaks,
                                      name.UTF8String, groundSegments);
}

- (void)setOutingMarksLatLons:(NSData *)latLons
{
  [self setNeedsPlacement];
  _framework->GetUserLayer().SetOutingMarks(latLons ? ToMercator(latLons) : std::vector<m2::PointD>());
}

- (void)setApproachLatLons:(NSData *)latLons
{
  [self setNeedsPlacement];
  _framework->GetUserLayer().SetApproach(latLons ? ToMercator(latLons) : std::vector<m2::PointD>());
}

- (void)setOtherWays:(NSArray<MWMWatchOtherWay *> *)ways labels:(NSArray<NSString *> *)labels
{
  [self setNeedsPlacement];
  std::vector<wearable::OtherWayLine> lines;
  for (NSUInteger i = 0; i < ways.count; ++i)
  {
    auto & line = lines.emplace_back();
    line.m_points = ToMercator(ways[i].latLons);
    for (NSData * part in ways[i].ownParts)
      line.m_ownParts.push_back(ToMercator(part));
    line.m_label = labels[i].UTF8String;
  }
  _framework->GetUserLayer().SetOtherWays(std::move(lines));
}

- (void)setOtherWaysControls:(NSArray<NSNumber *> *)controls sizePx:(CGSize)sizePx pxPerPoint:(double)pxPerPoint
{
  [self setNeedsPlacement];
  _framework->SetOtherWaysScreen(MakeScreen(controls, sizePx, pxPerPoint));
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

- (void)setDraft:(NSArray<MWMWatchDraftLine *> *)lines
{
  [self setNeedsPlacement];
  std::vector<wearable::DraftLine> draft;
  draft.reserve(lines.count);
  for (MWMWatchDraftLine * line in lines)
    draft.push_back({ToMercator(line.latLons), static_cast<bool>(line.isDashed)});
  _framework->GetUserLayer().SetDraft(std::move(draft));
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
                     static_cast<wearable::MarkShape>(bookmark.shape), static_cast<bool>(bookmark.isChosen)});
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

+ (NSString *)formattedDistanceFrom:(CLLocationCoordinate2D)from to:(CLLocationCoordinate2D)to
{
  return @(wearable::FormatDistance({from.latitude, from.longitude}, {to.latitude, to.longitude}).c_str());
}

- (void)setStyleOutdoors:(BOOL)outdoors view:(MWMWatchView)view
{
  MapStyle const style = wearable::GetMapStyle(static_cast<wearable::View>(view), outdoors);
  if (style == _framework->GetStyle())
    return;
  [self setNeedsPlacement];
  _framework->SetStyle(style);
  // The views' symbols differ.
  CGImageRef const atlas = CreateSymbolsAtlasImage(*_framework);
  _symbols = std::make_unique<watch::SymbolImages>(atlas, _framework->GetSymbolAtlas());
  CGImageRelease(atlas);
  [self clearTileImages];
}

+ (MWMWatchCurrentView)currentViewWithAppearance:(MWMWatchAppearance)appearance at:(CLLocationCoordinate2D)place
{
  time_t const now = time(nullptr);
  std::optional<ms::LatLon> latLon;
  if (CLLocationCoordinate2DIsValid(place))
    latLon.emplace(place.latitude, place.longitude);
  auto const current = wearable::GetCurrentView(static_cast<wearable::Appearance>(appearance), latLon, now);
  return {static_cast<MWMWatchView>(current.m_view),
          current.m_until ? static_cast<NSTimeInterval>(*current.m_until - now) : 0};
}

+ (CGRect)freeAreaWithControls:(NSArray<NSNumber *> *)controls sizePx:(CGSize)sizePx pxPerPoint:(double)pxPerPoint
{
  auto const free = wearable::screen::GetFreeArea(MakeScreen(controls, sizePx, pxPerPoint));
  return CGRectMake(free.minX(), free.minY(), free.SizeX(), free.SizeY());
}

+ (MWMWatchZoomDial)zoomDialWithControls:(NSArray<NSNumber *> *)controls
                                  sizePx:(CGSize)sizePx
                              pxPerPoint:(double)pxPerPoint
                                besidePx:(CGPoint)besidePx
                                targetPx:(double)targetPx
                                circlePx:(double)circlePx
                              ownPlacePx:(CGPoint)ownPlacePx
{
  auto const dial = wearable::screen::GetZoomDial(MakeScreen(controls, sizePx, pxPerPoint), {besidePx.x, besidePx.y},
                                                  targetPx, circlePx, m2::PointD(ownPlacePx.x, ownPlacePx.y));
  if (!dial)
    return {};
  auto const button = [](wearable::screen::RoundButton const & b) -> MWMWatchRoundButton
  { return {CGPointMake(b.m_target.x, b.m_target.y), CGPointMake(b.m_circle.x, b.m_circle.y)}; };
  return {button(dial->m_main), button(dial->m_in), button(dial->m_out), true};
}

- (MWMWatchCamera)fitSouthWest:(CLLocationCoordinate2D)southWest
                     northEast:(CLLocationCoordinate2D)northEast
                         marks:(NSArray<NSNumber *> *)marks
                      controls:(NSArray<NSNumber *> *)controls
                    freeAreaPx:(CGRect)freeAreaPx
                        sizePx:(CGSize)sizePx
                    pxPerPoint:(double)pxPerPoint
                      onOuting:(BOOL)isOuting
                       bicycle:(BOOL)isBicycle
                   tiltSetting:(double)tiltSetting
{
  std::vector<ms::LatLon> points;
  for (NSUInteger i = 0; i + 1 < marks.count; i += 2)
    points.emplace_back(marks[i].doubleValue, marks[i + 1].doubleValue);
  auto const camera = wearable::screen::FitOnScreen(
      {southWest.latitude, southWest.longitude}, {northEast.latitude, northEast.longitude}, points,
      MakeScreen(controls, sizePx, pxPerPoint), ToRect(freeAreaPx), _framework->GetTileSizePx(),
      wearable::WearableFramework::kMinZoom,
      [&](double zoom) { return wearable::GetTiltDegrees(isOuting, isBicycle, zoom, tiltSetting); });
  return {CLLocationCoordinate2DMake(camera.m_center.m_lat, camera.m_center.m_lon), camera.m_zoom};
}

+ (BOOL)followsControlsSecondsAfterFit:(double)sinceFit shown:(double)sinceShown
{
  return wearable::screen::FollowsControls(sinceFit, sinceShown);
}

+ (BOOL)isNameWhole:(CGRect)rectPx sizePx:(CGSize)sizePx panelPx:(double)panelPx clockPx:(double)clockPx
{
  return wearable::screen::IsNameWhole({sizePx.width, sizePx.height}, false /* isRound */, panelPx, clockPx,
                                       ToRect(rectPx));
}

+ (BOOL)isName:(CGRect)rectPx clearOfPosition:(CGPoint)pointPx radiusPx:(double)radiusPx
{
  return wearable::screen::IsNameClearOf({pointPx.x, pointPx.y}, radiusPx, ToRect(rectPx));
}

+ (BOOL)isPositionLowOnOuting:(BOOL)isOuting following:(BOOL)isFollowing turned:(BOOL)isMapTurned
{
  return wearable::screen::IsPositionLow(isOuting, isFollowing, isMapTurned);
}

+ (CGPoint)followedAnchorInSizePx:(CGSize)sizePx panelWidth:(double)panelWidth low:(BOOL)isLow overCard:(BOOL)isOverCard
{
  auto const anchor = wearable::screen::GetFollowedAnchor({sizePx.width, sizePx.height}, false /* isRound */,
                                                          panelWidth, isLow, isOverCard);
  return CGPointMake(anchor.x, anchor.y);
}

- (double)askedZoomFrom:(double)zoom
               position:(CLLocationCoordinate2D)position
                   stop:(CLLocationCoordinate2D)stop
                heading:(double)heading
                 sizePx:(CGSize)sizePx
             panelWidth:(double)panelWidth
              cardTopPx:(double)cardTopPx
                bicycle:(BOOL)isBicycle
            tiltSetting:(double)tiltSetting
       secondsAfterZoom:(double)seconds
{
  return wearable::screen::GetAskedZoom(zoom,
                                        {.m_position = {position.latitude, position.longitude},
                                         .m_stop = {stop.latitude, stop.longitude},
                                         .m_heading = heading,
                                         .m_sizePx = {sizePx.width, sizePx.height},
                                         .m_panelWidth = panelWidth,
                                         .m_cardTopPx = cardTopPx,
                                         .m_tileSizePx = static_cast<double>(_framework->GetTileSizePx())},
                                        seconds, [&](double z)
  { return wearable::GetTiltDegrees(true /* isOuting */, isBicycle, z, tiltSetting); });
}

+ (double)tiltOnOuting:(BOOL)isOuting bicycle:(BOOL)isBicycle zoom:(double)zoom setting:(double)setting
{
  return wearable::GetTiltDegrees(isOuting, isBicycle, zoom, setting);
}

+ (double)stepTiltFrom:(double)shown to:(double)target seconds:(double)seconds
{
  return wearable::StepTilt(shown, target, seconds);
}

+ (simd_double3x3)tiltMatrix:(double)degrees screenHeightPx:(double)heightPx
{
  auto const m = wearable::MakeTilt(degrees, heightPx).GetMatrix();
  return simd_matrix_from_rows(simd_make_double3(m[0], m[1], m[2]), simd_make_double3(m[3], m[4], m[5]),
                               simd_make_double3(m[6], m[7], m[8]));
}

+ (MWMWatchFrameShape)frameShapeForSizePx:(CGSize)sizePx
                           centerOffsetPx:(CGPoint)centerOffsetPx
                                     tilt:(double)tiltDegrees
                                 marginPx:(double)marginPx
{
  auto const viewport = MakeViewport({}, 0 /* zoom */, 0 /* heading */, centerOffsetPx, tiltDegrees, sizePx);
  auto const ground = wearable::WearableFramework::GetFrame(viewport, static_cast<uint32_t>(marginPx)).m_ground;
  return {CGSizeMake(ground.m_widthPx, ground.m_heightPx),
          CGPointMake(ground.m_centerOffsetPx.x, ground.m_centerOffsetPx.y)};
}

+ (BOOL)isSeen:(NSArray<NSNumber *> *)points
            sizePx:(CGSize)sizePx
    centerOffsetPx:(CGPoint)centerOffsetPx
              tilt:(double)tiltDegrees
          marginPx:(double)marginPx
           sparePx:(double)sparePx
{
  auto const viewport = MakeViewport({}, 0 /* zoom */, 0 /* heading */, centerOffsetPx, tiltDegrees, sizePx);
  std::vector<m2::PointF> px;
  for (NSUInteger i = 0; i + 1 < points.count; i += 2)
    px.emplace_back(points[i].floatValue, points[i + 1].floatValue);
  return wearable::WearableFramework::IsSeen(
      wearable::WearableFramework::GetFrame(viewport, static_cast<uint32_t>(marginPx)), px,
      static_cast<float>(sparePx));
}

+ (double)guidedZoomByBicycle:(BOOL)isBicycle speed:(double)speedMps
{
  return wearable::screen::GetGuidedZoom(isBicycle, speedMps);
}

+ (double)autoZoomFrom:(double)zoom byBicycle:(BOOL)isBicycle speed:(double)speedMps secondsAfterZoom:(double)seconds
{
  return wearable::screen::GetAutoZoom(zoom, isBicycle, speedMps, seconds);
}

+ (double)glideZoomFrom:(double)shown to:(double)target seconds:(NSTimeInterval)seconds
{
  return wearable::screen::GlideZoom(shown, target, seconds);
}

+ (double)frameZoomFrom:(double)shown to:(double)target last:(nullable NSNumber *)last
{
  return wearable::screen::GetFrameZoom(shown, target, last ? std::optional<double>(last.doubleValue) : std::nullopt);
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

+ (CGPoint)leastMoveOfPoint:(CGPoint)point
                   controls:(NSArray<NSNumber *> *)controls
                     sizePx:(CGSize)sizePx
                 pxPerPoint:(double)pxPerPoint
{
  auto const move = wearable::screen::GetLeastMoveClear({point.x, point.y}, MakeScreen(controls, sizePx, pxPerPoint));
  return CGPointMake(move.x, move.y);
}

- (void)setHeading:(double)heading centerOffsetPx:(CGPoint)centerOffsetPx tilt:(double)tiltDegrees
{
  _tiltDegrees = tiltDegrees;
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
                                       tilt:(double)tiltDegrees
                                     sizePx:(CGSize)sizePx
{
  wearable::Viewport const viewport = MakeViewport(center, zoom, heading, centerOffsetPx, tiltDegrees, sizePx);
  ms::LatLon const latLon = mercator::ToLatLon(
      _framework->FromScreen(viewport, {static_cast<float>(pointPx.x), static_cast<float>(pointPx.y)}));
  return CLLocationCoordinate2DMake(latLon.m_lat, latLon.m_lon);
}

- (double)tileSizePx
{
  return _framework->GetTileSizePx();
}

- (CGPoint)pointAtCoordinate:(CLLocationCoordinate2D)coordinate
                      center:(CLLocationCoordinate2D)center
                        zoom:(double)zoom
                     heading:(double)heading
              centerOffsetPx:(CGPoint)centerOffsetPx
                        tilt:(double)tiltDegrees
                      sizePx:(CGSize)sizePx
{
  wearable::Viewport const viewport = MakeViewport(center, zoom, heading, centerOffsetPx, tiltDegrees, sizePx);
  m2::PointF const point =
      _framework->ToScreen(viewport, mercator::FromLatLon(coordinate.latitude, coordinate.longitude));
  return CGPointMake(point.x, point.y);
}

- (MWMWatchPlace *)placeAtPoint:(CGPoint)pointPx radiusPx:(CGFloat)radiusPx
{
  float constexpr kIconRadius = 8;
  auto const [nearest, distance] = wearable::WearableFramework::GetTapped(
      _placedFrame, _placed, {static_cast<float>(pointPx.x), static_cast<float>(pointPx.y)},
      static_cast<float>(radiusPx), kIconRadius * static_cast<float>(_scale));
  if (!nearest)
    return nil;
  m2::PointD const mercator = _framework->FromScreen(_placedFrame.m_ground, nearest->m_anchor);
  return [[MWMWatchPlace alloc] initWithName:nearest->m_name
                                    mercator:mercator
                                  distancePx:distance
                                   featureId:nearest->m_featureId];
}

- (NSNumber *)otherWayAtPoint:(CGPoint)pointPx radiusPx:(CGFloat)radiusPx
{
  auto const way = _framework->GetOtherWayAt(_placedFrame.GetTilted(),
                                             {static_cast<float>(pointPx.x), static_cast<float>(pointPx.y)},
                                             static_cast<float>(radiusPx));
  return way ? @(*way) : nil;
}

- (wearable::PickedPoint const &)pickUnder:(m2::PointD const &)mark
                                      zoom:(double)zoom
                                     stops:(std::vector<wearable::PickStop> const &)stops
                                 direction:(std::optional<wearable::PointDirection::Target> const &)direction
{
  _picked = _framework->Pick(_placedFrame, _placed, mark, zoom, _picked, stops, direction);
  return _picked;
}

- (void)resetPick
{
  _picked = {};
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
                        marginPx:(double)marginPx
{
  wearable::Frame const frame = wearable::WearableFramework::GetFrame(
      MakeViewport(center, zoom, _headingDegrees, _centerOffsetPx, _tiltDegrees, sizePx),
      static_cast<uint32_t>(marginPx));
  wearable::Viewport const & ground = frame.m_ground;
  // Nothing new to show: the frame on the screen stays, as drape stops drawing when idle.
  if (!_needsFrame && !_hasMovedLabels && SameView(frame, _lastFrame))
    return nullptr;
  _needsFrame = NO;
  os_signpost_id_t const signpost = os_signpost_id_generate(SignpostLog());
  os_signpost_interval_begin(SignpostLog(), signpost, "Frame");
  auto const tiles = _framework->GetVisibleTiles(frame);

  CGContextRef const context = watch::CreateFlippedContext(ground.m_widthPx, ground.m_heightPx);
  watch::SetFillColor(context, _background);
  CGContextFillRect(context, CGRectMake(0, 0, ground.m_widthPx, ground.m_heightPx));
  CGContextSetInterpolationQuality(context, kCGInterpolationMedium);

  // Tiles go to their north-up square, turned by the heading around the center's point on the screen.
  wearable::TileSpace const space = wearable::WearableFramework::GetTileSpace(ground);
  m2::PointF const screenCenter(space.m_viewport.m_widthPx / 2.0f, space.m_viewport.m_heightPx / 2.0f);
  CGContextSaveGState(context);
  CGContextTranslateCTM(context, space.m_anchor.x, space.m_anchor.y);
  CGContextRotateCTM(context, -space.m_heading);
  CGContextTranslateCTM(context, -screenCenter.x, -screenCenter.y);
  for (auto const & tile : tiles)
  {
    // Whole pixels, so that neighbour tiles share edges without seams.
    auto const & r = tile.m_screenRect;
    CGFloat const x0 = std::round(r.minX()), y0 = std::round(r.minY());
    CGRect const rect = CGRectMake(x0, y0, std::round(r.maxX()) - x0, std::round(r.maxY()) - y0);
    CGImageRef const image = [self tileImage:tile.m_key];
    if (image)
      DrawImage(context, image, rect);
    else
      [self drawFallbackOf:tile.m_key inRect:rect context:context];
  }
  CGContextRestoreGState(context);

  wearable::UserFrame const user = _framework->GetUserFrame(frame);
  watch::DrawUserFrame(context, user);
  [self placeOverlaysFor:frame tiles:tiles userLabels:user.m_labels];
  _labels = [[MWMWatchMapLabels alloc] initWithPlaced:_placed marks:user.m_marks symbols:*_symbols images:_labelImages];
  _lastFrame = frame;

  CGImageRef const image = CGBitmapContextCreateImage(context);
  CGContextRelease(context);
  os_signpost_interval_end(SignpostLog(), signpost, "Frame");
  return image;
}

/// The labels and icons of the frame, also what a tap may select. While the map only moves, the last ones
/// move with it until kLabelsIntervalSeconds passes; then they are placed again, also for new tiles.
- (void)placeOverlaysFor:(wearable::Frame const &)frame
                   tiles:(std::vector<wearable::VisibleTile> const &)tiles
              userLabels:(std::vector<cpu_render::Overlay> const &)userLabels
{
  double const now = base::Timer::LocalTime();
  if (!_needsPlacement && frame.IsMoved(_placedFrame))
  {
    m2::PointD const & placedCenter = _placedFrame.m_ground.m_center;
    if (frame.m_ground.m_center == placedCenter && !_hasMovedLabels)
      return;
    if (now - _placedTime < kLabelsIntervalSeconds)
    {
      m2::PointF const from = _framework->ToScreen(_placedFrame.m_ground, placedCenter);
      m2::PointF const to = _framework->ToScreen(frame.m_ground, placedCenter);
      _placed.Shift(to - from);
      _placedFrame = frame;
      _hasMovedLabels = YES;
      return;
    }
  }
  os_signpost_id_t const signpost = os_signpost_id_generate(SignpostLog());
  os_signpost_interval_begin(SignpostLog(), signpost, "Labels");
  _placed = _framework->PlaceOverlays(frame, tiles, _measurer, userLabels);
  os_signpost_interval_end(SignpostLog(), signpost, "Labels");
  _placedFrame = frame;
  _placedTime = now;
  _needsPlacement = NO;
  _hasMovedLabels = NO;
}

/// Until a tile is rendered, the cached tiles of the zooms around it, as the phone keeps the previous zoom's
/// tiles: a coarser one stretched, if only one of the cover, then finer ones shrunk over it.
- (void)drawFallbackOf:(cpu_render::TileKey const &)key inRect:(CGRect)rect context:(CGContextRef)context
{
  CGContextSaveGState(context);
  CGContextClipToRect(context, rect);
  for (int up = 1; up <= key.m_zoom; ++up)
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
    CGImageRef const image = [self tileImage:child];
    if (!image)
      continue;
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
  size_t const visible = _framework->GetVisibleTiles(_lastFrame).size();
  [self evictTilesOver:std::min(visible, _tileOrder.size())];
  _labelImages.Clear();
  LOG(LINFO, ("Kept", _tileOrder.size(), "tile images"));
}

- (uint32_t)backgroundArgb
{
  return _background;
}

- (BOOL)hasMovedLabels
{
  return _hasMovedLabels;
}

- (void)allowTiles
{
  _isInterrupted = false;
}

- (void)interruptTiles
{
  _isInterrupted = true;
}

- (BOOL)renderTilesWithCenter:(CLLocationCoordinate2D)center
                         zoom:(double)zoom
                       sizePx:(CGSize)sizePx
                     marginPx:(double)marginPx
                         step:(MWMWatchTileStep)step
                      seconds:(NSTimeInterval)seconds
{
  base::Timer timer;
  auto const plan =
      _framework->GetTilePlan(MakeViewport(center, zoom, _headingDegrees, _centerOffsetPx, _tiltDegrees, sizePx),
                              static_cast<uint32_t>(marginPx), static_cast<wearable::TileStep>(step),
                              [self](cpu_render::TileKey const & key) { return _tileImages.contains(key); });
  // They become the most recent: the cover goes before the view when the memory is short.
  for (auto const & key : plan.m_kept)
    [self tileImage:key];
  for (size_t i = 0; i < plan.m_toRender.size(); ++i)
  {
    // At least one, then as many as fit: each frame composed costs as much as a simple tile.
    if (i > 0 && (_isInterrupted || timer.ElapsedSeconds() >= seconds))
      return YES;
    [self renderTile:plan.m_toRender[i] kept:plan.m_kept.size()];
    if (i < plan.m_awaited)
      [self setNeedsPlacement];
  }
  return !plan.m_toRender.empty();
}

- (void)renderTile:(cpu_render::TileKey const &)key kept:(size_t)kept
{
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
  // Never fewer than needed, or the missing ones would be rendered over and over.
  size_t const limit = GetTileImagesLimit(CGImageGetBytesPerRow(image) * CGImageGetHeight(image));
  [self evictTilesOver:std::max(kept, limit)];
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

- (double)metersPerPxAtLatitude:(double)latitude zoom:(double)zoom
{
  return wearable::GetMetersPerPixel(latitude, zoom, _framework->GetTileSizePx());
}

@end

@implementation MWMWatchScaleRing

- (instancetype)initWithMetersPerPx:(double)metersPerPx sidePx:(double)sidePx
{
  self = [super init];
  if (self)
  {
    auto const ring = wearable::GetScaleRing(metersPerPx, sidePx, measurement_utils::GetMeasurementUnits());
    _radiusPx = ring.m_radiusPx;
    _text = @(ring.m_text.c_str());
  }
  return self;
}

@end

@implementation MWMWatchTilePacer
{
  wearable::TilePacer _pacer;
}

- (void)onZoomAt:(NSTimeInterval)now
{
  _pacer.OnZoom(now);
}

- (void)onDragAt:(NSTimeInterval)now
{
  _pacer.OnDrag(now);
}

- (MWMWatchTileStep)stepAt:(NSTimeInterval)now saving:(BOOL)isSaving
{
  return static_cast<MWMWatchTileStep>(_pacer.GetStep(now, isSaving));
}

- (NSTimeInterval)secondsToNextAt:(NSTimeInterval)now saving:(BOOL)isSaving
{
  return _pacer.GetSecondsToNext(now, isSaving);
}

@end

@implementation MWMWatchScaleRingFader
{
  wearable::ScaleRingFader _fader;
}

- (void)aim
{
  _fader.Aim();
}

- (void)step:(double)seconds
{
  _fader.Step(seconds);
}

- (BOOL)isSettled
{
  return _fader.IsSettled();
}

- (double)opacity
{
  return _fader.Get();
}

@end

@implementation MWMWatchScaleRingShape

- (instancetype)initWithRadiusPx:(double)radiusPx
                        centerPx:(CGPoint)centerPx
                      textSizePx:(CGSize)textSizePx
                        controls:(NSArray<NSNumber *> *)controls
                      pxPerPoint:(double)pxPerPoint
                  centerOffsetPx:(CGPoint)centerOffsetPx
                            tilt:(double)tiltDegrees
                          sizePx:(CGSize)sizePx
{
  self = [super init];
  if (self)
  {
    m2::PointD const anchor(sizePx.width / 2 + centerOffsetPx.x, sizePx.height / 2 + centerOffsetPx.y);
    auto const shape = wearable::GetScaleRingShape(
        m2::PointD(centerPx.x, centerPx.y), radiusPx, wearable::MakeTilt(tiltDegrees, sizePx.height), anchor,
        m2::PointD(textSizePx.width, textSizePx.height), MakeScreen(controls, sizePx, pxPerPoint));
    CGMutablePathRef const line = CGPathCreateMutable();
    for (auto const & point : shape.m_line)
      if (CGPathIsEmpty(line))
        CGPathMoveToPoint(line, nullptr, point.x, point.y);
      else
        CGPathAddLineToPoint(line, nullptr, point.x, point.y);
    _line = line;
    _textCenter = CGPointMake(shape.m_textCenter.x, shape.m_textCenter.y);
  }
  return self;
}

- (void)dealloc
{
  CGPathRelease(_line);
}

@end

@implementation MWMWatchScaleRingRoom

- (instancetype)initWithRoom:(wearable::ScaleRingRoom const &)room
{
  self = [super init];
  if (self)
  {
    _centerPx = CGPointMake(room.m_center.x, room.m_center.y);
    _sidePx = room.m_sidePx;
  }
  return self;
}

- (instancetype)initWithSizePx:(CGSize)sizePx panelWidth:(double)panelWidth followedPx:(CGPoint)followedPx
{
  return [self initWithRoom:wearable::GetScaleRingRoom(m2::PointD(sizePx.width, sizePx.height), false /* isRound */,
                                                       panelWidth, m2::PointD(followedPx.x, followedPx.y))];
}

- (instancetype)initWithSizePx:(CGSize)sizePx panelWidth:(double)panelWidth
{
  return [self initWithRoom:wearable::GetScaleRingRoom(m2::PointD(sizePx.width, sizePx.height), false /* isRound */,
                                                       panelWidth, {})];
}

@end

#define SAME_NUMBER(objc, core, entry) static_assert(static_cast<NSInteger>(core::entry) == objc##entry)
SAME_NUMBER(MWMWatchTileStep, wearable::TileStep, Cover);
SAME_NUMBER(MWMWatchTileStep, wearable::TileStep, View);
SAME_NUMBER(MWMWatchTileStep, wearable::TileStep, Ahead);
SAME_NUMBER(MWMWatchPickedKind, wearable::PickedPoint::Kind, Point);
SAME_NUMBER(MWMWatchPickedKind, wearable::PickedPoint::Kind, Place);
SAME_NUMBER(MWMWatchPickedKind, wearable::PickedPoint::Kind, Junction);
SAME_NUMBER(MWMWatchPickedKind, wearable::PickedPoint::Kind, Stop);
SAME_NUMBER(MWMWatchPickedKind, wearable::PickedPoint::Kind, Direction);
#undef SAME_NUMBER

@implementation MWMWatchPicked

- (instancetype)initWithPicked:(wearable::PickedPoint const &)picked detail:(std::string const &)detail
{
  self = [super init];
  if (self)
  {
    _kind = static_cast<MWMWatchPickedKind>(picked.m_kind);
    ms::LatLon const latLon = mercator::ToLatLon(picked.m_point);
    _coordinate = CLLocationCoordinate2DMake(latLon.m_lat, latLon.m_lon);
    _name = @(picked.m_name.c_str());
    _detail = @(detail.c_str());
    if (picked.m_kind == wearable::PickedPoint::Kind::Place)
      _place = [[MWMWatchPlace alloc] initWithName:picked.m_name
                                          mercator:picked.m_point
                                        distancePx:0
                                         featureId:picked.m_featureId];
  }
  return self;
}

@end

@implementation MWMWatchMap (PickPoint)

- (MWMWatchPicked *)pickAt:(CLLocationCoordinate2D)mark
                      zoom:(double)zoom
                  position:(CLLocationCoordinate2D)position
                     stops:(NSArray<MWMWatchMapBookmark *> *)stops
                 direction:(MWMWatchMapBookmark *)direction
{
  std::vector<wearable::PickStop> routeStops;
  routeStops.reserve(stops.count);
  for (MWMWatchMapBookmark * stop in stops)
    routeStops.push_back(
        {mercator::FromLatLon(stop.coordinate.latitude, stop.coordinate.longitude), stop.name.UTF8String});
  std::optional<wearable::PointDirection::Target> target;
  if (direction)
    target = {{direction.coordinate.latitude, direction.coordinate.longitude}, direction.name.UTF8String};
  auto const & picked = [self pickUnder:mercator::FromLatLon(mark.latitude, mark.longitude)
                                   zoom:zoom
                                  stops:routeStops
                              direction:target];
  std::optional<m2::PointD> user;
  if (CLLocationCoordinate2DIsValid(position))
    user = mercator::FromLatLon(position.latitude, position.longitude);
  return [[MWMWatchPicked alloc] initWithPicked:picked detail:wearable::GetPickDetail(picked, user)];
}

+ (BOOL)mayRemoveStopOfPlanned:(BOOL)isPlanned followed:(BOOL)isFollowed alongTrack:(BOOL)isAlongTrack
{
  return wearable::MayRemoveStop(isPlanned, isFollowed, isAlongTrack);
}

+ (NSTimeInterval)pickStepSeconds
{
  return wearable::kPickStepSeconds;
}

@end

@implementation MWMWatchPickMarkPart

- (instancetype)initWithPart:(wearable::PickMarkPart const &)part
{
  self = [super init];
  if (self)
  {
    CGMutablePathRef const path = CGPathCreateMutable();
    for (size_t i = 0; i < part.m_line.size(); ++i)
    {
      auto const & p = part.m_line[i];
      if (i == 0)
        CGPathMoveToPoint(path, nullptr, p.x, p.y);
      else
        CGPathAddLineToPoint(path, nullptr, p.x, p.y);
    }
    CGPathCloseSubpath(path);
    _path = path;
    _width = part.m_width;
    _argb = part.m_color;
  }
  return self;
}

- (void)dealloc
{
  CGPathRelease(_path);
}

+ (NSArray<MWMWatchPickMarkPart *> *)partsOf:(std::vector<wearable::PickMarkPart> const &)mark
{
  auto * parts = [NSMutableArray<MWMWatchPickMarkPart *> array];
  for (auto const & part : mark)
    [parts addObject:[[MWMWatchPickMarkPart alloc] initWithPart:part]];
  return parts;
}

+ (NSArray<MWMWatchPickMarkPart *> *)partsInView:(MWMWatchView)view hasTarget:(BOOL)hasTarget
{
  return [self partsOf:wearable::GetPickMark(static_cast<wearable::View>(view), static_cast<bool>(hasTarget))];
}

+ (NSArray<MWMWatchPickMarkPart *> *)directionTargetInView:(MWMWatchView)view
{
  return [self partsOf:wearable::GetDirectionTargetMark(static_cast<wearable::View>(view))];
}

+ (NSArray<MWMWatchPickMarkPart *> *)directionEdgeInView:(MWMWatchView)view
{
  return [self partsOf:wearable::GetDirectionEdgeMark(static_cast<wearable::View>(view))];
}

@end

@implementation MWMWatchMap (PointDirection)

- (MWMWatchDirectionMarks)directionMarksTo:(CLLocationCoordinate2D)target
                                  position:(CLLocationCoordinate2D)position
                                textSizePx:(CGSize)textSizePx
                                   wayName:(CGRect)wayNamePx
                                  controls:(NSArray<NSNumber *> *)controls
                                pxPerPoint:(double)pxPerPoint
                                panelWidth:(double)panelWidth
                                    center:(CLLocationCoordinate2D)center
                                      zoom:(double)zoom
                                   heading:(double)heading
                            centerOffsetPx:(CGPoint)centerOffsetPx
                                      tilt:(double)tiltDegrees
                                    sizePx:(CGSize)sizePx
{
  std::optional<m2::PointD> user;
  if (CLLocationCoordinate2DIsValid(position))
    user = mercator::FromLatLon(position.latitude, position.longitude);
  auto const marks = self.framework.GetDirectionMarks(
      MakeViewport(center, zoom, heading, centerOffsetPx, tiltDegrees, sizePx),
      mercator::FromLatLon(target.latitude, target.longitude), user, MakeScreen(controls, sizePx, pxPerPoint),
      panelWidth, m2::PointD(textSizePx.width, textSizePx.height),
      CGRectIsNull(wayNamePx) ? std::nullopt : std::optional(ToRect(wayNamePx)));
  auto const toPoint = [](std::optional<m2::PointD> const & p) { return p ? CGPointMake(p->x, p->y) : CGPointZero; };
  return {.target = toPoint(marks.m_target),
          .edge = toPoint(marks.m_edge),
          .angle = marks.m_angle,
          .text = toPoint(marks.m_text),
          .hasTarget = marks.m_target.has_value(),
          .hasEdge = marks.m_edge.has_value(),
          .hasText = marks.m_text.has_value()};
}

+ (BOOL)isTap:(CGPoint)tap onDirectionMarks:(MWMWatchDirectionMarks)marks radius:(double)radius
{
  wearable::DirectionMarks shown;
  if (marks.hasTarget)
    shown.m_target = {marks.target.x, marks.target.y};
  if (marks.hasEdge)
    shown.m_edge = {marks.edge.x, marks.edge.y};
  return wearable::IsOnDirectionMark(shown, {tap.x, tap.y}, radius);
}

@end
