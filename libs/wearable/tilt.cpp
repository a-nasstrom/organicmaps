#include "wearable/tilt.hpp"

#include "wearable/navigation_screen.hpp"

#include "base/assert.hpp"
#include "base/math.hpp"

#include <algorithm>
#include <cmath>

namespace wearable
{
namespace
{
// The least depth of a point drawn, camera distances: nearer ones are never on the screen.
double constexpr kMinDepth = 0.1;
}  // namespace

Tilt::Matrix Tilt::GetMatrix() const
{
  if (IsFlat())
    return {1, 0, 0, 0, 1, 0, 0, 0, 1};
  return {1, 0, 0, 0, std::cos(m_pitch), 0, 0, -std::sin(m_pitch) / m_distancePx, 1};
}

Tilt::Matrix Tilt::GetInverse() const
{
  if (IsFlat())
    return {1, 0, 0, 0, 1, 0, 0, 0, 1};
  return {1, 0, 0, 0, 1 / std::cos(m_pitch), 0, 0, std::tan(m_pitch) / m_distancePx, 1};
}

m2::PointD Tilt::Project(m2::PointD const & ground) const
{
  if (IsFlat())
    return ground;
  double const scale = GetScale(ground.y);
  return {ground.x * scale, ground.y * std::cos(m_pitch) * scale};
}

m2::PointD Tilt::Unproject(m2::PointD const & screen) const
{
  if (IsFlat())
    return screen;
  double const w = 1 + screen.y * std::tan(m_pitch) / m_distancePx;
  ASSERT_GREATER(w, 0, (screen));
  return {screen.x / w, screen.y / (std::cos(m_pitch) * w)};
}

double Tilt::GetScale(double groundY) const
{
  if (IsFlat())
    return 1;
  return 1 / std::max(1 - groundY * std::sin(m_pitch) / m_distancePx, kMinDepth);
}

double GetTiltDegrees(bool isOuting, bool isFollowing, bool isBicycle, double zoom, double setting)
{
  if (!isOuting || !isFollowing || zoom < kTiltMinZoom || setting == 0)
    return 0;
  if (setting < 0)
    return isBicycle ? kTiltBicycle : kTiltWalk;
  return std::clamp(setting, kTiltMin, kTiltMax);
}

double StepTilt(double shownDegrees, double targetDegrees, double seconds)
{
  double const step = kTiltDegreesPerSecond * seconds;
  return shownDegrees + std::clamp(targetDegrees - shownDegrees, -step, step);
}

Tilt MakeTilt(double degrees, double screenHeightPx)
{
  ASSERT_LESS_OR_EQUAL(degrees, kTiltMax, ());
  if (degrees <= 0)
    return {};
  return {math::DegToRad(degrees), kTiltDistance * screenHeightPx};
}

m2::PointD GetTiltedAnchor(m2::PointD const & sizePx, bool isRound, double panelWidth, bool isNavigating, bool isTurned,
                           double tiltDegrees)
{
  if (!isTurned || tiltDegrees <= 0)
    return screen::GetFollowedAnchor(sizePx, isRound, panelWidth, isNavigating);
  double const flat = isNavigating ? screen::kGuidedHeight : 0.5;
  double const height = flat + (kTiltedHeight - flat) * std::min(tiltDegrees / kTiltMin, 1.0);
  return screen::GetFollowedAnchor(sizePx, isRound, panelWidth, true /* isNavigating */, height);
}
}  // namespace wearable
