import SwiftUI

/// One line that runs along when it does not fit, as the watch's Now Playing titles: still at the start for
/// a moment, then round to the start again. For names and the titles of rows, in any language, rather than wrapping
/// into several lines; what explains them is in RowText. Still in Always-On, and with Reduce Motion, cut with an
/// ellipsis then.
struct Marquee<Content: View>: View {
  /// A line too long first shrinks down to this share of its size, then runs: a title of a tile (S15).
  var fitScale: CGFloat = 1
  /// Of a line that may not run with Reduce Motion: nil, all it takes, where it is read whole.
  var stillLines: Int? = 1
  @ViewBuilder let content: Content
  @Environment(\.isLuminanceReduced) private var isLuminanceReduced
  @Environment(\.accessibilityReduceMotion) private var reduceMotion
  @State private var contentWidth: CGFloat = 0
  @State private var boxWidth: CGFloat = 0
  @State private var offset: CGFloat = 0
  @State private var runCount = 0

  var body: some View {
    let scale = contentWidth > boxWidth + 0.5 && contentWidth > 0 ? max(fitScale, boxWidth / contentWidth) : 1
    let overflows = contentWidth * scale > boxWidth + 0.5
    let runs = overflows && !isLuminanceReduced && !reduceMotion
    Group {
      if reduceMotion {
        content
          .lineLimit(stillLines)
          .minimumScaleFactor(fitScale)
          .frame(maxWidth: .infinity, alignment: .leading)
      } else {
        // A second copy follows the first: the line comes round without a jump.
        HStack(spacing: MarqueeRun.gap) {
          content
            .onGeometryChange(for: CGFloat.self) { $0.size.width } action: { contentWidth = $0 }
          if runs {
            content
              .accessibilityHidden(true)
          }
        }
        .lineLimit(1)
        .fixedSize()
        .scaleEffect(scale, anchor: .leading)
        .offset(x: offset)
        // An animation cut short by a screen over the line goes on when it is back, away from the start: not of a new view.
        .id(runCount)
        // Takes what the row leaves, however long the line.
        .frame(minWidth: 0, maxWidth: .infinity, alignment: .leading)
        .clipped()
        .mask { MarqueeRun.Edges(isLeadingCut: runs && offset != 0, isTrailingCut: overflows) }
        .onGeometryChange(for: CGFloat.self) { $0.size.width } action: { boxWidth = $0 }
      }
    }
    // Runs only on screen: the task ends when the line goes away.
    .task(id: runs ? contentWidth : -1) {
      offset = 0
      guard runs else { return }
      runCount += 1
      await MarqueeRun.run(by: (contentWidth + MarqueeRun.gap) * scale) { offset = $0 }
    }
  }
}

/// How a line runs.
@MainActor
enum MarqueeRun {
  /// Before the second copy of the line.
  static let gap: CGFloat = 24
  private static let pointsPerSecond: CGFloat = 30
  private static let pause = Duration.seconds(2)
  private static let fade: CGFloat = 8

  /// Round after round until the task is cancelled.
  static func run(by distance: CGFloat, setOffset: (CGFloat) -> Void) async {
    let seconds = distance / pointsPerSecond
    while !Task.isCancelled {
      try? await Task.sleep(for: pause)
      guard !Task.isCancelled else { break }
      withAnimation(.linear(duration: seconds)) { setOffset(-distance) }
      try? await Task.sleep(for: .seconds(seconds))
      setOffset(0)
    }
  }

  /// The mask of the line's box: fades out where the line is cut.
  struct Edges: View {
    let isLeadingCut: Bool
    let isTrailingCut: Bool

    var body: some View {
      HStack(spacing: 0) {
        LinearGradient(colors: [.clear, .black], startPoint: .leading, endPoint: .trailing)
          .frame(width: isLeadingCut ? MarqueeRun.fade : 0)
        Color.black
        LinearGradient(colors: [.black, .clear], startPoint: .leading, endPoint: .trailing)
          .frame(width: isTrailingCut ? MarqueeRun.fade : 0)
      }
    }
  }
}

