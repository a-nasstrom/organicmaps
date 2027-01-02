import Foundation

/// When an outing is a workout of Health and how the wrist is tapped without one. Without the system's types, for
/// the tests on the Mac: run_widget_tests.sh.
enum WorkoutRules {
  /// Health's session measures, and it ends the workout of another app: only for who allowed it to be saved.
  static func beginsSession(isAllowed: Bool, isRunning: Bool) -> Bool {
    isAllowed && !isRunning
  }

  enum Tap { case left, right, other }
  enum PlayedTap { case asAsked, maneuver }

  /// Outside the screen and without a workout the system plays only the three taps of a navigation: the left and the
  /// right stay, any other becomes the maneuver's.
  static func played(_ tap: Tap, isActive: Bool, hasSession: Bool) -> PlayedTap {
    isActive || hasSession || tap != .other ? .asAsked : .maneuver
  }
}
