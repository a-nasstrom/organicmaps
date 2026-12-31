import OSLog
import WatchKit

/// The taps on the wrist, one after another: one never cuts off another as important or more (the core's rule,
/// wearable::screen::GetTapDelay), it comes right after it, the most important of those that wait, the last one of
/// these.
@MainActor
enum WristTaps {
  private typealias Tap = (type: WKHapticType, rank: WatchTapRank)

  private static let logger = Logger(subsystem: "app.organicmaps.watch", category: "taps")
  private static var playing = WatchTapRank.other
  private static var playingUntil: ContinuousClock.Instant?
  private static var waiting: Tap?
  private static var waitingTask: Task<Void, Never>?

  static func play(_ type: WKHapticType, _ rank: WatchTapRank = .other) {
    let left = playingUntil.map { ContinuousClock.now.duration(to: $0) / .seconds(1) } ?? 0
    let delay = WatchPosition.tapDelay(asked: rank, playing: playing, secondsLeft: left)
    guard delay <= 0 else {
      logger.info("Tap \(type.rawValue) waits \(delay) s")
      if waiting.map({ rank.rawValue <= $0.rank.rawValue }) ?? true {
        waiting = (type, rank)
      }
      waitingTask?.cancel()
      waitingTask = Task {
        try? await Task.sleep(for: .seconds(delay))
        guard !Task.isCancelled, let next = waiting else { return }
        waiting = nil
        play(next.type, next.rank)
      }
      return
    }
    logger.info("Tap \(type.rawValue)")
    playing = rank
    playingUntil = .now + .seconds(seconds(of: type))
    WKInterfaceDevice.current().play(type)
  }

  /// A light answer to a finger on the map, left out while another tap plays.
  static func click() {
    if let playingUntil, ContinuousClock.now < playingUntil { return }
    WKInterfaceDevice.current().play(.click)
  }

  /// How long it is felt: not documented, taken with some to spare.
  private static func seconds(of type: WKHapticType) -> Double {
    switch type {
    case .click: 0.1
    case .navigationLeftTurn, .navigationRightTurn, .navigationGenericManeuver: 1
    default: 0.6
    }
  }
}