/// What the app moves by itself: at once with Reduce Motion.
@MainActor
func withMotion(_ change: () -> Void) {
  if WKAccessibilityIsReduceMotionEnabled() {
    change()
  } else {
    withAnimation { change() }
  }
}

/// A text in one running line (Marquee).
struct MarqueeText: View {
  let text: String
  var fitScale: CGFloat = 1
  var stillLines: Int? = 1
  /// Said by VoiceOver in the text's place; nil for the text, its signs in words.
  var spoken: String?

  var body: some View {
    Marquee(fitScale: fitScale, stillLines: stillLines) { Text(text) }
      .told(spoken ?? text.signsInWords)
  }
}

/// A list row's icon and title, the title in one running line; what is `below` it starts under the title, not under
/// the icon.
struct MarqueeLabel: View {
  let title: String
  let systemImage: String
  let mapIcon: WatchMapIcon?
  let below: String?
  @ScaledMetric(relativeTo: .body) private var iconSize = 24.0

  /// With the map's icon in place of the image, if there is one.
  init(_ title: String, systemImage: String, mapIcon: WatchMapIcon? = nil, below: String? = nil) {
    self.title = title
    self.systemImage = systemImage
    self.mapIcon = mapIcon
    self.below = below
  }

  var body: some View {
    Label {
      VStack(alignment: .leading, spacing: 0) {
        MarqueeText(text: title)
        if let below, !below.isEmpty {
          MarqueeText(text: below)
            .font(.footnote)
            .foregroundStyle(.secondary)
        }
      }
    } icon: {
      if let mapIcon {
        MapIconView(icon: mapIcon, size: iconSize)
      } else {
        Image(systemName: systemImage)
      }
    }
    .labelStyle(.row)
  }
}

/// A list row's label: the icon in the middle of a slot of one width for every row, a wider one (a bicycle, a shelter)
/// made smaller to fit it, so that the titles of a list start on one line. The system's label keeps no such slot on
/// the watch: a wide symbol comes up to its title and out to the left.
struct RowLabelStyle: LabelStyle {
  @ScaledMetric(relativeTo: .body) private var slot = 24.0
  @State private var iconWidth: CGFloat = 0

  func makeBody(configuration: Configuration) -> some View {
    HStack(spacing: 6) {
      configuration.icon
        // As the system's label in a list.
        .imageScale(.large)
        .fixedSize()
        .onGeometryChange(for: CGFloat.self) { $0.size.width } action: { iconWidth = $0 }
        .scaleEffect(iconWidth > slot ? slot / iconWidth : 1)
        .frame(width: slot)
      configuration.title
    }
  }
}

extension LabelStyle where Self == RowLabelStyle {
  static var row: RowLabelStyle { RowLabelStyle() }
}

extension View {
  /// A list's row of buttons without a card of its own: as wide as the cards over and under it.
  func buttonsRow() -> some View {
    listRowInsets(EdgeInsets()).listRowBackground(Color.clear)
  }
}

extension Button where Label == MarqueeText {
  /// A button of a list, its title in one running line.
  init(row title: String, role: ButtonRole? = nil, action: @escaping () -> Void) {
    self.init(role: role, action: action) { MarqueeText(text: title) }
  }
}

extension Picker where Label == MarqueeText {
  /// A picker of a list, its title in one running line.
  init(row title: String, selection: Binding<SelectionValue>, @ViewBuilder content: () -> Content) {
    self.init(selection: selection, content: content) { MarqueeText(text: title) }
  }
}

extension Toggle where Label == MarqueeText {
  /// A toggle of a list, its title in one running line.
  init(row title: String, isOn: Binding<Bool>) {
    self.init(isOn: isOn) { MarqueeText(text: title) }
  }
}
