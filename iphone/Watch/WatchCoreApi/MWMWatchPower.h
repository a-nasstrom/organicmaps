#import <Foundation/Foundation.h>
#include <stdbool.h>

NS_ASSUME_NONNULL_BEGIN

/// How warm the watch is, as ProcessInfo.ThermalState.
typedef NS_ENUM(NSInteger, MWMWatchThermal) {
  MWMWatchThermalNominal,
  MWMWatchThermalFair,
  MWMWatchThermalSerious,
  MWMWatchThermalCritical,
} NS_SWIFT_NAME(WatchThermal);

typedef NS_ENUM(NSInteger, MWMWatchLocationAccuracy) {
  MWMWatchLocationAccuracyOff,
  /// Hundreds of meters, to see the user leave a rest.
  MWMWatchLocationAccuracyCoarse,
  /// Ten meters, for the map looked at.
  MWMWatchLocationAccuracyBrowse,
  /// The best, for guidance and a recorded way.
  MWMWatchLocationAccuracyPrecise,
} NS_SWIFT_NAME(WatchLocationAccuracy);

/// The user's choice of the positions' accuracy for navigation and recording (wearable::GpsMode).
typedef NS_ENUM(NSInteger, MWMWatchGpsMode) {
  MWMWatchGpsModeAuto,
  MWMWatchGpsModeMaximum,
  MWMWatchGpsModeSaving,
} NS_SWIFT_NAME(WatchGpsMode);

/// What the app does now (wearable::PowerState).
typedef struct NS_SWIFT_NAME(WatchPowerState)
{
  bool isVisible;
  bool isAlwaysOn;
  bool isMapShown;
  bool isMapCovered;
  bool isActive;
  bool isStationary;
  bool isLowPower;
  MWMWatchThermal thermal;
  MWMWatchGpsMode gpsMode;
} MWMWatchPowerState;

/// The sensors and the drawing for a state (wearable::PowerPlan).
typedef struct NS_SWIFT_NAME(WatchPowerPlan)
{
  MWMWatchLocationAccuracy location;
  double distanceFilterMeters;
  bool backgroundLocation;
  bool compass;
  double headingFilterDegrees;
  bool drawsMap;
  double minFrameIntervalSeconds;
  /// Each position's accuracy for the circle, by a request of its own without the filter.
  bool followsAccuracy;
  /// The map is behind a dialog: its last frame stays, the glides and the compass wait, the last look is kept.
  bool mapRests;
} MWMWatchPowerPlan;

/// What the sensors and the drawing may cost, as in libs/wearable/power_policy.hpp; with whether the user
/// rests, from the motion and the positions. Use from one thread.
NS_SWIFT_NAME(WatchPower)
@interface MWMWatchPower : NSObject

+ (MWMWatchPowerPlan)planForState:(MWMWatchPowerState)state NS_SWIFT_NAME(plan(for:));

/// Whether the user stays at one place now.
@property(nonatomic, readonly) BOOL isStationary;
/// The motion coprocessor's activity; times in seconds of any monotonic clock.
- (void)motionIsStill:(BOOL)isStill time:(NSTimeInterval)time NS_SWIFT_NAME(motion(isStill:time:));
- (void)positionAtLatitude:(double)latitude
                 longitude:(double)longitude
                  accuracy:(double)accuracy
                      time:(NSTimeInterval)time NS_SWIFT_NAME(position(latitude:longitude:accuracy:time:));
- (void)tick:(NSTimeInterval)time;
- (void)reset;

@end

NS_ASSUME_NONNULL_END
