#import "MWMWatchRouteDraft.h"

#include "wearable/route_draft.hpp"

@interface MWMWatchRoutePoints (Core)
- (wearable::RoutePoints)points;
@end

@interface MWMWatchDraftLeg (Core)
- (instancetype)initWithLeg:(wearable::RouteDraft::Leg &&)leg;
@end
