#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>

#import "MWMWatchRouter.h"

NS_ASSUME_NONNULL_BEGIN

/// A label or an icon of the map, drawn once: an image in pixels with its center in the frame's pixels, y down.
NS_SWIFT_NAME(WatchMapLabel)
NS_SWIFT_SENDABLE
@interface MWMWatchMapLabel : NSObject
@property(nonatomic, readonly) CGImageRef image;
@property(nonatomic, readonly) CGPoint centerPx;
@property(nonatomic, readonly) CGSize sizePx;
/// Radians, of a text along a line, which lies on the map; 0 for the others, which stand upright.
@property(nonatomic, readonly) double angle;
- (instancetype)init NS_UNAVAILABLE;
@end

/// A round badge with a symbol in place of a label, or a dot with a plain center.
NS_SWIFT_NAME(WatchMapBadge)
NS_SWIFT_SENDABLE
@interface MWMWatchMapBadge : NSObject
/// The center is of the symbol's color and size; no symbol is drawn then.
@property(nonatomic, readonly) BOOL isDot;
@property(nonatomic, readonly) MWMWatchAheadKind symbol;
@property(nonatomic, readonly) CGPoint centerPx;
@property(nonatomic, readonly) CGFloat radiusPx;
@property(nonatomic, readonly) CGFloat symbolSizePx;
@property(nonatomic, readonly) uint32_t fillArgb;
@property(nonatomic, readonly) uint32_t symbolArgb;
- (instancetype)init NS_UNAVAILABLE;
@end

/// The labels placed for a frame (cpu_render::PlacedOverlays): a layer of their own over it, in the order they are
/// drawn.
NS_SWIFT_NAME(WatchMapLabels)
NS_SWIFT_SENDABLE
@interface MWMWatchMapLabels : NSObject
/// The user's marks under the map's labels.
@property(nonatomic, readonly) NSArray<MWMWatchMapLabel *> * labels;
@property(nonatomic, readonly) NSArray<MWMWatchMapBadge *> * badges;
@property(nonatomic, readonly) NSArray<MWMWatchMapLabel *> * capsules;
/// The name of the way being followed on an outing; its center is from the user's position.
@property(nonatomic, readonly, nullable) MWMWatchMapLabel * wayName;
- (instancetype)init NS_UNAVAILABLE;
@end

NS_ASSUME_NONNULL_END
