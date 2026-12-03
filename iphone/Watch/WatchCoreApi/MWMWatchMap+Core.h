#import "MWMWatchMap.h"

#include "wearable/wearable_framework.hpp"

@interface MWMWatchMap (Core)

/// The core of this map, for other bridge classes. Same threading rules as the map.
@property(nonatomic, readonly) wearable::WearableFramework & framework;

@end
