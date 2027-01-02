import Foundation

/// What the widgets tell in each state, when they are told anew and what each link is: run_widget_tests.sh.
@main
enum WidgetStateTests {
  private static var failures = 0

  private static func expect(_ condition: Bool, _ what: String, line: Int = #line) {
    guard !condition else { return }
    failures += 1
    print("WidgetStateTests.swift:\(line): \(what)")
  }

  private static let now = Date(timeIntervalSince1970: 1_798_000_000)
  private static let arrival = now.addingTimeInterval(40 * 60)
  private static let shown = route()

  private static func route(_ name: String = "Kreuzbergl", minutes: Double = 0, done: Double = 0.2,
                            isPaused: Bool = false) -> WidgetContent {
    let date = arrival.addingTimeInterval(minutes * 60)
    return .route(.init(name: name, arrival: date, words: ArrivalWords(date, daysAfterToday: 0), done: done,
                        isPaused: isPaused))
  }

  static func main() {
    atOnce()
    whenItIsTime()
    kept()
    timelines()
    words()
    links()
    codable()
    WorkoutRulesTests.run { expect($0, $1) }
    print(failures == 0 ? "WidgetStateTests passed" : "\(failures) failed")
    exit(failures == 0 ? 0 : 1)
  }

  private static func atOnce() {
    let ride = WidgetContent.recording(isRide: true)
    expect(shown.isDue(after: .rest, isTime: false), "a start")
    expect(WidgetContent.rest.isDue(after: shown, isTime: false), "an end")
    expect(ride.isDue(after: shown, isTime: false), "a recording after a route")
    expect(ride.isDue(after: .recording(isRide: false), isTime: false), "another kind")
    expect(route("Lendkanal").isDue(after: shown, isTime: false), "another route")
    expect(route(isPaused: true).isDue(after: shown, isTime: false), "a pause")
    expect(shown.isDue(after: route(isPaused: true), isTime: false), "the end of a pause")
    expect(!WidgetContent.rest.isDue(after: .rest, isTime: true), "the same rest")
    expect(!ride.isDue(after: ride, isTime: true), "the same recording")
  }

  private static func whenItIsTime() {
    expect(!route(minutes: 1).isDue(after: shown, isTime: true), "one minute")
    expect(route(minutes: 2).isDue(after: shown, isTime: true), "two minutes later")
    expect(route(minutes: -2).isDue(after: shown, isTime: true), "two minutes sooner")
    expect(!route(minutes: 20).isDue(after: shown, isTime: false), "not yet")
    expect(!route(minutes: 20, isPaused: true).isDue(after: route(isPaused: true), isTime: true),
           "the arrival of a pause")
    expect(!route(done: 0.24).isDue(after: shown, isTime: true), "less than a twentieth")
    expect(route(done: 0.26).isDue(after: shown, isTime: true), "a twentieth")
  }

  private static func kept() {
    let state = WidgetState(content: shown, writtenAt: now)
    func isDue(_ content: WidgetContent, after seconds: Double, isResumed: Bool = false) -> Bool {
      state.isDue(content, at: now.addingTimeInterval(seconds), isResumed: isResumed)
    }
    expect(!isDue(route(minutes: 9), after: 299), "sooner than five minutes")
    expect(isDue(route(minutes: 9), after: 300), "after five minutes")
    expect(isDue(route(minutes: 9), after: 10, isResumed: true), "after a pause by itself")
    expect(!isDue(shown, after: 599), "the same")
    expect(isDue(shown, after: 600), "renewed")
    let rest = WidgetState(content: .rest, writtenAt: now)
    expect(!rest.isDue(.rest, at: now.addingTimeInterval(9000), isResumed: false), "a rest is not renewed")
  }

  private static func timelines() {
    let state = WidgetState(content: shown, writtenAt: now)
    let later = state.timeline(from: now.addingTimeInterval(60))
    expect(later.map(\.content) == [shown, .rest], "the outing, then the rest")
    expect(later.map(\.date) == [now.addingTimeInterval(60), now.addingTimeInterval(3600)], "an hour of it")
    expect(state.timeline(from: now.addingTimeInterval(3600)).map(\.content) == [.rest], "too old")
    expect(WidgetState().timeline(from: now).map(\.content) == [.rest], "nothing written")
  }

  private static func words() {
    let vienna = TimeZone(identifier: "Europe/Vienna")!
    // A Sunday.
    let date = ISO8601DateFormatter().date(from: "2026-12-27T14:50:00Z")!
    func words(_ locale: String, days: Int = 0) -> ArrivalWords {
      ArrivalWords(date, daysAfterToday: days, locale: Locale(identifier: locale), timeZone: vienna)
    }
    expect(words("de").short == "15:50" && words("de").long == "15:50", "24 hours: \(words("de"))")
    expect(words("en_US").short == "3:50", "12 hours: \(words("en_US"))")
    expect(words("de", days: 1).short == "15:50+1", "another day: \(words("de", days: 1))")
    expect(words("en_US", days: 1).long == "Sun 3:50", "its name: \(words("en_US", days: 1))")
  }

  private static func links() {
    for link in WidgetLink.allCases {
      expect(WidgetLink(link.url) == link, "\(link)")
      expect(link.isStart(isOutingRunning: false, isCountingDown: false) == (link != .map), "at rest \(link)")
      expect(!link.isStart(isOutingRunning: true, isCountingDown: false), "in an outing \(link)")
      expect(!link.isStart(isOutingRunning: false, isCountingDown: true), "in a countdown \(link)")
    }
    for other in ["organicmaps-watch://stop", "organicmaps-watch:", "https://walk", "geo:46.6,14.3"] {
      expect(WidgetLink(URL(string: other)!) == nil, other)
    }
  }

  private static func codable() {
    for content in [WidgetContent.rest, .recording(isRide: true), shown] {
      let data = try? JSONEncoder().encode(WidgetState(content: content, writtenAt: now))
      let read = data.flatMap { try? JSONDecoder().decode(WidgetState.self, from: $0) }
      expect(read?.content == content && read?.writtenAt == now, "\(content)")
    }
  }
}
