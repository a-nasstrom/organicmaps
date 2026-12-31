#import <CoreGraphics/CoreGraphics.h>
#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>
#import <simd/simd.h>

#import "MWMWatchMapLabels.h"
#import "MWMWatchPlaceInfo.h"
#import "MWMWatchPosition.h"

NS_ASSUME_NONNULL_BEGIN

@class MWMWatchDraftLine;
@class MWMWatchOtherWay;

/// A composed frame: its pixels, and the center's right of and below its middle.
typedef struct
{
  CGSize sizePx;
  CGPoint centerOffsetPx;
} MWMWatchFrameShape NS_SWIFT_NAME(WatchFrameShape);

/// Where the map looks and how near.
typedef struct NS_SWIFT_NAME(WatchCamera)
{
  CLLocationCoordinate2D center;
  double zoom;
} MWMWatchCamera;

/// A round button over the map: the middles of a finger's target and of what is drawn in it.
typedef struct NS_SWIFT_NAME(WatchRoundButton)
{
  CGPoint target;
  CGPoint circle;
} MWMWatchRoundButton;

/// The zoom button and what it opens (wearable::screen::ZoomDial); without room for them it is not shown.
typedef struct NS_SWIFT_NAME(WatchZoomDial)
{
  MWMWatchRoundButton main;
  MWMWatchRoundButton zoomIn;
  MWMWatchRoundButton zoomOut;
  bool hasRoom;
} MWMWatchZoomDial;

/// A track to draw: interleaved latitude and longitude 32-bit floats.
NS_SWIFT_NAME(WatchMapTrack)
NS_SWIFT_SENDABLE
@interface MWMWatchMapTrack : NSObject
@property(nonatomic, readonly) NSData * latLons;
@property(nonatomic, readonly) uint32_t argb;
/// Drawn bold over a white casing, as a selected track on the phone.
@property(nonatomic, readonly) BOOL selected;
- (instancetype)initWithLatLons:(NSData *)latLons argb:(uint32_t)argb selected:(BOOL)selected NS_DESIGNATED_INITIALIZER;
- (instancetype)initWithLatLons:(NSData *)latLons argb:(uint32_t)argb;
- (instancetype)init NS_UNAVAILABLE;
@end

/// A named object of the map.
NS_SWIFT_NAME(WatchPlace)
NS_SWIFT_SENDABLE
@interface MWMWatchPlace : NSObject
@property(nonatomic, readonly) CLLocationCoordinate2D coordinate;
@property(nonatomic, readonly) NSString * name;
/// From the tap to its icon or label, 0 on it.
@property(nonatomic, readonly) CGFloat distancePx;
- (instancetype)init NS_UNAVAILABLE;
@end

/// Where the names of bookmarks go, as the phone's setting.
typedef NS_ENUM(NSInteger, MWMWatchNamePlacement) {
  MWMWatchNamePlacementBottom,
  MWMWatchNamePlacementRight,
  MWMWatchNamePlacementHidden,
} NS_SWIFT_NAME(WatchNamePlacement);

/// Which tiles it is time to render (wearable::TileStep).
typedef NS_ENUM(NSInteger, MWMWatchTileStep) {
  /// Only what leaves no empty squares.
  MWMWatchTileStepCover,
  /// The view's.
  MWMWatchTileStepView,
  /// And the cover, to zoom out from here later.
  MWMWatchTileStepAhead,
} NS_SWIFT_NAME(WatchTileStep);

/// How a mark looks on the map (wearable::MarkShape).
typedef NS_ENUM(NSInteger, MWMWatchMarkShape) {
  /// A bookmark of the phone's lists.
  MWMWatchMarkShapeDot,
  /// A place saved on the watch with the heart.
  MWMWatchMarkShapeHeart,
  /// The selected object: a halo around its icon.
  MWMWatchMarkShapeHalo,
  /// The finish of a route being built: its flag.
  MWMWatchMarkShapeFinish,
} NS_SWIFT_NAME(WatchMarkShape);

NS_SWIFT_NAME(WatchMapBookmark)
NS_SWIFT_SENDABLE
@interface MWMWatchMapBookmark : NSObject
@property(nonatomic, readonly) CLLocationCoordinate2D coordinate;
@property(nonatomic, readonly) uint32_t argb;
@property(nonatomic, readonly) NSString * name;
/// A point of the route, as the phone draws them: larger, its number or letter inside.
@property(nonatomic, readonly) BOOL routePoint;
@property(nonatomic, readonly) MWMWatchMarkShape shape;
/// A route point the user tapped: larger, in a ring.
@property(nonatomic, getter=isChosen) BOOL chosen;
- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate
                              argb:(uint32_t)argb
                              name:(NSString *)name
                        routePoint:(BOOL)routePoint
                             shape:(MWMWatchMarkShape)shape NS_DESIGNATED_INITIALIZER;
- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate
                              argb:(uint32_t)argb
                              name:(NSString *)name
                        routePoint:(BOOL)routePoint;
- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate
                              argb:(uint32_t)argb
                              name:(NSString *)name
                             shape:(MWMWatchMarkShape)shape;
- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate argb:(uint32_t)argb name:(NSString *)name;
- (instancetype)init NS_UNAVAILABLE;
@end

/// The map for the watch: owns the C++ core (wearable::WearableFramework) and draws frames with
/// CoreGraphics. Not thread safe: create it and call it from one serial queue, except for the pure
/// -centerByDragging:zoom:deltaPx: and -zoomToFitSouthWest:northEast:sizePx:, which may be called from
/// any thread.
@interface MWMWatchMap : NSObject

@property(class, nonatomic, readonly) double minZoom;
@property(class, nonatomic, readonly) double maxZoom;

/// Loads styles and symbols from the app bundle. `scale` is the screen scale, `language` a two-letter
/// code for captions.
- (instancetype)initWithScale:(CGFloat)scale language:(NSString *)language NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

/// Registers every .mwm file in the directory; returns how many were registered.
- (NSInteger)registerMapsInDirectory:(NSString *)directory;
/// Registers one map, replacing a registered map of the same name; returns NO if it cannot be read.
- (BOOL)registerMapAtPath:(NSString *)path NS_SWIFT_NAME(registerMap(atPath:));
/// Forgets the map so that its file can be deleted or replaced.
- (BOOL)deregisterMapAtPath:(NSString *)path NS_SWIFT_NAME(deregisterMap(atPath:));
/// Whether any map except World and WorldCoasts is registered.
@property(nonatomic, readonly) BOOL hasCountryMaps;
/// File names (without extension) of the registered country maps, for routing.
@property(nonatomic, readonly) NSArray<NSString *> * countryMapIds;
/// Data versions (like 261110) of all registered maps, World maps included, by file name.
@property(nonatomic, readonly) NSDictionary<NSString *, NSNumber *> * mapVersions;
/// File names (without extension) of the maps whose files could not be read: not on the map, offered to download
/// again.
@property(nonatomic, readonly) NSArray<NSString *> * brokenMapIds;
/// Center of the registered country maps, or of the world when there are none.
@property(nonatomic, readonly) CLLocationCoordinate2D countryMapsCenter;

/// The route as interleaved latitude and longitude 32-bit floats; nil clears it.
/// `breaks` of a way back (`WatchRouter.wayBackBreaks`: pairs of from and to, meters along it) are drawn as an
/// approach, the segments over the `ground` (`WatchRouter.groundSegments`) dashed. `name` of a trail or a track, empty
/// for another route, is told where the way along it has none.
- (void)setRouteLatLons:(nullable NSData *)latLons
                 breaks:(NSArray<NSNumber *> *)breaks
                 ground:(NSArray<NSNumber *> *)ground
                   name:(NSString *)name;
/// The marks dropped on the outing, interleaved as the route; nil clears them.
- (void)setOutingMarksLatLons:(nullable NSData *)latLons;
/// The approach to the route's start, drawn apart from the route (dashed green); nil clears it.
- (void)setApproachLatLons:(nullable NSData *)latLons;
/// The other ways beside the route, pale under it, each with its label ("+9 min") at a part of its own; none clears
/// them.
- (void)setOtherWays:(NSArray<MWMWatchOtherWay *> *)ways labels:(NSArray<NSString *> *)labels;
/// The labels keep clear of the controls, as +freeAreaWithControls: has them; told each time these change while there
/// are other ways.
- (void)setOtherWaysControls:(NSArray<NSNumber *> *)controls
                      sizePx:(CGSize)sizePx
                  pxPerPoint:(double)pxPerPoint NS_SWIFT_NAME(setOtherWaysControls(_:sizePx:pxPerPoint:));
