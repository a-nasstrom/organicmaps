#import "MWMWatchMap.h"

#include "wearable/wearable_framework.hpp"

#include "indexer/feature_decl.hpp"

#include "geometry/point2d.hpp"

#include <string>

@interface MWMWatchMap (Core)

/// The core of this map, for other bridge classes. Same threading rules as the map.
@property(nonatomic, readonly) wearable::WearableFramework & framework;

@end

@interface MWMWatchPlace (Core)

/// An object of the map, for its place page, as a tap finds one; also a found one.
- (instancetype)initWithName:(std::string const &)name
                    mercator:(m2::PointD const &)mercator
                  distancePx:(CGFloat)distancePx
                   featureId:(FeatureID const &)featureId;

@end
