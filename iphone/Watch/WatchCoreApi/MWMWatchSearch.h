#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>

@class MWMWatchMap;
@class MWMWatchPlace;

NS_ASSUME_NONNULL_BEGIN

/// A row of the search results, as the phone's.
NS_SWIFT_NAME(WatchFoundPlace)
NS_SWIFT_SENDABLE
@interface MWMWatchFoundPlace : NSObject
@property(nonatomic, readonly) NSString * name;
/// Localized, as "Cafe"; empty for typed coordinates.
@property(nonatomic, readonly) NSString * type;
@property(nonatomic, readonly) NSString * address;
/// Closed now by its opening hours; NO when open or unknown.
@property(nonatomic, readonly) BOOL isClosed;
@property(nonatomic, readonly) CLLocationCoordinate2D coordinate;
/// The object of the map, for its place page; nil for typed coordinates.
@property(nonatomic, readonly, nullable) MWMWatchPlace * place;
- (instancetype)init NS_UNAVAILABLE;
@end

/// Search over the maps on the watch, as the phone's search: by a name, an address, coordinates or a
/// category. Use from the main thread; results come on it.
NS_SWIFT_NAME(WatchSearch)
@interface MWMWatchSearch : NSObject

/// Keys of the phone's categories in its order; their translations are the category queries.
@property(class, nonatomic, readonly) NSArray<NSString *> * categoryKeys;

/// `languageTag` is BCP 47, as "zh-Hant-TW": the script tells the Chinese one.
- (instancetype)initWithMap:(MWMWatchMap *)map languageTag:(NSString *)languageTag;
- (instancetype)init NS_UNAVAILABLE;

/// After maps are added or deleted.
- (void)mapsChanged;

/// Cancels the previous search. `completion` gets all the results found so far, the last time with
/// `finished`. A category is searched as on the phone: its translated name and a space, with `isCategory`.
- (void)search:(NSString *)query
    isCategory:(BOOL)isCategory
        center:(CLLocationCoordinate2D)center
      position:(CLLocation * _Nullable)position
    completion:(void (^)(NSArray<MWMWatchFoundPlace *> * results, BOOL finished))completion
    NS_SWIFT_NAME(search(_:isCategory:center:position:completion:));

- (void)cancel;

@end

NS_ASSUME_NONNULL_END