/// The legs of a route by points, in the route's color; none clears them.
- (void)setDraft:(NSArray<MWMWatchDraftLine *> *)lines;
- (void)setTracks:(NSArray<MWMWatchMapTrack *> *)tracks bookmarks:(NSArray<MWMWatchMapBookmark *> *)bookmarks;
/// What the map tells while a navigation or a recording goes on (wearable::Outing): the user's position,
/// kCLLocationCoordinate2DInvalid while not known, the screen's width beside the panel and its size. YES when a
/// frame must be drawn for its labels; the tiles stay.
- (BOOL)setOuting:(BOOL)isActive
         position:(CLLocationCoordinate2D)position
      freeWidthPx:(CGFloat)freeWidthPx
         screenPx:(CGSize)screenPx NS_SWIFT_NAME(setOuting(_:position:freeWidthPx:screenPx:));
/// The regions of the maps on the watch, shown zoomed out: rings of interleaved latitude and longitude floats.
- (void)setRegions:(NSArray<NSData *> *)rings;

/// Hiking and cycling routes of the map data drawn over their roads.
- (void)setTrailsHiking:(BOOL)hiking cycling:(BOOL)cycling NS_SWIFT_NAME(setTrails(hiking:cycling:));
/// Terrain files kept as on the phone, in "<directory>/<version>/<id>.twm"; returns the blocks registered.
- (NSInteger)registerTerrainInDirectory:(NSString *)directory NS_SWIFT_NAME(registerTerrain(inDirectory:));
/// Meters above the sea at the point from the terrain files, nil where there are none.
- (nullable NSNumber *)elevationAt:(CLLocationCoordinate2D)coordinate NS_SWIFT_NAME(elevation(at:));
/// What an outing of the history is called (wearable::GetOutingName): its own name when it tells something, else the
/// place nearest its start; empty where neither. On the map's queue.
- (NSString *)outingName:(NSString *)name
                latitude:(double)latitude
               longitude:(double)longitude NS_SWIFT_NAME(outingName(_:latitude:longitude:));
/// Forgets the blocks so that their files can be deleted.
- (void)deregisterTerrain:(NSArray<NSString *> *)blockIds NS_SWIFT_NAME(deregisterTerrain(_:));
/// Contour lines and hill shading from the terrain files, as the phone's terrain layer.
- (void)setTerrainVisible:(BOOL)visible NS_SWIFT_NAME(setTerrain(visible:));
/// Draws the tiles again, e.g. for other units of the contour lines.
- (void)invalidateTiles;
/// As the phone's map settings.
- (void)setLargeFont:(BOOL)large;
- (void)setNamePlacement:(MWMWatchNamePlacement)placement;
/// Feet and miles for the contour lines and what the core formats.
+ (void)setImperialUnits:(BOOL)imperial;
/// A distance in the units set, as the core writes it (platform::Distance), the same as on Wear OS: 990 m, 1 km.
+ (NSString *)formattedDistance:(double)meters NS_SWIFT_NAME(formattedDistance(_:));
/// How far a place is from the user, one number wherever it is told (wearable::FormatDistance).
+ (NSString *)formattedDistanceFrom:(CLLocationCoordinate2D)from
                                 to:(CLLocationCoordinate2D)to NS_SWIFT_NAME(formattedDistance(from:to:));

/// The map of the view, of the default or the outdoors style, as the phone's map styles.
- (void)setStyleOutdoors:(BOOL)outdoors view:(MWMWatchView)view NS_SWIFT_NAME(setStyle(outdoors:view:));
/// The view now by the appearance setting, at the user's last known position, else the saved middle of the map;
/// an invalid coordinate when neither is known (wearable::GetCurrentView).
+ (MWMWatchCurrentView)currentViewWithAppearance:(MWMWatchAppearance)appearance
                                              at:(CLLocationCoordinate2D)place NS_SWIFT_NAME(currentView(_:at:));

/// The largest rectangle of a screen of `sizePx` clear of the controls over the map, their frames four numbers each
/// (left, top, right, bottom), in pixels with y down (wearable::screen::GetFreeArea): found when the controls change
/// and kept, as its search is long.
+ (CGRect)freeAreaWithControls:(NSArray<NSNumber *> *)controls
                        sizePx:(CGSize)sizePx
                    pxPerPoint:(double)pxPerPoint NS_SWIFT_NAME(freeArea(controls:sizePx:pxPerPoint:));

/// The zoom button, its + and its - among the other controls (wearable::screen::GetZoomDial), in pixels: next to "my
/// position", whose target's middle is `besidePx`. `ownPlacePx` is where the user's own mark is beside the panel, off
/// the screen without one.
+ (MWMWatchZoomDial)zoomDialWithControls:(NSArray<NSNumber *> *)controls
                                  sizePx:(CGSize)sizePx
                              pxPerPoint:(double)pxPerPoint
                                besidePx:(CGPoint)besidePx
                                targetPx:(double)targetPx
                                circlePx:(double)circlePx
                              ownPlacePx:(CGPoint)ownPlacePx
    NS_SWIFT_NAME(zoomDial(controls:sizePx:pxPerPoint:besidePx:targetPx:circlePx:ownPlacePx:));

