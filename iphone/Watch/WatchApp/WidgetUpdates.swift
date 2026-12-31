import Combine
import WidgetKit

/// Writes for the widgets what goes on and tells the system that they have something new to show, as GlanceUpdates on
/// Wear OS.
@MainActor
final class WidgetUpdates {
  private let navigator: Navigator
  private var state = WidgetState()
  private var wasPausedByItself = false
  private var isUpdatePending = false
  private var subscription: AnyCancellable?

  init(navigator: Navigator) {
    self.navigator = navigator
    // At each launch: the outing of an app the system killed is there still.
    tell(navigator.widgetContent)
    // After any change of it, once for those that come together.
    subscription = navigator.objectWillChange.sink { [weak self] in
      guard let self, !isUpdatePending else { return }
      isUpdatePending = true
      DispatchQueue.main.async {
        self.isUpdatePending = false
        self.update()
      }
    }
  }

  private func update() {
    let isPausedByItself = navigator.pause == .byItself
    // The arrival moved on while the user stood: at once then.
    let isResumed = wasPausedByItself && !isPausedByItself
    wasPausedByItself = isPausedByItself
    let content = navigator.widgetContent
    if state.isDue(content, at: .now, isResumed: isResumed) {
      tell(content)
    }
  }

  private func tell(_ content: WidgetContent) {
    let isStart = state.content == .rest && content != .rest
    state = WidgetState(content: content, writtenAt: .now)
    state.save()
    // The third one never changes.
    for kind in [WidgetKind.map, WidgetKind.card] {
      WidgetCenter.shared.reloadTimelines(ofKind: kind)
    }
    // Asked anew only when told so: a new timeline alone does not bring the card up in the Smart Stack.
    if #available(watchOS 11.0, *) {
      WidgetCenter.shared.invalidateRelevance(ofKind: WidgetKind.card)
    }
    // The Smart Stack takes the card up a moment after an outing is told, with the "Start" it kept from before.
    if isStart {
      DispatchQueue.main.asyncAfter(deadline: .now() + 10) {
        WidgetCenter.shared.reloadTimelines(ofKind: WidgetKind.card)
      }
    }
  }
}

private extension Navigator {
  /// A workout the killed app left is none till the user continues it.
  var widgetContent: WidgetContent {
    guard let activity, recovered == nil else { return .rest }
    guard phase == .navigating else { return .recording(isRide: activity.kind == .ride) }
    let now = Date.now
    let arrival = now.addingTimeInterval(arrivalSeconds)
    let words = ArrivalWords(arrival, daysAfterToday: WatchDaylight.daysAfterToday(arrival: arrival, now: now))
    return .route(.init(name: finishName ?? "", arrival: arrival, words: words, done: details?.completion ?? 0,
                        isPaused: pause == .byUser))
  }
}
