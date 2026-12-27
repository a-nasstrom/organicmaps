import SwiftUI

/// The plate of the one card at the bottom of the map: a capsule with room for a round button in its end, or, beside a
/// panel, a small one with the button under it. Opaque: a label of the map showed through its small second line.
struct MapCardPlate: ViewModifier {
  @Environment(\.palette) private var palette
  let isBesidePanel: Bool

  /// Around the button, 5 points from its disc.
  static let height: CGFloat = 50

  func body(content: Content) -> some View {
    content
      .padding(.leading, isBesidePanel ? 10 : 16)
      .padding(.trailing, isBesidePanel ? 6 : Self.height)
      .padding(.vertical, 5)
      .frame(minHeight: isBesidePanel ? 0 : Self.height)
      .background(palette.panel, in: RoundedRectangle(cornerRadius: isBesidePanel ? 14 : Self.height / 2))
  }
}

/// What a card tells and its one button: blue goes on, green starts, a wait shows the system's spinner in its place.
struct MapCardContent: Hashable {
  struct Line: Hashable {
    let text: String
    /// Said by VoiceOver in its place.
    var spoken: String?
  }

  enum Main: Hashable {
    case wait
    case goOn(systemImage: String, label: String)
    case start(systemImage: String)
  }

  let title: Line
  /// Without it the title is in the middle of the height.
  var details: Line?
  var main: Main?
}

/// Two lines of words and one round main button, in the place of the dial of a place's card; the cross is at the
/// screen's top. From one content to the next the card stays, they cross-fade.
struct MapCard: View {
  @Environment(\.palette) private var palette
  @Environment(\.accessibilityReduceMotion) private var reduceMotion
  @Environment(\.layoutDirection) private var layoutDirection
  let content: MapCardContent
  /// Too narrow for the button beside the words, it is under them.
  let isBesidePanel: Bool
  /// Whether Double Tap is the card's.
  let isMain: Bool
  /// A tap on the words.
  var onOpen: (() -> Void)?
  let onMain: () -> Void

  var body: some View {
    Group {
      if isBesidePanel {
        VStack(alignment: .trailing, spacing: 0) {
          words.environment(\.layoutDirection, layoutDirection)
          button
        }
        // On the map's side: the panel is at the left in every language.
        .environment(\.layoutDirection, .leftToRight)
      } else {
        words.overlay(alignment: .trailing) { button }
      }
    }
    .animation(reduceMotion ? nil : .easeInOut(duration: 0.2), value: content)
  }

  private var words: some View {
    Group {
      if let onOpen {
        Button(action: onOpen) { lines }
          .buttonStyle(.touchTarget(top: 6, leading: 10, bottom: 6))
          .accessibilityHint(L("details"))
      } else {
        lines
      }
    }
    .modifier(MapCardPlate(isBesidePanel: isBesidePanel))
  }

  private var lines: some View {
    ZStack(alignment: .leading) {
      VStack(alignment: .leading, spacing: 0) {
        line(content.title)
          .font(.footnote.weight(.semibold))
        if let details = content.details {
          line(details)
            .font(.caption2)
            .foregroundStyle(.secondary)
        }
      }
      .id(content)
      .transition(.opacity)
    }
    .frame(maxWidth: .infinity, alignment: .leading)
  }

  private func line(_ line: MapCardContent.Line) -> some View {
    MarqueeText(text: line.text, fitScale: 0.7, spoken: line.spoken)
  }

  private var button: some View {
    ZStack {
      if let main = content.main {
        face(main)
          .id(main)
          .transition(.opacity)
      }
    }
    .frame(width: MapCardPlate.height, height: MapCardPlate.height)
  }

  @ViewBuilder private func face(_ main: MapCardContent.Main) -> some View {
    switch main {
    case .wait:
      ProgressView()
        .frame(width: 40, height: 40)
        .background(palette.primaryText.opacity(0.15), in: Circle())
        // Under the words it is over the map itself.
        .background(palette.panel, in: Circle())
        // The words tell it.
        .accessibilityHidden(true)
    case .goOn(let systemImage, let label):
      button(systemImage, label: label, tint: palette.action)
    case .start(let systemImage):
      button(systemImage, label: L("p2p_start"), tint: palette.goodSurface)
    }
  }

  private func button(_ systemImage: String, label: String, tint: Color) -> some View {
    Button(action: onMain) {
      Image(systemName: systemImage)
        .font(.system(size: 18, weight: .bold))
        .foregroundStyle(.white)
    }
    .buttonStyle(RoundButtonStyle(tint: tint))
    .accessibilityLabel(label)
    .mainAction(isMain)
  }
}