/// The camera, north up, that shows the area between the corners whole on a screen of `sizePx`: the marks (a route's
/// ends and stops, interleaved latitudes and longitudes) clear of the controls, or without marks the whole area
/// within `freeAreaPx` (wearable::screen::FitOnScreen), on the map leaned back as +tiltOnOuting: tells.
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
    NS_SWIFT_NAME(fit(southWest:northEast:marks:controls:freeAreaPx:sizePx:pxPerPoint:isOuting:isBicycle:tiltSetting:));

/// A change of the controls this long after the last fit, and after a view was shown for the user, moves the map to fit
/// it again (wearable::screen::FollowsControls); later it never does.
+ (BOOL)followsControlsSecondsAfterFit:(double)sinceFit
                                 shown:(double)sinceShown
    NS_SWIFT_NAME(followsControls(secondsAfterFit:secondsAfterShown:));

/// The shown zoom after the seconds on its way to where the crown asks (wearable::screen::GlideZoom).
+ (double)glideZoomFrom:(double)shown
                     to:(double)target
                seconds:(NSTimeInterval)seconds NS_SWIFT_NAME(glideZoom(from:to:seconds:));

/// The zoom the next frame is composed for, from that of the last one, nil at first (wearable::screen::GetFrameZoom).
+ (double)frameZoomFrom:(double)shown
                     to:(double)target
                   last:(nullable NSNumber *)last NS_SWIFT_NAME(frameZoom(from:to:last:));

/// The zoom a double tap on the map goes to from this one: two zooms, each tap the other one
/// (wearable::screen::GetDoubleTapZoom); in from a route shown whole.
+ (double)doubleTapZoomFrom:(double)zoom routeWhole:(BOOL)isRouteWhole NS_SWIFT_NAME(doubleTapZoom(from:isRouteWhole:));

/// Whether a place's name is whole there, in pixels: beside the panel and under the clock; hidden otherwise
/// (wearable::screen::IsNameWhole).
+ (BOOL)isNameWhole:(CGRect)rectPx
             sizePx:(CGSize)sizePx
            panelPx:(double)panelPx
            clockPx:(double)clockPx NS_SWIFT_NAME(isNameWhole(_:sizePx:panelPx:clockPx:));
/// Whether a place's name leaves the position's mark alone, in pixels (wearable::screen::IsNameClearOf).
+ (BOOL)isName:(CGRect)rectPx
    clearOfPosition:(CGPoint)pointPx
           radiusPx:(double)radiusPx NS_SWIFT_NAME(isName(_:clearOf:radiusPx:));
/// Whether the followed position is low on the screen (wearable::screen::IsPositionLow).
+ (BOOL)isPositionLowOnOuting:(BOOL)isOuting
                    following:(BOOL)isFollowing
                       turned:(BOOL)isMapTurned NS_SWIFT_NAME(isPositionLow(isOuting:isFollowing:isMapTurned:));
/// The position's place while the map follows it, as fractions of the screen: beside a panel of this share of the width
/// at the left edge, or low, or over a card that comes on the way (wearable::screen::GetFollowedAnchor).
+ (CGPoint)followedAnchorInSizePx:(CGSize)sizePx
                       panelWidth:(double)panelWidth
                              low:(BOOL)isLow
                         overCard:(BOOL)isOverCard NS_SWIFT_NAME(followedAnchor(sizePx:panelWidth:isLow:isOverCard:));
/// The zoom once that card comes, for the stop to be seen over its upper edge; `zoom` itself for none
/// (wearable::screen::GetAskedZoom). The tilt as +tiltOnOuting: tells on an outing.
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
    NS_SWIFT_NAME(askedZoom(from:position:stop:heading:sizePx:panelWidth:cardTopPx:isBicycle:tiltSetting:secondsAfterZoom:));

/// The angle the map is leaned back to, degrees; `setting` is that of the trials, negative for the core's own
/// (wearable::GetTiltDegrees).
+ (double)tiltOnOuting:(BOOL)isOuting
               bicycle:(BOOL)isBicycle
                  zoom:(double)zoom
               setting:(double)setting NS_SWIFT_NAME(tilt(isOuting:isBicycle:zoom:setting:));
