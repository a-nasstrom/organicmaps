#pragma once

#include "geometry/point2d.hpp"

#include <optional>
#include <string>

namespace wearable
{
// How warm the watch is, as the system tells it (ProcessInfo.ThermalState on watchOS).
enum class Thermal
{
  Nominal,
  Fair,
  Serious,
  Critical,
};

// The user's choice of the positions' accuracy for navigation and track recording.
enum class GpsMode
{
  // As the policy decides: precise while moving, paused on a rest, fewer positions to save the battery.
  Auto,
  // Every precise position, also on a rest and when saving: the most exact way, the most battery.
  Maximum,
  // Ten meters and fewer positions while moving, for long hikes (our choice: Apple's guide asks for no
  // more accuracy than needed, and a way on foot keeps its shape at this).
  Saving,
};

// What the app is doing now, which decides what the sensors and the drawing may cost.
struct PowerState
{
  // The app is frontmost with the screen bright.
  bool m_isVisible = true;
  // The wrist is down and the screen dimmed with the app still shown (Always On).
  bool m_isAlwaysOn = false;
  // The map is on screen, not a list over it.
  bool m_isMapShown = true;
  // A dialog is over the whole of the screen, the map or a list.
  bool m_isMapCovered = false;
  // Navigation or a track recording runs: it needs every position, also with the screen off.
  bool m_isActive = false;
  // The user has not moved for a while (StationaryDetector).
  bool m_isStationary = false;
  // The system's Low Power Mode.
  bool m_isLowPower = false;
  Thermal m_thermal = Thermal::Nominal;
  GpsMode m_gpsMode = GpsMode::Auto;
};

// What the positions are for, from the cheapest.
enum class LocationAccuracy
{
  Off,
  // Hundreds of meters: enough to see that the user moves again, may go without the GPS.
  Coarse,
  // Some ten meters: the position on a map looked at.
  Browse,
  // The best the watch has: guidance and a recorded way.
  Precise,
};

// The sensors and the drawing for a PowerState. Apple's energy guide asks to stop the location when it is
// not needed and to ask for no more accuracy and no more updates than used; the compass is needed only on
// the map in front of the user; with the wrist down the screen is updated about once a second at most.
struct PowerPlan
{
  LocationAccuracy m_location = LocationAccuracy::Off;
  // Meters between positions; 0 for each one.
  double m_distanceFilterMeters = 0;
  // Each position's accuracy for the circle at the user's position, by a request of its own without the filter:
  // standing, the filter keeps the better positions back, and the first one's circle would stay. Nothing else takes
  // these positions: what is recorded and the guidance go by the filter. Only while the map is seen.
  bool m_followsAccuracy = false;
  // Positions keep coming with the app in the background.
  bool m_backgroundLocation = false;
  bool m_compass = false;
  // Degrees of a turn before the compass reports it.
  double m_headingFilterDegrees = 0;
  // The map is drawn at all: only on a bright screen. With the wrist down (Always On) the glance is for the
  // next turn and the workout's metrics, not for a map that would only spend the battery.
  bool m_drawsMap = false;
  // The map is behind a dialog, to be seen again at once: its last frame stays, no glides and no compass meanwhile. The
  // last look is kept until the compass tells the new one, or the user's arrow would be a dot in between.
  bool m_mapRests = false;
  // Seconds between frames at least; 0 for as fast as they are drawn.
  double m_minFrameIntervalSeconds = 0;

  bool operator==(PowerPlan const &) const = default;
};

PowerPlan GetPowerPlan(PowerState const & state);

// Tells whether the user stays at one place, as on a rest during a hike, so that the precise positions
// may pause. The motion coprocessor tells it first and cheaply; the positions confirm it and tell when the
// user leaves. Without the motion data the user is never stationary: coarse positions alone would stop
// the guidance for the first tens of meters after each stop.
class StationaryDetector
{
public:
  // The motion coprocessor's activity: still, or walking, running, cycling, driving.
  void OnMotion(bool isStill, double timeSeconds);
  // A position in mercator with its accuracy in meters.
  void OnPosition(m2::PointD const & point, double accuracyMeters, double timeSeconds);
  // Positions stop coming to a user standing still: the time goes on without them.
  void Tick(double timeSeconds);
  bool IsStationary() const { return m_isStationary; }
  void Reset();

  // Still for this long before the positions pause.
  static double constexpr kStillSeconds = 60;
  // The positions stay this close to where the user stopped, or their accuracy if worse.
  static double constexpr kStillRadiusMeters = 20;
  // Farther than this from where the user stopped is moving again, whatever the motion says.
  static double constexpr kLeaveRadiusMeters = 50;

private:
  void Update(double timeSeconds);

  std::optional<bool> m_isStill;
  double m_stillSince = 0;
  std::optional<m2::PointD> m_anchor;
  double m_anchorSince = 0;
  bool m_isStationary = false;
};

std::string DebugPrint(GpsMode mode);
std::string DebugPrint(LocationAccuracy accuracy);
std::string DebugPrint(PowerPlan const & plan);
}  // namespace wearable
