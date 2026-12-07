#import <CoreLocation/CoreLocation.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, MWMWatchOpeningState) {
  MWMWatchOpeningStateUnknown,
  MWMWatchOpeningStateOpen,
  MWMWatchOpeningStateClosed,
  /// Open 24/7.
  MWMWatchOpeningStateAllDay,
} NS_SWIFT_NAME(WatchOpeningState);

/// A day, or the following days with the same hours, of the week of the opening hours.
NS_SWIFT_NAME(WatchScheduleRow)
NS_SWIFT_SENDABLE
@interface MWMWatchScheduleRow : NSObject
/// 1 = Sunday … 7 = Saturday, as in NSCalendar.
@property(nonatomic, readonly) NSInteger firstWeekday;
@property(nonatomic, readonly) NSInteger lastWeekday;
@property(nonatomic, readonly) BOOL allDay;
/// Minutes from midnight of the open shifts around the breaks, as start and end pairs; none when closed.
@property(nonatomic, readonly) NSArray<NSNumber *> * shiftMinutes;
- (instancetype)init NS_UNAVAILABLE;
@end

/// What the phone's place page tells about a map object, without editing and without the address.
NS_SWIFT_NAME(WatchPlaceInfo)
NS_SWIFT_SENDABLE
@interface MWMWatchPlaceInfo : NSObject
/// The name; the type for an object without one.
@property(nonatomic, readonly) NSString * title;
/// The name in another language.
@property(nonatomic, readonly) NSString * secondaryTitle;
/// Localized types separated by " • ", without the one in the title.
@property(nonatomic, readonly) NSString * types;
@property(nonatomic, readonly) NSString * cuisines;
/// As in OpenStreetMap.
@property(nonatomic, readonly) NSString * openingHours;
@property(nonatomic, readonly) NSArray<NSString *> * phones;
@property(nonatomic, readonly) NSString * operatorName;
@property(nonatomic, readonly) NSString * level;
@property(nonatomic, readonly) NSString * wheelchair;
/// Internet access: nil when not known.
@property(nonatomic, readonly, nullable) NSNumber * hasInternet;
@property(nonatomic, readonly) BOOL hasAtm;
/// Meters, nil when not known.
@property(nonatomic, readonly, nullable) NSNumber * elevation;
@property(nonatomic, readonly) NSString * placeDescription;
/// HTML of the beginning of its Wikipedia article.
@property(nonatomic, readonly) NSString * wikiDescription;
- (instancetype)init NS_UNAVAILABLE;

/// Open or closed at the date, and when that changes: nil when not known.
+ (MWMWatchOpeningState)openingStateOf:(NSString *)openingHours
                                    at:(NSDate *)date
                            nextChange:(NSDate * _Nullable * _Nullable)nextChange
    NS_SWIFT_NAME(openingState(of:at:nextChange:));
/// The point as the phone's place page shows it, in the formats a tap cycles through.
+ (NSArray<NSString *> *)coordinateFormatsOf:(CLLocationCoordinate2D)coordinate NS_SWIFT_NAME(coordinateFormats(of:));
/// The week from today (1 = Sunday … 7 = Saturday); empty when open 24/7, nil when it cannot be listed.
+ (nullable NSArray<MWMWatchScheduleRow *> *)weekScheduleOf:(NSString *)openingHours
                                                      today:(NSInteger)today NS_SWIFT_NAME(weekSchedule(of:today:));
@end

NS_ASSUME_NONNULL_END
