import SwiftUI

extension View {
  /// The screen's title beside the time. The system runs a long one once and then leaves it cut.
  func screenTitle(_ title: String) -> some View {
    navigationTitle { ScreenTitle(title: title) }
  }
}

/// As Marquee, by the width the words are known to take: one measured on the screen, as Marquee's, lays the bar out
/// again and again without end, and the app hangs.
private struct ScreenTitle: View {
  let title: String
  /// The font follows it.
  @Environment(\.dynamicTypeSize) private var dynamicTypeSize

  var body: some View {
    let font = UIFont.preferredFont(forTextStyle: .body)
    let width = RowTextFit.width(of: title, font: font, maxLines: 1)
    // Takes the title's place in the bar.
    Text(title)
      .font(Font(font as CTFont))
      .lineLimit(1)
      .hidden()
      .frame(minWidth: 0, idealWidth: width, maxWidth: width, alignment: .leading)
      .overlay {
        GeometryReader { box in
          RunningTitle(title: title, width: width, overflow: width - box.size.width)
            .font(Font(font as CTFont))
        }
      }
      .accessibilityElement(children: .ignore)
      .accessibilityLabel(title)
  }
}

private struct RunningTitle: View {
  let title: String
  let width: CGFloat
  let overflow: CGFloat
  @Environment(\.isLuminanceReduced) private var isLuminanceReduced
  @Environment(\.accessibilityReduceMotion) private var reduceMotion
  @Environment(\.scenePhase) private var scenePhase
  @Environment(\.layoutDirection) private var layoutDirection
  @State private var place = MarqueeRun.Place()

  var body: some View {
    let runs = overflow > 0.5 && !isLuminanceReduced && !reduceMotion && scenePhase == .active
    if reduceMotion {
      Text(title)
        .lineLimit(1)
        .minimumScaleFactor(0.5)
    } else {
      HStack(spacing: MarqueeRun.gap) {
        Text(title)
        if runs {
          Text(title)
        }
      }
      .lineLimit(1)
      .fixedSize()
      .offset(x: place.offset)
      .frame(width: width - overflow, alignment: .leading)
      .clipped()
      .mask { MarqueeRun.Edges(isLeadingCut: place.isCut, isTrailingCut: overflow > 0.5) }
      .environment(\.layoutDirection, overflow > 0.5 ? MarqueeRun.direction(of: title) : layoutDirection)
      .task(id: runs ? MarqueeRun.words(of: title) : nil) {
        place = .init()
        guard runs else { return }
        await MarqueeRun.run(by: width + MarqueeRun.gap, $place)
      }
    }
  }
}
