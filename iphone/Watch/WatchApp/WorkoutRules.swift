import Foundation

/// When an outing is a workout of Health. Without the system's types, for the tests on the Mac: run_widget_tests.sh.
enum WorkoutRules {
  /// Health's session measures, and it ends the workout of another app: only for who allowed it to be saved.
  static func beginsSession(isAllowed: Bool, isRunning: Bool) -> Bool {
    isAllowed && !isRunning
  }
}
