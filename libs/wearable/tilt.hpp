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
  // For points below the horizon, as all of a screen is at kTiltMax with the position at kTiltedHeight.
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
// Farther out the map is looked at from above: the overview of a double tap (screen::kDoubleTapOverviewZoom), not the
// auto zoom of a fast ride (screen::kGuidedZoomMin).
double constexpr kTiltMinZoom = 14;
// Entering and leaving the tilt.
double constexpr kTiltDegreesPerSecond = 100;
// The position's place from the top while the map is tilted and turned along the way.
double constexpr kTiltedHeight = 0.75;

// The hidden setting: the angles above, none, or this angle.
double constexpr kTiltAuto = -1;

// The angle the map goes to: only while an outing goes and the map follows the position.
double GetTiltDegrees(bool isOuting, bool isFollowing, bool isBicycle, double zoom, double setting = kTiltAuto);

// The angle shown after the seconds, on its way to the target.
double StepTilt(double shownDegrees, double targetDegrees, double seconds);

Tilt MakeTilt(double degrees, double screenHeightPx);

// Where the followed position is, as screen::GetFollowedAnchor, which it is for the flat map; tilted, it goes down with
// the angle to kTiltedHeight. Only with the map turned along the way or the look: north up the way may go down.
m2::PointD GetTiltedAnchor(m2::PointD const & sizePx, bool isRound, double panelWidth, bool isNavigating, bool isTurned,
                           double tiltDegrees);
}  // namespace wearable
