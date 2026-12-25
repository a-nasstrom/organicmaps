import SwiftUI

/// A question of the app on a screen of its own, as the system's confirmations: its words without a card, the answers
/// under one another, nothing of the map behind. Only an answer closes it: no cross, which would leave it unanswered
/// or be one more way to say the same. Where one answer and Cancel are enough, the system's confirmationDialog asks.
struct QuestionScreen<Answers: View>: View {
  @Environment(\.palette) private var palette
  var image: String?
  var color = Color.primary
  var title: String?
  var text: String?
  @ViewBuilder let answers: Answers

  /// Into the gap under the clock: the next button shows that there is more below.
  private static var raise: CGFloat { 12 }

  var body: some View {
    // Cut under the clock, where the text never scrolls (watchos-2 N4), but not above the bottom edge: the first answer
    // is whole on the smallest watch.
    ScrollView {
      VStack(spacing: 8) {
        VStack(spacing: 8) {
          if let image {
            Image(systemName: image)
              .font(.title2)
              .foregroundStyle(color)
          }
          if let title {
            Text(title)
              .font(.headline)
          }
          if let text {
            Text(text)
              .font(.footnote)
              .foregroundStyle(title == nil ? .primary : .secondary)
          }
        }
        .multilineTextAlignment(.center)
        // As wide as the answers.
        .scenePadding(.horizontal)
        answers
      }
      .padding(.top, image == nil ? -Self.raise : 0)
    }
    .mask {
      Rectangle()
        .padding(.top, -Self.raise)
        .ignoresSafeArea(edges: .bottom)
    }
    .toolbar(.hidden, for: .navigationBar)
    // Not the sheet's own background: that stays with what the sheet shows after the answer. Past the margins a sheet
    // gives to what it shows.
    .background { palette.panel.padding(-40).ignoresSafeArea() }
    .interactiveDismissDisabled()
  }
}

/// An answer of a question, as wide as the screen.
struct AnswerButton: View {
  enum Kind {
    /// The one expected: filled.
    case main
    case neutral
    /// Cannot be undone: in red on the usual dark button, a red one takes its words' contrast.
    case destructive
  }

  @Environment(\.palette) private var palette
  let title: String
  var kind = Kind.neutral
  let action: () -> Void

  var body: some View {
    Button(action: action) {
      // In the middle, as the system's: one line, a long word a little smaller.
      Text(title)
        .lineLimit(1)
        .minimumScaleFactor(0.7)
        .frame(maxWidth: .infinity)
        .foregroundStyle(kind == .main ? palette.fillText : kind == .neutral ? palette.primaryText : palette.danger)
    }
    .buttonStyle(.borderedProminent)
    .tint(kind == .main ? palette.good : palette.cardSurface)
  }
}

extension View {
  /// A row whose deletion by a swipe cannot be undone: asked once, as by the button of its page.
  func deletedBySwipe(asking question: String, answer: String = L("delete"),
                      delete: @escaping () -> Void) -> some View {
    modifier(DeletionBySwipe(question: question, answer: answer, delete: delete))
  }
}

private struct DeletionBySwipe: ViewModifier {
  let question: String
  let answer: String
  let delete: () -> Void
  @State private var isAsking = false

  func body(content: Content) -> some View {
    content
      .swipeActions { DeleteSwipeButton { isAsking = true } }
      .confirmationDialog(question, isPresented: $isAsking, titleVisibility: .visible) {
        Button(answer, role: .destructive, action: delete)
        Button(L("cancel"), role: .cancel) {}
      }
  }
}

/// Behind a row. Not of the destructive role: the list would take the row away before the answer.
struct DeleteSwipeButton: View {
  @Environment(\.palette) private var palette
  let action: () -> Void

  var body: some View {
    Button(action: action) {
      Label(L("delete"), systemImage: "trash")
    }
    .tint(palette.danger)
  }
}
