import SwiftUI

/// One line that runs along when it does not fit, as the watch's Now Playing titles: still at the start for
/// a moment, then round to the start again. Long names and labels in any language stay one line rather
/// than wrapping into several. Still in Always-On; with Reduce Motion it wraps instead.
struct Marquee<Content: View>: View {
  /// A line too long first shrinks down to this share of its size, then runs: a title of a tile (S15).
  var fitScale: CGFloat = 1
  @ViewBuilder let content: Content
  @Environment(\.isLuminanceReduced) private var isLuminanceReduced
  @Environment(\.accessibilityReduceMotion) private var reduceMotion
  @State private var contentWidth: CGFloat = 0
  @State private var boxWidth: CGFloat = 0
  @State private var offset: CGFloat = 0

  private static var gap: CGFloat { 24 }
  private static var pointsPerSecond: CGFloat { 30 }
  private static var pause: Duration { .seconds(2) }
  private static var fade: CGFloat { 8 }

  var body: some View {
    let scale = contentWidth > boxWidth + 0.5 && contentWidth > 0 ? max(fitScale, boxWidth / contentWidth) : 1
    let overflows = contentWidth * scale > boxWidth + 0.5
    let runs = overflows && !isLuminanceReduced && !reduceMotion
    Group {
      if reduceMotion {
        content
          .lineLimit(3)
          .frame(maxWidth: .infinity, alignment: .leading)
      } else {
        // A second copy follows the first: the line comes round without a jump.
        HStack(spacing: Self.gap) {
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
        // Takes what the row leaves, however long the line.
        .frame(minWidth: 0, maxWidth: .infinity, alignment: .leading)
        .clipped()
        .mask {
          HStack(spacing: 0) {
            LinearGradient(colors: [.clear, .black], startPoint: .leading, endPoint: .trailing)
              .frame(width: runs && offset != 0 ? Self.fade : 0)
            Color.black
            LinearGradient(colors: [.black, .clear], startPoint: .leading, endPoint: .trailing)
              .frame(width: overflows ? Self.fade : 0)
          }
        }
        .onGeometryChange(for: CGFloat.self) { $0.size.width } action: { boxWidth = $0 }
      }
    }
    // Runs only on screen: the task ends when the line goes away.
    .task(id: runs ? contentWidth : -1) {
      offset = 0
      guard runs else { return }
      let distance = (contentWidth + Self.gap) * scale
      let seconds = distance / Self.pointsPerSecond
      while !Task.isCancelled {
        try? await Task.sleep(for: Self.pause)
        guard !Task.isCancelled else { break }
        withAnimation(.linear(duration: seconds)) { offset = -distance }
        try? await Task.sleep(for: .seconds(seconds))
        offset = 0
      }
    }
  }
}

/// A text in one running line (Marquee).
struct MarqueeText: View {
  let text: String
  var fitScale: CGFloat = 1

  var body: some View {
    Marquee(fitScale: fitScale) { Text(text) }
      .accessibilityElement(children: .ignore)
      .accessibilityLabel(text)
  }
}

/// A list row's icon and title, the title in one running line.
struct MarqueeLabel: View {
  let title: String
  let systemImage: String

  init(_ title: String, systemImage: String) {
    self.title = title
    self.systemImage = systemImage
  }

  var body: some View {
    Label {
      MarqueeText(text: title)
    } icon: {
      Image(systemName: systemImage)
    }
  }
}

/// Toggles with their titles in one running line, set for the whole app.
struct MarqueeToggleStyle: ToggleStyle {
  func makeBody(configuration: Configuration) -> some View {
    Toggle(isOn: configuration.$isOn) {
      Marquee { configuration.label }
    }
    .toggleStyle(.switch)
  }
}

extension Button where Label == MarqueeText {
  /// A button of a list with its title in one running line.
  init(marquee title: String, role: ButtonRole? = nil, action: @escaping () -> Void) {
    self.init(role: role, action: action) { MarqueeText(text: title) }
  }
}

extension Picker where Label == MarqueeText {
  /// A picker of a list with its title in one running line.
  init(marquee title: String, selection: Binding<SelectionValue>, @ViewBuilder content: () -> Content) {
    self.init(selection: selection, content: content) { MarqueeText(text: title) }
  }
}
