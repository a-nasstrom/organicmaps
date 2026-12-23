#import "MWMWatchRouter.h"

#include "wearable/workout_session.hpp"

#include <optional>

@interface MWMWatchWorkout (Core)

/// The core's session, for other bridge classes. Main thread, as the workout.
@property(nonatomic, readonly) wearable::WorkoutSession const & session;

/// WorkoutSession::OnMarkTold now.
- (std::optional<double>)onMarkTold:(bool)isTold;

@end
