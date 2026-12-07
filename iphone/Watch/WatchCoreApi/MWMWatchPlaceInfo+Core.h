#import "MWMWatchPlaceInfo.h"

#include "wearable/place_info.hpp"

#include "base/string_utils.hpp"

@interface MWMWatchScheduleRow (Core)
- (instancetype)initWithRow:(wearable::ScheduleRow const &)row;
@end

@interface MWMWatchPlaceInfo (Core)
- (instancetype)initWithInfo:(wearable::PlaceInfo const &)info;
@end
