#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>

#import "MWMWatchPosition.h"
#import "MWMWatchRouter.h"

NS_ASSUME_NONNULL_BEGIN

/// The circle, its rim and the glyph: 0xAARRGGBB; the rim's width is a share of the circle's size.
typedef struct
{
  uint32_t surface;
  uint32_t rim;
  uint32_t glyph;
  double rimWidth;
} MWMWatchMapIconColors NS_SWIFT_NAME(WatchMapIconColors);

/// An icon of the map outside of it, in a list or a notice (wearable/list_icons.hpp).
NS_SWIFT_NAME(WatchMapIcon)
NS_SWIFT_SENDABLE
@interface MWMWatchMapIcon : NSObject
/// Of the circle's size.
@property(class, nonatomic, readonly) double glyphSize;
/// White, to be colored.
@property(nonatomic, readonly) CGImageRef glyph;
- (instancetype)init NS_UNAVAILABLE;
/// None for the user's marks, the stops and the finish.
+ (nullable MWMWatchMapIcon *)iconOfAhead:(MWMWatchAheadKind)kind NS_SWIFT_NAME(of(_:));
/// Of a category of the search.
+ (nullable MWMWatchMapIcon *)iconOfCategory:(NSString *)key NS_SWIFT_NAME(of(category:));
- (MWMWatchMapIconColors)colorsInView:(MWMWatchView)view NS_SWIFT_NAME(colors(in:));
@end

NS_ASSUME_NONNULL_END
