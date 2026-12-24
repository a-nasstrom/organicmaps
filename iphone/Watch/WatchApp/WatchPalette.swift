import SwiftUI

/// The colors of a view by what they tell (WatchLook): `palette.danger`, `palette.turnSurface`.
///
/// The light and the dark view keep the system's own colors where they had them: they differ a little from the core's,
/// which are those of Wear OS, and follow the system's versions and its Increase Contrast.
@dynamicMemberLookup
struct WatchPalette: Equatable {
  typealias Role = KeyPath<WatchLook, UInt32>

  private static let palettes = [WatchView.light, .dark, .neonBlue, .roadster].map(WatchPalette.init)
  private static let system: [Role: Color] = [
    \.accent: .orange, \.action: .blue, \.good: .green, \.danger: .red, \.pause: .yellow, \.heart: .red,
    \.goodSurface: .green, \.warningSurface: .orange, \.dangerSurface: .red,
  ]

  private let view: WatchView
  private let look: WatchLook

  private init(_ view: WatchView) {
    self.view = view
    look = WatchLook(view)
  }

  static func of(_ view: WatchView) -> WatchPalette {
    palettes[view.rawValue]
  }

  static func == (lhs: WatchPalette, rhs: WatchPalette) -> Bool {
    lhs.view == rhs.view
  }

  subscript(dynamicMember role: Role) -> Color {
    if view == .light || view == .dark, let color = Self.system[role] {
      return color
    }
    return Color(argb: look[keyPath: role])
  }

  /// Of the minimal panel, the core's choice; nil in the usual state, when its parts have their own colors.
  func minimalPanel(_ state: WatchMinimalState) -> Color? {
    let argb = WatchMinimalPanel.color(state, in: view)
    guard argb != 0 else { return nil }
    // One of the view's colors: the system's own where the view has them.
    let role = [\WatchLook.accent, \.danger, \.pause].first { look[keyPath: $0] == argb }
    return role.map { self[dynamicMember: $0] } ?? Color(argb: argb)
  }
}

private struct PaletteKey: EnvironmentKey {
  static let defaultValue = WatchPalette.of(.light)
}

extension EnvironmentValues {
  var palette: WatchPalette {
    get { self[PaletteKey.self] }
    set { self[PaletteKey.self] = newValue }
  }
}

/// The colors of the whole app follow the map's.
struct MapPalette: ViewModifier {
  @EnvironmentObject private var model: MapModel

  func body(content: Content) -> some View {
    content.environment(\.palette, .of(model.view))
  }
}
