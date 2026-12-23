import SwiftUI

/// The next turn, as at the top of the phone's navigation screen: its direction, the distance to it, the
/// street after it and the turn after it when that one follows soon.
struct TurnPanel: View {
  @Environment(\.palette) private var palette
  let details: WatchNavigationDetails

  /// One thin row, so that the map stays seen on the smallest watch: the turn, its distance, the street running
  /// in the rest of the line, the turn after it small at the end.
  var body: some View {
    HStack(spacing: 6) {
      Image(systemName: details.turn.systemImage)
        .font(.system(size: 17, weight: .semibold))
        .overlay(alignment: .bottomTrailing) {
          if let exit = details.roundaboutExit {
            Text("\(exit)")
              .font(.system(size: 9, weight: .bold))
              .offset(x: 4, y: 4)
          }
        }
        .frame(minWidth: 20)
      if let distance = details.distanceToTurn {
        Text(distance.formatted)
          .font(.system(size: 16, weight: .semibold, design: .rounded).monospacedDigit())
          .lineLimit(1)
          .fixedSize()
      }
      if let street = details.nextStreet {
        MarqueeText(text: street)
          .font(.system(size: 12))
          .opacity(0.9)
      } else {
        Spacer(minLength: 0)
      }
      if let then = details.thenTurn {
        Image(systemName: then.systemImage)
          .font(.system(size: 11, weight: .semibold))
          .opacity(0.75)
      }
    }
    .foregroundStyle(palette.noticeText)
    .padding(.horizontal, 10)
    .frame(height: 28)
    .background(palette.turnSurface, in: RoundedRectangle(cornerRadius: 12))
    // A banner, not a control: touches go to the map under it.
    .allowsHitTesting(false)
  }
}

/// The next turn while it is far: its sign and distance in a small pill under the clock, so that the map is seen; the
/// panel tells it in full shortly before it (wearable::screen::IsTurnPanelDue), as on Wear OS.
struct TurnSign: View {
  @Environment(\.palette) private var palette
  let details: WatchNavigationDetails

  var body: some View {
    HStack(spacing: 4) {
      Image(systemName: details.turn.systemImage)
        .font(.system(size: 13, weight: .semibold))
      if let distance = details.distanceToTurn {
        Text(distance.formatted)
          .font(.system(size: 14, weight: .semibold, design: .rounded).monospacedDigit())
          .lineLimit(1)
          .fixedSize()
      }
    }
    .foregroundStyle(palette.noticeText)
    .padding(.horizontal, 9)
    .frame(height: 24)
    .background(palette.turnSurface, in: Capsule())
    .allowsHitTesting(false)
    .accessibilityElement(children: .combine)
  }
}

/// A state of the navigation instead of the next turn: off the route, recalculating.
struct StatusPanel: View {
  @Environment(\.palette) private var palette
  let text: String
  let systemImage: String?
  let color: Color
  /// The text's without its own.
  var imageColor: Color?
  /// Turns the image, degrees clockwise: an arrow pointing a way.
  var imageRotation: Double = 0
  /// A number after the text, never running with it nor cut (V-45): the distance back to the route.
  var value: String?

  var body: some View {
    HStack(spacing: 6) {
      if let systemImage {
        Image(systemName: systemImage)
          .rotationEffect(.degrees(imageRotation))
          .foregroundStyle(imageColor ?? palette.noticeText)
      } else {
        ProgressView()
          .frame(width: 16, height: 16)
      }
      MarqueeText(text: text)
      Spacer(minLength: 0)
      if let value {
        Text(value)
          .monospacedDigit()
          .lineLimit(1)
          .fixedSize()
      }
    }
    .font(.system(size: 13, weight: .semibold))
    .foregroundStyle(palette.noticeText)
    .padding(.horizontal, 10)
    // As thin as the turn's.
    .frame(height: 28)
    .background(color, in: RoundedRectangle(cornerRadius: 12))
    // A tap on it is of the notice, not of the map under it, where it dropped a pin; the turn's sign and panel let the
    // touches through.
    .onTapGesture {}
    // One element of the text: hidden, the symbol was still read by its own name ("Location North") before it.
    .accessibilityElement(children: .ignore)
    .accessibilityLabel([text, value].compactMap { $0 }.joined(separator: ", "))
  }
}