/// The angle shown after the seconds, on its way to the target (wearable::StepTilt).
+ (double)stepTiltFrom:(double)shown
                    to:(double)target
               seconds:(double)seconds NS_SWIFT_NAME(stepTilt(from:to:seconds:));
/// The tilt for columns of pixels from the position's place on a screen of this height (wearable::Tilt).
+ (simd_double3x3)tiltMatrix:(double)degrees
              screenHeightPx:(double)heightPx NS_SWIFT_NAME(tiltMatrix(_:screenHeightPx:));
/// The frame composed for a screen shown so: bigger than it by the margin on each side, and tilted by what the screen
/// sees ahead (wearable::Frame).
+ (MWMWatchFrameShape)frameShapeForSizePx:(CGSize)sizePx
                           centerOffsetPx:(CGPoint)centerOffsetPx
                                     tilt:(double)tiltDegrees
                                 marginPx:(double)marginPx
    NS_SWIFT_NAME(frameShape(sizePx:centerOffsetPx:tilt:marginPx:));
/// Whether the points of that frame, two numbers each, are where its tiles are, this far from their edge
/// (wearable::WearableFramework::IsSeen).
+ (BOOL)isSeen:(NSArray<NSNumber *> *)points
            sizePx:(CGSize)sizePx
    centerOffsetPx:(CGPoint)centerOffsetPx
              tilt:(double)tiltDegrees
          marginPx:(double)marginPx
           sparePx:(double)sparePx NS_SWIFT_NAME(isSeen(_:sizePx:centerOffsetPx:tilt:marginPx:sparePx:));

/// The zoom while an outing goes, by its speed, negative when not known (wearable::screen::GetGuidedZoom).
+ (double)guidedZoomByBicycle:(BOOL)isBicycle speed:(double)speedMps NS_SWIFT_NAME(guidedZoom(isBicycle:speed:));
/// The zoom the auto zoom sets with a position; `zoom` itself for none (wearable::screen::GetAutoZoom).
+ (double)autoZoomFrom:(double)zoom
             byBicycle:(BOOL)isBicycle
                 speed:(double)speedMps
      secondsAfterZoom:(double)seconds NS_SWIFT_NAME(autoZoom(from:isBicycle:speed:secondsAfterZoom:));

/// How far to move the map so that the point comes clear of the controls: zero while it is
/// (wearable::screen::GetMoveClear).
+ (CGPoint)moveOfPoint:(CGPoint)point
              controls:(NSArray<NSNumber *> *)controls
            freeAreaPx:(CGRect)freeAreaPx
                sizePx:(CGSize)sizePx
            pxPerPoint:(double)pxPerPoint NS_SWIFT_NAME(move(of:controls:freeAreaPx:sizePx:pxPerPoint:));
/// No farther than it needs (wearable::screen::GetLeastMoveClear).
+ (CGPoint)leastMoveOfPoint:(CGPoint)point
                   controls:(NSArray<NSNumber *> *)controls
                     sizePx:(CGSize)sizePx
                 pxPerPoint:(double)pxPerPoint NS_SWIFT_NAME(leastMove(of:controls:sizePx:pxPerPoint:));

/// How the next frames show the map: the direction at the top of the screen in degrees clockwise from
/// the north (0 is north up), the pixels right of and below the middle of the screen where the center goes: beside
/// a panel, and to show more of the way ahead while navigating, and the angle the map is leaned back by there.
- (void)setHeading:(double)heading centerOffsetPx:(CGPoint)centerOffsetPx tilt:(double)tiltDegrees;

/// The point of the map under a point of a screen of `sizePx` pixels showing the map as -setHeading: tells.
/// Pure: may be called on any thread.
- (CLLocationCoordinate2D)coordinateAtPoint:(CGPoint)pointPx
                                     center:(CLLocationCoordinate2D)center
                                       zoom:(double)zoom
                                    heading:(double)heading
                             centerOffsetPx:(CGPoint)centerOffsetPx
                                       tilt:(double)tiltDegrees
                                     sizePx:(CGSize)sizePx
    NS_SWIFT_NAME(coordinate(atPoint:center:zoom:heading:centerOffsetPx:tilt:sizePx:));
/// Of a tile of the map at its zoom.
@property(nonatomic, readonly) double tileSizePx;
/// Where the point of the map is on such a screen: the inverse of coordinateAtPoint. Pure.
- (CGPoint)pointAtCoordinate:(CLLocationCoordinate2D)coordinate
                      center:(CLLocationCoordinate2D)center
                        zoom:(double)zoom
                     heading:(double)heading
              centerOffsetPx:(CGPoint)centerOffsetPx
                        tilt:(double)tiltDegrees
                      sizePx:(CGSize)sizePx NS_SWIFT_NAME(point(at:center:zoom:heading:centerOffsetPx:tilt:sizePx:));
