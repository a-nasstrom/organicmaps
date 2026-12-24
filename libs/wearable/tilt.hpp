#pragma once

#include "geometry/point2d.hpp"

#include <array>

namespace wearable
{
// The map leaned back around the level line through the followed position, as a plane before a camera: what is ahead is
// farther and smaller, the scale at the position stays 1 (docs/wearables_research/map_tilt.md). One 3x3 matrix, the
// same on both watches: they draw the ready flat frame through it, and what stands upright goes to its projected place.
// The points are pixels from the position's place on the screen, x to the right and y down; on the ground they are
// those of the flat map, turned to its heading.
struct Tilt
{
  // Row by row, for a column (x, y, 1).
  using Matrix = std::array<double, 9>;

  // Radians from looking straight down; 0 is the flat map.
  double m_pitch = 0;
  // From the camera to the position.
  double m_distancePx = 0;

  bool IsFlat() const { return m_pitch == 0; }

  Matrix GetMatrix() const;
  Matrix GetInverse() const;

  // A ground point beside or behind the camera goes far below the screen.
  m2::PointD Project(m2::PointD const & ground) const;
  // For points below the horizon, as all of a screen is at kTiltMax with the position at screen::kAheadHeight.
  m2::PointD Unproject(m2::PointD const & screen) const;
  // Of the map on the screen at this ground y.
  double GetScale(double groundY) const;

  bool operator==(Tilt const &) const = default;
};

// The angles, degrees, and the camera's distance, screen heights (the study's numbers).
double constexpr kTiltWalk = 25;
double constexpr kTiltBicycle = 30;
double constexpr kTiltDistance = 1;
// What the hidden setting for trials takes.
double constexpr kTiltMin = 20;
double constexpr kTiltMax = 35;
// The nearer, the more the map leans: all of the angle from the first zoom on, where a walk and a ride go, then evenly
// less with each level farther out, down to none at the second one (the owner's rule of 2026-12-24, the zooms our
// choice). On foot: 25 degrees at 16, 19 at 15, 12.5 at 14 (a fast ride's screen::kGuidedZoomMin, by bicycle 15), 6 at
// 13 (the double tap's overview). Farther out 5 km and more are on the screen,
// a map to look at from above.
double constexpr kTiltFullZoom = 16;
double constexpr kTiltFlatZoom = 12;
// Entering and leaving the tilt.
double constexpr kTiltDegreesPerSecond = 100;

// The hidden setting: the angles above, none, or this angle.
double constexpr kTiltAuto = -1;

// The angle the map goes to: on an outing (a navigation or a recording) always, however it is turned and also moved
// away from the position; without one the map is flat.
double GetTiltDegrees(bool isOuting, bool isBicycle, double zoom, double setting = kTiltAuto);

// The angle shown after the seconds, on its way to the target.
double StepTilt(double shownDegrees, double targetDegrees, double seconds);

Tilt MakeTilt(double degrees, double screenHeightPx);
}  // namespace wearable
