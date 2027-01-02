import Foundation

/// When an outing is a workout of Health and how the wrist is tapped without one: run_widget_tests.sh.
enum WorkoutRulesTests {
  static func run(expect: (Bool, String) -> Void) {
    expect(WorkoutRules.beginsSession(isAllowed: true, isRunning: false), "allowed")
    expect(!WorkoutRules.beginsSession(isAllowed: false, isRunning: false), "not allowed")
    expect(!WorkoutRules.beginsSession(isAllowed: true, isRunning: true), "one runs")
    for tap in [WorkoutRules.Tap.left, .right, .other] {
      for (isActive, hasSession) in [(true, false), (false, true), (true, true)] {
        expect(WorkoutRules.played(tap, isActive: isActive, hasSession: hasSession) == .asAsked,
               "\(tap), active \(isActive), session \(hasSession)")
      }
    }
    expect(WorkoutRules.played(.left, isActive: false, hasSession: false) == .asAsked, "left, no session")
    expect(WorkoutRules.played(.right, isActive: false, hasSession: false) == .asAsked, "right, no session")
    expect(WorkoutRules.played(.other, isActive: false, hasSession: false) == .maneuver, "another, no session")
  }
}
