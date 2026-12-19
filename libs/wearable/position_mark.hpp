#pragma once

namespace wearable
{
// The user's position on the watch maps (docs/WEARABLES_PLAN.md, step 19), as Google Maps shows it: always the dot,
// never a large arrow in its place, in every mode. The beam at the dot is where the watch looks, from the compass
// only; the small arrow at the dot's rim is where the user goes, from the GPS course only, while moving. Without the
// compass: the dot and that arrow; standing without it: the dot alone.
//
// Speeds are in meters per second and angles in degrees clockwise from the north, negative when not known.

// Moving from the phone's speed for a course (MyPositionController's 0.7 m/s); stopped below a slower one, so that
// the arrow does not blink at a stop or a slow step around it (our choice).
double constexpr kMovingSpeed = 0.7;
double constexpr kStoppedSpeed = 0.4;

// Whether the user moves now, for the arrow of the way and the course of the map along it.
bool IsMoving(double speed, bool wasMoving);

// Where the user goes: on the route along it, as the phone's arrow, so that the course's noise does not turn it; not
// when going across or against it (within a quarter turn). Negative without a course.
double GetWayCourse(double course, double routeCourse);
}  // namespace wearable
