#pragma once

namespace wearable
{
// The user's position on the watch maps (docs/WEARABLES_PLAN.md, step 19), as Google Maps shows it: always the dot
// with a light blue glow, never a large arrow in its place, in every mode. The beam at the dot is where the watch
// looks, from the compass only. Navigating, a small arrow at the dot's rim is where the user goes, from the GPS course
// only, while moving: the two modes look apart at a glance (the user's choice, 2026-12-19).
//
// Speeds are in meters per second and angles in degrees clockwise from the north, negative when not known.

// Moving from the phone's speed for a course (MyPositionController's 0.7 m/s); stopped below a slower one, so that
// the arrow does not blink at a stop or a slow step around it (our choice).
double constexpr kMovingSpeed = 0.7;
double constexpr kStoppedSpeed = 0.4;

// At least this long without a new position before the user counts as stopped (our choice: a GPS falling silent).
double constexpr kMinStoppedAfterSeconds = 5;

// Whether the user moves now, for the arrow of the way and the course of the map along it.
bool IsMoving(double speed, bool wasMoving);

// Whether the small arrow of the way shows at the dot: only navigating and moving.
bool ShowsWayArrow(bool isMoving, bool isNavigating);

// Without a new position for this long the user has stopped: with a distance filter the GPS tells nothing while
// standing, and slower than kStoppedSpeed it takes longer to pass the filter.
double GetStoppedAfterSeconds(double distanceFilterMeters);

// Where the user goes: on the route along it, as the phone's arrow, so that the course's noise does not turn it; not
// when going across or against it (within a quarter turn). Negative without a course.
double GetWayCourse(double course, double routeCourse);
}  // namespace wearable
