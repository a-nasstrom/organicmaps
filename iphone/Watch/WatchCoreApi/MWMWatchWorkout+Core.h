#import "MWMWatchRouter.h"

#include "wearable/workout_session.hpp"

@interface MWMWatchWorkout (Core)

/// The core's session, for other bridge classes. Main thread, as the workout.
@property(nonatomic, readonly) wearable::WorkoutSession const & session;

@end
