import SwiftUI

/// The plain button, drawn as large and in the same place, pressed in the margins around it too: for what is drawn
/// smaller than the 44 points a finger needs. The button itself is larger: a `contentShape` past its frame is pressed
/// only some 10 points off it.
struct TouchTargetStyle: PrimitiveButtonStyle {
  let margins: EdgeInsets

  func makeBody(configuration: Configuration) -> some View {
    Button(role: configuration.role, action: configuration.trigger) {
      configuration.label
        .padding(margins)
        .contentShape(Rectangle())
    }
    .buttonStyle(.plain)
    .padding(EdgeInsets(top: -margins.top, leading: -margins.leading, bottom: -margins.bottom,
                        trailing: -margins.trailing))
  }
}

extension PrimitiveButtonStyle where Self == TouchTargetStyle {
  /// Up to half of the gap to the next button, or to the row's edge.
  static func touchTarget(top: CGFloat = 0, leading: CGFloat = 0, bottom: CGFloat = 0,
                          trailing: CGFloat = 0) -> TouchTargetStyle {
    TouchTargetStyle(margins: EdgeInsets(top: top, leading: leading, bottom: bottom, trailing: trailing))
  }
}
