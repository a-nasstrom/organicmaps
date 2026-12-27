import SwiftUI

/// The plate of the one card at the bottom of the map: a capsule with room for a round button in its end, or, beside a
/// panel, a small one with the button under it. Opaque: a label of the map showed through its small second line.
struct MapCardPlate: ViewModifier {
  @Environment(\.palette) private var palette
  let isBesidePanel: Bool
  /// Of its width, from around the button alone; its place for the map is the whole one from the start.
  var share = 1.0

  /// Around the button, 5 points from its disc.
  static let height: CGFloat = 50

  func body(content: Content) -> some View {
    content
      .padding(.leading, isBesidePanel ? 10 : 16)
      .padding(.trailing, isBesidePanel ? 6 : Self.height)
      .padding(.vertical, 5)
      .frame(minHeight: isBesidePanel ? 0 : Self.height)
      .background(alignment: .trailing) {
        GeometryReader { geometry in
          let width = geometry.size.width
          RoundedRectangle(cornerRadius: isBesidePanel ? 14 : Self.height / 2)
            .fill(palette.panel)
            .frame(width: isBesidePanel ? width : Self.height + max(share, 0) * (width - Self.height))
            .frame(maxWidth: .infinity, alignment: .trailing)
        }
      }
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
  /// The title is what a route is chosen by, its length: large.
  var isNumber = false
  /// Without it the title is in the middle of the height.
  var details: Line?
  var main: Main?
}

/// Two lines of words and one round main button, in the place of the dial of a place's card; the cross is at the
/// screen's top. From one content to the next the card stays, they cross-fade. It grows out of its button and goes back
/// into it: by `share` the plate, the words once there is room for them.
struct MapCard: View, Animatable {
  @Environment(\.palette) private var palette
  @Environment(\.layoutDirection) private var layoutDirection
  let content: MapCardContent
  /// Too narrow for the button beside the words, it is under them.
  let isBesidePanel: Bool
  /// Whether Double Tap is the card's.
  let isMain: Bool
  /// How much of the card has come.
  var share: Double
  /// Nothing of it is pressed or read any more; the button goes last.
  let isLeaving: Bool
  /// A tap on the words.
  var onOpen: (() -> Void)?
  let onMain: () -> Void

  nonisolated var animatableData: Double {
    get { share }
    set { share = newValue }
  }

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
    .allowsHitTesting(!isLeaving)
    .accessibilityHidden(isLeaving)
  }

  /// Of what comes or goes in this part of the card's way.
  private func opacity(from start: Double, to end: Double) -> Double {
    min(max((share - start) / (end - start), 0), 1)
  }

  private var words: some View {
    // Not a Group: the plate is one for both, it does not fade with the words.
    ZStack {
      if let onOpen {
        Button(action: onOpen) { lines }
          .buttonStyle(.touchTarget(top: 6, leading: 10, bottom: 6))
          .accessibilityHint(L("details"))
      } else {
        lines
      }
    }
    .opacity(opacity(from: 0.5, to: 1))
    .modifier(MapCardPlate(isBesidePanel: isBesidePanel, share: share))
    .opacity(isLeaving ? opacity(from: 0, to: 0.2) : 1)
  }

  private var lines: some View {
    ZStack(alignment: .leading) {
      VStack(alignment: .leading, spacing: 0) {
        line(content.title, fitScale: 0.7)
          .font(content.isNumber ? .title3.weight(.bold) : .footnote.weight(.semibold))
        if let details = content.details {
          // Under a number other numbers, most often too long: of one size, they run.
          line(details, fitScale: content.isNumber ? 1 : 0.7)
            .font(content.isNumber ? .footnote : .caption2)
            .foregroundStyle(.secondary)
        }
      }
      .id(content)
      .transition(.opacity)
    }
    .frame(maxWidth: .infinity, alignment: .leading)
  }

  private func line(_ line: MapCardContent.Line, fitScale: CGFloat) -> some View {
    MarqueeText(text: line.text, fitScale: fitScale, spoken: line.spoken)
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
    .opacity(isLeaving ? opacity(from: 0, to: 0.2) : 1)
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
