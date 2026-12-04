#import <CoreGraphics/CoreGraphics.h>
#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// A track to draw: interleaved latitude and longitude 32-bit floats.
NS_SWIFT_NAME(WatchMapTrack)
NS_SWIFT_SENDABLE
@interface MWMWatchMapTrack : NSObject
@property(nonatomic, readonly) NSData * latLons;
@property(nonatomic, readonly) uint32_t argb;
- (instancetype)initWithLatLons:(NSData *)latLons argb:(uint32_t)argb NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;
@end

NS_SWIFT_NAME(WatchMapBookmark)
NS_SWIFT_SENDABLE
@interface MWMWatchMapBookmark : NSObject
@property(nonatomic, readonly) CLLocationCoordinate2D coordinate;
@property(nonatomic, readonly) uint32_t argb;
@property(nonatomic, readonly) NSString * name;
- (instancetype)initWithCoordinate:(CLLocationCoordinate2D)coordinate
                              argb:(uint32_t)argb
                              name:(NSString *)name NS_DESIGNATED_INITIALIZER;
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
/// Center of the registered country maps, or of the world when there are none.
@property(nonatomic, readonly) CLLocationCoordinate2D countryMapsCenter;

/// The user's position to draw, with accuracy in meters; NO hides it.
- (void)setMyPosition:(CLLocationCoordinate2D)coordinate accuracy:(double)accuracy visible:(BOOL)visible;

/// The route as interleaved latitude and longitude 32-bit floats; nil clears it.
- (void)setRouteLatLons:(nullable NSData *)latLons;
- (void)setTracks:(NSArray<MWMWatchMapTrack *> *)tracks bookmarks:(NSArray<MWMWatchMapBookmark *> *)bookmarks;

/// Hiking and cycling routes of the map data drawn over their roads.
- (void)setTrailsHiking:(BOOL)hiking cycling:(BOOL)cycling NS_SWIFT_NAME(setTrails(hiking:cycling:));
/// Terrain files kept as on the phone, in "<directory>/<version>/<id>.twm"; returns the blocks registered.
- (NSInteger)registerTerrainInDirectory:(NSString *)directory NS_SWIFT_NAME(registerTerrain(inDirectory:));
/// Forgets the blocks so that their files can be deleted.
- (void)deregisterTerrain:(NSArray<NSString *> *)blockIds NS_SWIFT_NAME(deregisterTerrain(_:));
/// Contour lines and hill shading from the terrain files, as the phone's terrain layer.
- (void)setTerrainVisible:(BOOL)visible NS_SWIFT_NAME(setTerrain(visible:));
/// The default or the outdoors style, light or dark, as the phone's map styles.
- (void)setStyleOutdoors:(BOOL)outdoors dark:(BOOL)dark NS_SWIFT_NAME(setStyle(outdoors:dark:));
/// Whether the sun is down there now, for the automatic dark style.
+ (BOOL)isNightAt:(CLLocationCoordinate2D)coordinate NS_SWIFT_NAME(isNight(at:));

/// The largest zoom showing the area between the corners on a screen of `sizePx`.
- (double)zoomToFitSouthWest:(CLLocationCoordinate2D)southWest
                   northEast:(CLLocationCoordinate2D)northEast
                      sizePx:(CGSize)sizePx NS_SWIFT_NAME(zoomToFit(southWest:northEast:sizePx:));

/// Draws a frame of `sizePx` pixels from cached tiles. Tiles that are not rendered yet are left empty
/// and counted in `pendingTiles`; render them with -renderPendingTile and draw the frame again.
- (CGImageRef)newFrameWithCenter:(CLLocationCoordinate2D)center
                            zoom:(double)zoom
                          sizePx:(CGSize)sizePx
                    pendingTiles:(NSInteger *)pendingTiles CF_RETURNS_RETAINED;
/// Renders one tile missing in the last frame. Returns NO when there is none.
- (BOOL)renderPendingTile;

/// Moves `center` by `deltaPx` screen pixels at `zoom`: dragging the map right moves the center left.
- (CLLocationCoordinate2D)centerByDragging:(CLLocationCoordinate2D)center zoom:(double)zoom deltaPx:(CGPoint)deltaPx;

@end

NS_ASSUME_NONNULL_END