/// The named icon or label of the last frame under a point of it, within the radius in pixels, as a tap
/// on the phone's map selects what is drawn.
- (nullable MWMWatchPlace *)placeAtPoint:(CGPoint)pointPx
                                radiusPx:(CGFloat)radiusPx NS_SWIFT_NAME(place(atPoint:radiusPx:));
/// The number of the other way a tap at a point of the last frame means, by its label or its line
/// (wearable::WearableFramework::GetOtherWayAt); nil for none.
- (nullable NSNumber *)otherWayAtPoint:(CGPoint)pointPx
                              radiusPx:(CGFloat)radiusPx NS_SWIFT_NAME(otherWay(atPoint:radiusPx:));
/// What the place page tells about the object of the place, nil for a mark of the user.
- (nullable MWMWatchPlaceInfo *)infoOfPlace:(MWMWatchPlace *)place NS_SWIFT_NAME(info(of:));
/// The link the phone shares for a place: https://omaps.app/... that opens Organic Maps or a browser.
+ (NSString *)shareURLAt:(CLLocationCoordinate2D)coordinate
                    zoom:(double)zoom
                    name:(NSString *)name NS_SWIFT_NAME(shareURL(at:zoom:name:));

/// Draws the frame for a screen of `sizePx` pixels (+frameShapeForSizePx:), flat, from cached tiles; NULL when it would
/// be the last one again. Where the tiles are not rendered yet it shows those of the zooms around; render them with
/// -renderTilesWithCenter: and draw the frame again.
- (nullable CGImageRef)newFrameWithCenter:(CLLocationCoordinate2D)center
                                     zoom:(double)zoom
                                   sizePx:(CGSize)sizePx
                                 marginPx:(double)marginPx CF_RETURNS_RETAINED;
/// The labels of the last frame, not in its image.
@property(nonatomic, readonly, nullable) MWMWatchMapLabels * labels;
/// The last frame moved the labels of an earlier one with the map instead of placing them: draw a frame
/// again when the map stops, to place them for it.
@property(nonatomic, readonly) BOOL hasMovedLabels;
/// The ground's color of the last frame.
@property(nonatomic, readonly) uint32_t backgroundArgb;
/// Renders the tiles still missing for the view the map goes to (wearable::GetTilePlan), turned and tilted as told
/// last: at least one and more for up to `seconds` or until -interruptTiles. NO when none was: all are there.
- (BOOL)renderTilesWithCenter:(CLLocationCoordinate2D)center
                         zoom:(double)zoom
                       sizePx:(CGSize)sizePx
                     marginPx:(double)marginPx
                         step:(MWMWatchTileStep)step
                      seconds:(NSTimeInterval)seconds;
/// Before -renderTiles… is sent to its queue: an interruption that comes until it begins counts. From any thread.
- (void)allowTiles;
/// The map goes elsewhere or wants a frame: no more tiles after the one being rendered. From any thread.
- (void)interruptTiles;

/// Frees the rendered tiles but the last frame's, when the app goes to the background or runs low on
/// memory.
- (void)trimCaches;

/// Moves `center` by `deltaPx` screen pixels at `zoom`: dragging the map right moves the center left.
- (CLLocationCoordinate2D)centerByDragging:(CLLocationCoordinate2D)center
                                      zoom:(double)zoom
                                   heading:(double)heading
                                   deltaPx:(CGPoint)deltaPx;

/// Meters on the ground in a pixel of the flat map at the latitude (wearable::GetMetersPerPixel). Pure.
- (double)metersPerPxAtLatitude:(double)latitude zoom:(double)zoom NS_SWIFT_NAME(metersPerPx(latitude:zoom:));

@end

/// The ring of scale while the user zooms, in the units set (wearable::GetScaleRing).
NS_SWIFT_NAME(WatchScaleRing)
NS_SWIFT_SENDABLE
@interface MWMWatchScaleRing : NSObject
/// Of the flat map.
@property(nonatomic, readonly) double radiusPx;
/// The distance to the ring: "85 m", "1.2 km", "900 ft", "0.75 mi".
@property(nonatomic, readonly) NSString * text;
/// In the room of this side around its center.
- (instancetype)initWithMetersPerPx:(double)metersPerPx sidePx:(double)sidePx NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;
@end

