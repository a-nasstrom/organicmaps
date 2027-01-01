import SwiftUI

/// One line that runs along when it does not fit, as the watch's Now Playing titles: still at the start for
/// a moment, then once round to the start again, where it stays: a line running on and on costs as much as a moving map.
/// It runs again when it is back in view, with other words, and after the screen was dimmed or dark. For names and the
/// titles of rows, in any language, rather than wrapping into several lines; what explains them is in RowText. Still in
/// Always-On, and with Reduce Motion, cut with an ellipsis then.
struct Marquee<Content: View>: View {
  /// A line too long first shrinks down to this share of its size, then runs: a title of a tile (S15).
  var fitScale: CGFloat = 1
  /// Of a line that may not run with Reduce Motion: nil, all it takes, where it is read whole.
  var stillLines: Int? = 1
  /// Other ones run anew (MarqueeRun.words).
  var words = ""
  /// Of a line that does not fit, which begins where it is read from (MarqueeRun.direction); nil for the screen's.
  var direction: LayoutDirection?
  @ViewBuilder let content: Content
  @Environment(\.isLuminanceReduced) private var isLuminanceReduced
  @Environment(\.scenePhase) private var scenePhase
  @Environment(\.accessibilityReduceMotion) private var reduceMotion
  @Environment(\.layoutDirection) private var layoutDirection
  @State private var contentWidth: CGFloat = 0
  @State private var boxWidth: CGFloat = 0
  @State private var place = MarqueeRun.Place()
  @State private var runCount = 0

  var body: some View {
    let scale = contentWidth > boxWidth + 0.5 && contentWidth > 0 ? max(fitScale, boxWidth / contentWidth) : 1
    let overflows = contentWidth * scale > boxWidth + 0.5
    let runs = overflows && !isLuminanceReduced && !reduceMotion && scenePhase == .active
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
        .offset(x: place.offset)
        // An animation cut short by a screen over the line goes on when it is back, away from the start: not of a new view.
        .id(runCount)
        // Takes what the row leaves, however long the line.
        .frame(minWidth: 0, maxWidth: .infinity, alignment: .leading)
        .clipped()
        .mask { MarqueeRun.Edges(isLeadingCut: place.isCut, isTrailingCut: overflows) }
        .onGeometryChange(for: CGFloat.self) { $0.size.width } action: { boxWidth = $0 }
        .environment(\.layoutDirection, overflows ? direction ?? layoutDirection : layoutDirection)
      }
    }
    // Runs only on screen: the task ends when the line goes away.
    .task(id: runs ? words : nil) {
      place = .init()
      guard runs else { return }
      runCount += 1
      await MarqueeRun.run(by: (contentWidth + MarqueeRun.gap) * scale, $place)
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
  private static let fadeSeconds = 0.2

  /// Where a line is on its round.
  struct Place {
    var offset: CGFloat = 0
    /// Its start is out of the box.
    var isCut = false
  }

  /// One round.
  static func run(by distance: CGFloat, _ place: Binding<Place>) async {
    let seconds = distance / pointsPerSecond
    // The gap is at the box's edge then: the fade goes unseen, and the line stops as it stands.
    let gapSeconds = gap / pointsPerSecond / 2
    do {
      try await Task.sleep(for: pause)
      place.wrappedValue.isCut = true
      withAnimation(.linear(duration: seconds)) { place.wrappedValue.offset = -distance }
      try await Task.sleep(for: .seconds(seconds - gapSeconds))
      place.wrappedValue.isCut = false
      // A little longer, for the last step of the animation to be drawn.
      try await Task.sleep(for: .seconds(gapSeconds + 0.1))
      place.wrappedValue.offset = 0
    } catch {
      // Cancelled: the next task puts the line back.
    }
  }

  /// What tells a text from another: a distance or a percent that only counts on does not run each time.
  static func words(of text: String) -> String {
    text.filter(\.isLetter)
  }

  /// By the first letter: a Latin name in an Arabic list is read from its beginning. Numbers alone, as coordinates,
  /// are read from the left.
  static func direction(of text: String) -> LayoutDirection {
    guard let letter = text.unicodeScalars.first(where: \.properties.isAlphabetic) else { return .leftToRight }
    // Hebrew, Arabic and their presentation forms.
    let isRightToLeft = switch letter.value {
    case 0x0590 ... 0x08FF, 0xFB1D ... 0xFDFF, 0xFE70 ... 0xFEFF: true
    default: false
    }
    return isRightToLeft ? .rightToLeft : .leftToRight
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
      .animation(.linear(duration: MarqueeRun.fadeSeconds), value: isLeadingCut)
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
    Marquee(fitScale: fitScale, stillLines: stillLines, words: MarqueeRun.words(of: text),
            direction: MarqueeRun.direction(of: text)) { Text(text) }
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
