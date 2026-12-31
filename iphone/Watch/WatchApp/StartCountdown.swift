import SwiftUI
import WatchKit

/// 3, 2, 1 before an outing (wearable::start_countdown): the numbers for the screen, a tap for each, then the start,
/// with the wrist down too. As StartCountdown on Wear OS.
@MainActor
final class StartCountdown: ObservableObject {
  static let settingKey = "WatchStartCountdown"

  /// The step shown over the whole screen, nil without a countdown.
  @Published private(set) var shown: WatchCountdownStep?

  /// It began with the kind of the outing to start, or, nil, is over: the positions and the sensors.
  var onChanged: ((WatchWorkoutKind?) -> Void)?

  private var beganAt = ContinuousClock.now
  private var onStart: (() -> Void)?
  private var timer: Task<Void, Never>?

  /// Counts down to `onStart`, or calls it now when none is needed; `always`, whatever the setting.
  func run(kind: WatchWorkoutKind, isOutingRunning: Bool, always: Bool = false, onStart: @escaping () -> Void) {
    guard shown == nil else { return }
    let isOn = always || UserDefaults.standard.object(forKey: Self.settingKey) as? Bool ?? true
    guard WatchCountdownStep.isNeeded(isOn: isOn, isByUser: true, isOutingRunning: isOutingRunning) else {
      onStart()
      return
    }
    self.onStart = onStart
    beganAt = .now
    onChanged?(kind)
    step(seconds: 0)
  }

  /// The outing begins at once: a tap on the screen.
  func skip() {
    guard shown != nil else { return }
    step(seconds: .infinity)
  }

  /// No outing begins.
  func cancel() {
    guard shown != nil else { return }
    timer?.cancel()
    shown = nil
    onStart = nil
    onChanged?(nil)
  }

  private func step(seconds: Double) {
    timer?.cancel()
    let step = WatchCountdownStep(seconds: seconds, shown: shown?.number ?? 0)
    switch step.tap {
    case .light: WristTaps.play(.click)
    // Right before the first turn's.
    case .strong: WristTaps.play(.start, .turn)
    default: break
    }
    guard step.number > 0 else {
      // First the outing, which goes on with the positions and the workout session.
      onStart?()
      cancel()
      return
    }
    shown = step
    timer = Task { [weak self] in
      try? await Task.sleep(for: .seconds(step.nextSeconds))
      guard !Task.isCancelled, let self else { return }
      self.step(seconds: (ContinuousClock.now - beganAt) / .seconds(1))
    }
  }
}

/// The countdown over the whole screen, as StartCountdownScreen on Wear OS: a tap, the double tap or the Action button
/// starts the outing at once, the cross or a swipe away does not start it.
struct StartCountdownScreen: View {
  @Environment(\.palette) private var palette
  @Environment(\.accessibilityReduceMotion) private var reduceMotion
  @ObservedObject var countdown: StartCountdown
  /// Stays while the screen goes away.
  @State private var number: Int?
  @State private var share = 1.0

  private static let numberShare = 0.5
  /// Clear of the cross and the clock in the corners.
  private static let ringShare = 0.78
  private static let rimShare = 0.035
  private static let swipePoints: CGFloat = 50
  private static let numberSeconds = 0.3

  var body: some View {
    let width = WKInterfaceDevice.current().screenBounds.width
    Button(action: countdown.skip) {
      ZStack {
        palette.panel
        ring(width * Self.rimShare, share: share)
          .frame(width: width * Self.ringShare)
        if let number {
          Text(verbatim: "\(number)")
            .font(.system(size: width * Self.numberShare, weight: .heavy, design: .rounded).monospacedDigit())
            .foregroundStyle(palette.primaryText)
            .id(number)
            // The one going away too: it went under the panel at once.
            .zIndex(1)
            .transition(reduceMotion ? .opacity : .scale(scale: 0.5).combined(with: .opacity))
        }
      }
      .contentShape(Rectangle())
    }
    .buttonStyle(.plain)
    .mainAction()
    .ignoresSafeArea()
    .onChange(of: countdown.shown, initial: true) { _, step in
      guard let step else { return }
      withAnimation(.easeOut(duration: Self.numberSeconds)) {
        number = step.number
      }
      // To what the next number begins with, by its time: the ring never stands still.
      withAnimation(.linear(duration: step.nextSeconds)) {
        share = step.ringShare * Double(step.number - 1) / Double(step.number)
      }
    }
    .simultaneousGesture(DragGesture().onEnded { drag in
      if drag.translation.width > Self.swipePoints, drag.translation.width > abs(drag.translation.height) {
        countdown.cancel()
      }
    })
    .accessibilityLabel(countdown.shown.map { "\($0.number)" } ?? "")
    .accessibilityHint(L("p2p_start"))
    .accessibilityHidden(countdown.shown == nil)
    .accessibilityAddTraits(.updatesFrequently)
  }

  private func ring(_ width: CGFloat, share: Double) -> some View {
    ZStack {
      Circle()
        .strokeBorder(palette.panelEdge, lineWidth: width)
      Circle()
        .inset(by: width / 2)
        .trim(from: 0, to: share)
        .rotation(.degrees(-90))
        .stroke(palette.good, style: StrokeStyle(lineWidth: width, lineCap: .round))
    }
  }
}