/// Which tiles it is time to render as the user zooms and drags the map, as on Wear OS (wearable::TilePacer); the times
/// are of the system's uptime.
NS_SWIFT_NAME(WatchTilePacer)
@interface MWMWatchTilePacer : NSObject
/// The zoom the map goes to is another one.
- (void)onZoomAt:(NSTimeInterval)now NS_SWIFT_NAME(onZoom(at:));
- (void)onDragAt:(NSTimeInterval)now NS_SWIFT_NAME(onDrag(at:));
/// Saving the battery nothing is rendered ahead.
- (MWMWatchTileStep)stepAt:(NSTimeInterval)now saving:(BOOL)isSaving NS_SWIFT_NAME(step(at:saving:));
/// To the next step, 0 when none comes by itself.
- (NSTimeInterval)secondsToNextAt:(NSTimeInterval)now saving:(BOOL)isSaving NS_SWIFT_NAME(secondsToNext(at:saving:));
@end

/// How much of the ring of scale is seen, as on Wear OS (wearable::ScaleRingFader): whole for 1.5 s after the last
/// zoom by hand, then it fades in 0.4 s.
NS_SWIFT_NAME(WatchScaleRingFader)
@interface MWMWatchScaleRingFader : NSObject
/// The zoom is changed by hand, now.
- (void)aim;
/// The seconds since the last step or aim; infinite: gone at once.
- (void)step:(double)seconds NS_SWIFT_NAME(step(seconds:));
/// The ring is gone: no more steps are needed.
@property(nonatomic, readonly) BOOL isSettled;
/// From 0, no ring, to 1.
@property(nonatomic, readonly) double opacity;
@end

/// The ring of scale on the screen, in pixels (wearable::GetScaleRingShape).
NS_SWIFT_NAME(WatchScaleRingShape)
@interface MWMWatchScaleRingShape : NSObject
/// Interrupted by the text.
@property(nonatomic, readonly) CGPathRef line;
@property(nonatomic, readonly) CGPoint textCenter;
/// Of this radius on the flat map, lying on the tilted one around the point of the screen; the text of this size is
/// clear of the controls (as +freeAreaWithControls:).
- (instancetype)initWithRadiusPx:(double)radiusPx
                        centerPx:(CGPoint)centerPx
                      textSizePx:(CGSize)textSizePx
                        controls:(NSArray<NSNumber *> *)controls
                      pxPerPoint:(double)pxPerPoint
                  centerOffsetPx:(CGPoint)centerOffsetPx
                            tilt:(double)tiltDegrees
                          sizePx:(CGSize)sizePx NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;
@end

/// Where the ring of scale is on the screen and the room around it, as on Wear OS (wearable::GetScaleRingRoom).
NS_SWIFT_NAME(WatchScaleRingRoom)
NS_SWIFT_SENDABLE
@interface MWMWatchScaleRingRoom : NSObject
/// The ring's center, pixels.
@property(nonatomic, readonly) CGPoint centerPx;
/// `sidePx` of WatchScaleRing.
@property(nonatomic, readonly) double sidePx;
/// Around the position the map follows, at its place on the screen.
- (instancetype)initWithSizePx:(CGSize)sizePx panelWidth:(double)panelWidth followedPx:(CGPoint)followedPx;
/// Around the middle of what is seen of the moved map; `panelWidth` is the share of the width a panel at the left
/// takes.
- (instancetype)initWithSizePx:(CGSize)sizePx panelWidth:(double)panelWidth;
- (instancetype)init NS_UNAVAILABLE;
@end

/// What the mark in the middle of the map is drawn to (wearable::PickedPoint::Kind).
typedef NS_ENUM(NSInteger, MWMWatchPickedKind) {
  /// Nothing near: the point itself.
  MWMWatchPickedKindPoint,
  MWMWatchPickedKindPlace,
  MWMWatchPickedKindJunction,
  /// Of the route, to take it out.
  MWMWatchPickedKindStop,
  /// The point the direction to which is shown, to clear it.
  MWMWatchPickedKindDirection,
} NS_SWIFT_NAME(WatchPickedKind);

/// What is under the mark while a point of the map is chosen.
NS_SWIFT_NAME(WatchPicked)
NS_SWIFT_SENDABLE
@interface MWMWatchPicked : NSObject
@property(nonatomic, readonly) MWMWatchPickedKind kind;
/// Of what is under the mark, not the mark's: the map slides there once it stops.
@property(nonatomic, readonly) CLLocationCoordinate2D coordinate;
/// May be empty: a junction of nameless ways, a point.
@property(nonatomic, readonly) NSString * name;
/// The distance from the user, or the coordinates while the position is not known.
@property(nonatomic, readonly) NSString * detail;
/// For the place's card.
@property(nonatomic, readonly, nullable) MWMWatchPlace * place;
- (instancetype)init NS_UNAVAILABLE;
@end

