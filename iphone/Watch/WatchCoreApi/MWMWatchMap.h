#import <CoreGraphics/CoreGraphics.h>
#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// The map for the watch: owns the C++ core (wearable::WearableFramework) and draws frames with
/// CoreGraphics. Not thread safe: create it and call it from one serial queue, except for the pure
/// -centerByDragging:zoom:deltaPx:, which may be called from any thread.
@interface MWMWatchMap : NSObject

@property(class, nonatomic, readonly) double minZoom;
@property(class, nonatomic, readonly) double maxZoom;

/// Loads styles and symbols from the app bundle. `scale` is the screen scale, `language` a two-letter
/// code for captions.
- (instancetype)initWithScale:(CGFloat)scale language:(NSString *)language NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

/// Registers every .mwm file in the directory; returns how many were registered.
- (NSInteger)registerMapsInDirectory:(NSString *)directory;
/// Whether any map except World and WorldCoasts is registered.
@property(nonatomic, readonly) BOOL hasCountryMaps;
/// Center of the registered country maps, or of the world when there are none.
@property(nonatomic, readonly) CLLocationCoordinate2D countryMapsCenter;

/// The user's position to draw, with accuracy in meters; NO hides it.
- (void)setMyPosition:(CLLocationCoordinate2D)coordinate accuracy:(double)accuracy visible:(BOOL)visible;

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
