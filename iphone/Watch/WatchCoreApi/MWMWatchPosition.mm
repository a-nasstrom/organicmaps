#import "MWMWatchPosition.h"

#include "wearable/position_mark.hpp"

@implementation MWMWatchPosition

+ (BOOL)isMovingAtSpeed:(double)speed wasMoving:(BOOL)wasMoving
{
  return wearable::IsMoving(speed, wasMoving);
}

+ (BOOL)showsWayArrowWhenMoving:(BOOL)isMoving navigating:(BOOL)isNavigating
{
  return wearable::ShowsWayArrow(isMoving, isNavigating);
}

+ (NSTimeInterval)stoppedAfterSecondsWithDistanceFilter:(double)meters
{
  return wearable::GetStoppedAfterSeconds(meters);
}

+ (double)wayCourse:(double)course routeCourse:(double)routeCourse
{
  return wearable::GetWayCourse(course, routeCourse);
}

@end
