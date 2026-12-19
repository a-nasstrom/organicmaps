#import "MWMWatchPosition.h"

#include "wearable/position_mark.hpp"

@implementation MWMWatchPosition

+ (BOOL)isMovingAtSpeed:(double)speed wasMoving:(BOOL)wasMoving
{
  return wearable::IsMoving(speed, wasMoving);
}

+ (double)wayCourse:(double)course routeCourse:(double)routeCourse
{
  return wearable::GetWayCourse(course, routeCourse);
}

@end
