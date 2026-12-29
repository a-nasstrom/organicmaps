#import "MWMWatchRouteDraft.h"

#include "wearable/route_draft.hpp"

@interface MWMWatchDraftLeg (Core)
- (instancetype)initWithLeg:(wearable::RouteDraft::Leg &&)leg;
@end
