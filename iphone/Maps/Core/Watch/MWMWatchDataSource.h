#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// A map file the phone can send to the watch.
NS_SWIFT_NAME(WatchMapFile)
@interface MWMWatchMapFile : NSObject
/// The file name without extension, also the country id.
@property(nonatomic, readonly) NSString * mapId;
@property(nonatomic, readonly) NSString * name;
@property(nonatomic, readonly) NSString * path;
@property(nonatomic, readonly) int64_t sizeBytes;
@property(nonatomic, readonly) int64_t version;
@end

NS_SWIFT_NAME(WatchBookmarkCategoryInfo)
@interface MWMWatchBookmarkCategoryInfo : NSObject
@property(nonatomic, readonly) uint64_t categoryId;
@property(nonatomic, readonly) NSString * name;
@property(nonatomic, readonly) NSInteger bookmarksCount;
@property(nonatomic, readonly) NSInteger tracksCount;
@end

NS_SWIFT_NAME(WatchBookmarkInfo)
@interface MWMWatchBookmarkInfo : NSObject
@property(nonatomic, readonly) NSString * name;
@property(nonatomic, readonly) double latitude;
@property(nonatomic, readonly) double longitude;
@property(nonatomic, readonly) uint32_t argb;
@end

NS_SWIFT_NAME(WatchTrackInfo)
@interface MWMWatchTrackInfo : NSObject
@property(nonatomic, readonly) NSString * name;
@property(nonatomic, readonly) uint32_t argb;
/// Parts of the track simplified to about a meter, each as interleaved latitude and longitude 32-bit floats.
@property(nonatomic, readonly) NSArray<NSData *> * parts;
@end

/// What the phone shares with the watch, read from the core. Call it on the main thread.
NS_SWIFT_NAME(WatchDataSource)
@interface MWMWatchDataSource : NSObject

/// A route is built, wherever it starts; not while it is built or built again.
@property(class, nonatomic, readonly) BOOL hasRoute;

/// The built route, simplified to about a meter, as interleaved latitude and longitude 32-bit floats;
/// nil when there is no route.
+ (nullable NSData *)routePolyline;

/// Downloaded country maps and the World maps.
+ (NSArray<MWMWatchMapFile *> *)mapFiles;

+ (NSArray<MWMWatchBookmarkCategoryInfo *> *)bookmarkCategories;
+ (NSArray<MWMWatchBookmarkInfo *> *)bookmarksInCategory:(uint64_t)categoryId;
+ (NSArray<MWMWatchTrackInfo *> *)tracksInCategory:(uint64_t)categoryId;

/// The turn in the voice's words and the app's language, "Turn left", by the numbers of MWMRouteTurnDirection; empty
/// for a turn without words.
+ (NSString *)textOfTurn:(NSInteger)turn roundaboutExit:(NSInteger)exit NS_SWIFT_NAME(text(turn:roundaboutExit:));

@end

NS_ASSUME_NONNULL_END
