import SwiftUI

/// The outing's controls as small cards, the first page behind the map, one swipe on its panel away: the core's choice
/// and order (wearable::screen::GetCards), the same as on Wear OS. A lap by hand is under them when laps are on. One
/// that does nothing now is pale and keeps its place, so that nothing moves under the finger.
struct OutingCards: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  /// The ways back to choose from, asked about once.
  @State private var waysBack: [WatchBackChoice] = []

  /// Of the page: the first four fill it, a lap is reached by a scroll.
  let height: CGFloat

  private static let spacing: CGFloat = 6

  var body: some View {
    let cards = navigator.cards
    LazyVGrid(columns: [GridItem(.flexible(), spacing: Self.spacing), GridItem(.flexible())], spacing: Self.spacing) {
      ForEach(cards.prefix(4), id: \.card) { card($0) }
    }
    .sheet(isPresented: Binding(get: { !waysBack.isEmpty }, set: {
      if !$0 {
        waysBack = []
      }
    })) {
      WaysBack(choices: waysBack) { choice in
        waysBack = []
        goBack(choice)
      }
    }
    ForEach(cards.dropFirst(4), id: \.card) { card($0) }
  }

  @ViewBuilder private func card(_ item: WatchCardItem) -> some View {
    switch item.card {
    case .pause:
      tile(item, L("watch_pause"), "pause.fill", palette.pause) { navigator.setPausedByUser(true) }
    case .continue:
      tile(item, L("continue_button"), "play.fill", palette.good) { navigator.setPausedByUser(false) }
    case .mark:
      tile(item, L("watch_mark"), "mappin", palette.accent, action: app.markPlace)
    case .back:
      // Neutral: Roadster's action and danger colors are close, and Stop is the one to stand out.
      tile(item, L("watch_back"), "arrow.uturn.backward", palette.primaryText) {
        let choices = navigator.backChoices
        if choices.count > 1 {
          waysBack = choices
        } else if let choice = choices.first {
          goBack(choice)
        }
      }
    case .stop:
      StopNavigationButton { ask in
        tile(item, L("navigation_stop_button"), "xmark", palette.danger, action: ask)
      }
    case .lap:
      tile(item, L("watch_lap"), "flag.2.crossed.fill", palette.pause, action: navigator.markLap)
    @unknown default:
      EmptyView()
    }
  }

  private func goBack(_ choice: WatchBackChoice) {
    app.path.removeAll()
    navigator.goBack(choice)
  }

  /// As a metric's tile, its symbol large in place of the value.
  private func tile(_ item: WatchCardItem, _ title: String, _ image: String, _ color: Color,
                    action: @escaping () -> Void) -> some View {
    Button(action: action) {
      VStack(alignment: .leading, spacing: 2) {
        Image(systemName: image)
          .font(.system(size: 24, weight: .semibold))
          .foregroundStyle(color)
          .frame(maxHeight: .infinity)
        MarqueeText(text: title, fitScale: 0.7)
          .font(.system(size: 14, weight: .medium))
          .foregroundStyle(palette.primaryText)
      }
      .padding(.vertical, 8)
      .padding(.leading, 8)
      // A long title, as "Продолжить", has it nearly to the edge.
      .padding(.trailing, 4)
      .frame(maxWidth: .infinity, alignment: .leading)
      .frame(height: max((height - Self.spacing) / 2, 60))
      .background(palette.cardSurface, in: RoundedRectangle(cornerRadius: 14))
      .contentShape(RoundedRectangle(cornerRadius: 14))
    }
    .buttonStyle(.plain)
    .disabled(!item.isEnabled)
    .opacity(item.isEnabled ? 1 : 0.4)
    .accessibilityLabel(title)
  }
}

/// Where to go back to, one question: the last mark or the start, and when asked each time also how.
private struct WaysBack: View {
  let choices: [WatchBackChoice]
  let onPick: (WatchBackChoice) -> Void

  var body: some View {
    let tellsHow = Set(choices.map(\.mode)).count > 1
    NavigationStack {
      List(choices, id: \.self) { choice in
        Button {
          onPick(choice)
        } label: {
          VStack(alignment: .leading, spacing: 1) {
            MarqueeText(text: choice.targetName, fitScale: 0.8)
            if tellsHow {
              MarqueeText(text: choice.mode.title)
                .font(.caption2)
                .foregroundStyle(.secondary)
            }
          }
        }
      }
      .navigationTitle(L("watch_back"))
    }
  }
}

extension WatchBackChoice {
  var targetName: String {
    L(mark == 0 ? "watch_back_to_the_start" : "watch_back_to_mark")
  }
}

extension WatchBackMode {
  var title: String {
    L(self == .track ? "watch_back_same_way" : "watch_back_by_route")
  }
}
