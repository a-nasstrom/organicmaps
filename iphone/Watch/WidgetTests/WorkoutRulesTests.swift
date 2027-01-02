import Foundation

/// When an outing is a workout of Health: run_widget_tests.sh.
enum WorkoutRulesTests {
  static func run(expect: (Bool, String) -> Void) {
    expect(WorkoutRules.beginsSession(isAllowed: true, isRunning: false), "allowed")
    expect(!WorkoutRules.beginsSession(isAllowed: false, isRunning: false), "not allowed")
    expect(!WorkoutRules.beginsSession(isAllowed: true, isRunning: true), "one runs")
  }
}
