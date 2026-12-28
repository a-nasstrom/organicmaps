import SwiftUI

/// The card of a stop passed by, in the place of MapCard: the stop's mark as on the map and how far it is, on a dark
/// plate, and one wide button with the word. In one capsule where all of it has room, otherwise the plate over the
/// button. By `share` it grows out of the button's end, as MapCard out of its round one.
struct SkipStopCard: View, Animatable {
  @Environment(\.palette) private var palette
  /// Its title is the stop's letter, the label of its button what a screen reader says for the short word.
  let content: MapCardContent
  let isBesidePanel: Bool
  /// Whether Double Tap is the card's.
  let isMain: Bool
  /// How much of the card has come.
  var share: Double
  /// Nothing of it is pressed or read any more.
  let isLeaving: Bool
  let onSkip: () -> Void

  /// As large as the user reads.
  @ScaledMetric(relativeTo: .footnote) private var wordSize = 12.0

  nonisolated var animatableData: Double {
    get { share }
    set { share = newValue }
  }

  var body: some View {
    Group {
      if isBesidePanel {
        // Nearer to the panel and to the screen's side than a plate: the word needs it on the smallest watch.
        storeys
          .padding(.horizontal, -3)
      } else {
        ViewThatFits(in: .horizontal) {
          capsule(aroundWord: 10)
          capsule(aroundWord: 6)
          storeys
        }
      }
    }
    .opacity(isLeaving ? min(max(share / 0.2, 0), 1) : 1)
    .allowsHitTesting(!isLeaving)
    .accessibilityHidden(isLeaving)
    // Once: the distance changes with each position.
    .onChange(of: content.title, initial: true) {
      AccessibilityNotification.Announcement("\(skipLabel), \(content.details?.spoken ?? "")").post()
    }
  }

  private func capsule(aroundWord margin: CGFloat) -> some View {
    HStack(spacing: 3) {
      place
        .frame(maxWidth: .infinity)
      button(aroundWord: margin)
        .fixedSize(horizontal: true, vertical: false)
    }
    .padding(.leading, 6)
    .padding(.trailing, 4)
    .frame(height: MapCardPlate.height)
    .background(palette.panel, in: Capsule())
    // The map does not get what is touched beside the button.
    .contentShape(Capsule())
    .mask { grown }
  }

  private var storeys: some View {
    VStack(spacing: 0) {
      place
        .padding(.leading, 6)
        .padding(.trailing, 10)
        .frame(height: 30)
        .background(palette.panel, in: Capsule())
        .contentShape(Capsule())
        .offset(y: (1 - share) * 30)
      button(aroundWord: 6)
        .mask { grown }
    }
  }

  /// What has come of a part, from its end on.
  private var grown: some View {
    GeometryReader { geometry in
      let height = geometry.size.height
      Capsule()
        .frame(width: height + max(share, 0) * (geometry.size.width - height))
        .frame(maxWidth: .infinity, alignment: .trailing)
    }
  }

  private var place: some View {
    HStack(spacing: 4) {
      Text(content.title.text)
        .font(.system(size: 11, weight: .bold))
        .foregroundStyle(.white)
        .frame(width: 17, height: 17)
        .background(Color(argb: Navigator.stopArgb), in: Circle())
      Text(content.details?.text ?? "")
        .font(.system(size: wordSize, weight: .semibold).monospacedDigit())
        .foregroundStyle(palette.primaryText)
    }
    .lineLimit(1)
    .fixedSize()
    .told([content.title.spoken, content.details?.spoken].compactMap(\.self).joined(separator: ", "))
    .opacity(min(max((share - 0.5) / 0.5, 0), 1))
  }

  private func button(aroundWord margin: CGFloat) -> some View {
    Button(action: onSkip) {
      let word = L("watch_skip")
      ViewThatFits(in: .horizontal) {
        Text(word).fixedSize()
        MarqueeText(text: word)
      }
      .font(.system(size: wordSize, weight: .semibold))
      .foregroundStyle(.white)
      .padding(.horizontal, margin)
      .frame(maxWidth: .infinity)
    }
    .buttonStyle(CapsuleButtonStyle(tint: palette.action))
    .accessibilityLabel(skipLabel)
    .mainAction(isMain)
  }

  private var skipLabel: String {
    if case .goOn(_, let label) = content.main { label } else { "" }
  }
}

/// As RoundButtonStyle, as wide as its place; the target is a finger's, the capsule in it lower.
private struct CapsuleButtonStyle: ButtonStyle {
  let tint: Color

  func makeBody(configuration: Configuration) -> some View {
    let label = configuration.label
      .frame(height: 42)
    Group {
      if #available(watchOS 26.0, *) {
        label.glassEffect(.regular.tint(tint).interactive(), in: .capsule)
      } else {
        label
          .background(tint, in: Capsule())
          .opacity(configuration.isPressed ? 0.6 : 1)
      }
    }
    .frame(height: 44)
    .contentShape(Rectangle())
  }
}