@interface MWMWatchMap (PickPoint)
/// What is under the mark over this point of the map at this zoom, by the last frame
/// (wearable::WearableFramework::Pick). `position` is the user's, invalid while not known. Once the mark is on what was
/// told last, that stays. `stops` are those of the route that may be taken out, with their names (+mayRemoveStop...),
/// `direction` the point the direction to which is shown.
- (MWMWatchPicked *)pickAt:(CLLocationCoordinate2D)mark
                      zoom:(double)zoom
                  position:(CLLocationCoordinate2D)position
                     stops:(NSArray<MWMWatchMapBookmark *> *)stops
                 direction:(nullable MWMWatchMapBookmark *)direction
    NS_SWIFT_NAME(pick(at:zoom:position:stops:direction:));
/// A stop may be taken out of the route, to skip it while the route is followed (wearable::MayRemoveStop).
+ (BOOL)mayRemoveStopOfPlanned:(BOOL)isPlanned
                      followed:(BOOL)isFollowed
                    alongTrack:(BOOL)isAlongTrack NS_SWIFT_NAME(mayRemoveStop(isPlanned:isFollowed:isAlongTrack:));
/// Another choice begins: what was told last is forgotten.
- (void)resetPick;
/// While the map moves -pickAt: is asked this often at most.
@property(class, nonatomic, readonly) NSTimeInterval pickStepSeconds;
@end

/// A part of the mark, a ring with a dot, drawn over the ones before it, as on Wear OS (wearable::PickMarkPart).
NS_SWIFT_NAME(WatchPickMarkPart)
NS_SWIFT_SENDABLE
@interface MWMWatchPickMarkPart : NSObject
/// Closed, from the point the mark tells, in points of the screen.
@property(nonatomic, readonly) CGPathRef path;
/// 0 for a filled shape.
@property(nonatomic, readonly) CGFloat width;
@property(nonatomic, readonly) uint32_t argb;
/// `hasTarget`: the mark is on something.
+ (NSArray<MWMWatchPickMarkPart *> *)partsInView:(MWMWatchView)view
                                       hasTarget:(BOOL)hasTarget NS_SWIFT_NAME(parts(in:hasTarget:));
/// Of the direction to a point: the mark on the target (wearable::GetDirectionTargetMark).
+ (NSArray<MWMWatchPickMarkPart *> *)directionTargetInView:(MWMWatchView)view NS_SWIFT_NAME(directionTarget(in:));
/// The one at the map's edge, pointing up, to be turned (wearable::GetDirectionEdgeMark).
+ (NSArray<MWMWatchPickMarkPart *> *)directionEdgeInView:(MWMWatchView)view NS_SWIFT_NAME(directionEdge(in:));
- (instancetype)init NS_UNAVAILABLE;
@end

/// The middles of what is drawn of the direction to a point, pixels of the screen (wearable::DirectionMarks).
typedef struct NS_SWIFT_NAME(WatchDirectionMarks)
{
  CGPoint target;
  CGPoint edge;
  /// Of the edge mark, degrees clockwise from the screen's top.
  double angle;
  /// Of the distance.
  CGPoint text;
  bool hasTarget;
  bool hasEdge;
  bool hasText;
} MWMWatchDirectionMarks;

@interface MWMWatchMap (PointDirection)
/// On a screen showing the map as -pointAtCoordinate: tells (wearable::GetDirectionMarks); `position` is the user's,
/// invalid while not known, `controls` as +freeAreaWithControls:, `panelWidth` the share of the width a panel at the
/// left takes, `wayName` the frame of the followed way's name, null without one. Pure.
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
    NS_SWIFT_NAME(directionMarks(to:position:textSizePx:wayName:controls:pxPerPoint:panelWidth:center:zoom:heading:centerOffsetPx:tilt:sizePx:));
/// A tap there takes the direction: a mark is within the radius (wearable::IsOnDirectionMark).
+ (BOOL)isTap:(CGPoint)tap
    onDirectionMarks:(MWMWatchDirectionMarks)marks
              radius:(double)radius NS_SWIFT_NAME(isTap(_:on:radius:));
@end

NS_ASSUME_NONNULL_END
