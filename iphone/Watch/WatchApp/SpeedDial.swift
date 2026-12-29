import SwiftUI

/// One button of a SpeedDial.
struct SpeedDialAction: Identifiable {
  let id: Int
  let icon: AnyView
  let label: String
  /// Shorter than the label, beside the button in one line; nil for the label.
  var word: String?
  /// Of the icon; an icon with colors of its own keeps them.
  var color = Color.white
  var isEnabled = true
  /// Double Tap runs it while the dial is open.
  var isMain = false
  let perform: () -> Void
}

/// Of a dial that stays open: its main button only folds it, the actions are done again and again, and the map beside
/// them is neither dimmed nor covered, a finger moves it as usual. It has no words, and its buttons are as the others
/// over the map.
struct StayingDial {
  /// The main button's symbol while the dial is folded.
  let opener: String
  let places: SpeedDialPlaces
  let isDarkMap: Bool
}

/// One round button over the map which opens others out of itself: each acts at once and folds the dial, so do the main
/// button, a cross then, and a tap beside them. A single action needs no opening: the main button is it.
/// It fills the screen, the taps outside its buttons go through while it is folded. The buttons are icons only, for the
/// map under them; an action's word is beside it the first times it is shown.
struct SpeedDial: View {
  @Environment(\.palette) private var palette
  @Environment(\.accessibilityReduceMotion) private var reduceMotion
  /// The actions shown with their words since the dial was opened.
  @State private var worded = Set<Int>()
  /// Of this dial: what words were seen is kept under it.
  let name: String
  let label: String
  let actions: [SpeedDialAction]
  @Binding var isOpen: Bool
  /// Whether Double Tap is the dial's.
  var isMain = true
  /// Nil: folded by an action and by a tap beside, at the screen's corner.
  var staying: StayingDial?

  var body: some View {
    GeometryReader { geometry in
      let places = staying?.places ?? SpeedDialPlaces(size: geometry.size, count: actions.count)
      ZStack {
        if isOpen, staying == nil {
          palette.panel.opacity(0.3)
            .contentShape(Rectangle())
            .onTapGesture { isOpen = false }
            .accessibilityHidden(true)
            .transition(.opacity)
        }
        GlassGroup {
          ZStack {
            if isOpen {
              ForEach(Array(zip(actions, places.actions)), id: \.0.id) { action, place in
                button(action, at: place, from: places.main.center)
              }
            }
            mainButton(at: places.main)
              .position(places.main.center)
          }
        }
      }
      .animation(reduceMotion ? .easeOut(duration: 0.15) : .spring(duration: 0.3, bounce: 0.2), value: isOpen)
    }
    .ignoresSafeArea()
    .onChange(of: isOpen, initial: true) { _, isOpen in
      if isOpen, staying == nil {
        chooseWords()
      }
    }
    .accessibilityAddTraits(isOpen && staying == nil ? .isModal : [])
    .accessibilityAction(.escape) { isOpen = false }
  }

  @ViewBuilder private func mainButton(at place: SpeedDialPlaces.Place) -> some View {
    if actions.count == 1, let action = actions.first {
      round(action, at: place)
        .overMap()
        // At once: not a removal by Double Tap.
        .mainAction(isMain && action.isMain)
    } else {
      let button = Button { isOpen.toggle() } label: {
        Image(systemName: isOpen ? "xmark" : staying?.opener ?? "ellipsis")
          .font(.system(size: staying == nil ? 18 : 16, weight: staying == nil ? .bold : .semibold))
          .contentTransition(reduceMotion ? .opacity : .symbolEffect(.replace))
          .foregroundStyle(staying == nil ? .white : palette.primaryText)
      }
      .accessibilityLabel(isOpen ? L("close") : label)
      if let staying {
        // Placed among the controls by the core.
        button.buttonStyle(MapCircleStyle(isDarkMap: staying.isDarkMap, shift: place.shift))
      } else {
        button.buttonStyle(RoundButtonStyle(tint: palette.action))
          .overMap()
          .mainAction(isMain && !isOpen)
      }
    }
  }

  private func round(_ action: SpeedDialAction, at place: SpeedDialPlaces.Place) -> some View {
    let button = Button {
      if staying == nil {
        isOpen = false
      }
      action.perform()
    } label: {
      // A picture: the glass makes the colors of symbols pale.
      action.icon.foregroundStyle(action.color)
        .padding(4)
        .drawingGroup()
    }
    return Group {
      if let staying {
        button.buttonStyle(MapCircleStyle(isDarkMap: staying.isDarkMap, shift: place.shift))
      } else {
        button.buttonStyle(RoundButtonStyle())
      }
    }
    .disabled(!action.isEnabled)
    .accessibilityLabel(action.label)
  }

  private func button(_ action: SpeedDialAction, at place: SpeedDialPlaces.Place, from main: CGPoint) -> some View {
    round(action, at: place)
      .mainAction(isMain && action.isMain)
      .overlay {
        if place.hasWord, worded.contains(action.id) {
          let width = place.center.x - SpeedDialPlaces.step / 2 - 5
          word(action)
            .frame(width: width, alignment: .trailing)
            .offset(x: -(SpeedDialPlaces.step + width) / 2)
        }
      }
      .position(place.center)
      .transition(reduceMotion ? .opacity
        : .offset(x: main.x - place.center.x, y: main.y - place.center.y).combined(with: .opacity))
  }

  private func word(_ action: SpeedDialAction) -> some View {
    let word = action.word ?? action.label
    // As wide as the word, or all there is where it runs.
    return ViewThatFits(in: .horizontal) {
      Text(word).lineLimit(1).fixedSize()
      MarqueeText(text: word)
    }
    .font(.footnote.weight(.semibold))
    .foregroundStyle(palette.primaryText)
    .padding(.horizontal, 7)
    .padding(.vertical, 3)
    .background(palette.panel.opacity(0.85), in: RoundedRectangle(cornerRadius: 12))
    // As high as its button's target.
    .frame(minHeight: SpeedDialPlaces.step)
    .contentShape(Rectangle())
    .onTapGesture {
      guard action.isEnabled else { return }
      isOpen = false
      action.perform()
    }
    .accessibilityHidden(true)
  }

  /// Counted for each action: another state brings new ones.
  private func chooseWords() {
    worded = Set(actions.map(\.id).filter { id in
      let key = "SpeedDial.\(name).\(id)"
      let count = UserDefaults.standard.integer(forKey: key)
      guard count < Self.wordedOpenings else { return false }
      UserDefaults.standard.set(count + 1, forKey: key)
      return true
    })
  }

  private static let wordedOpenings = 3
}

/// Where the buttons are, in the screen's points: a column over the main button; what does not fit under the screen's top
/// is beside it (the fourth on 40 mm).
struct SpeedDialPlaces: Equatable {
  struct Place: Equatable {
    let center: CGPoint
    /// There is room for its word: not beside the main button.
    let hasWord: Bool
    /// To the right from the target's middle to that of what is drawn.
    var shift: CGFloat = 0
  }

  /// What a finger needs.
  static let step: CGFloat = 44
  /// From the main button's middle to the screen's edges: clear of its round corners, which grow with the screen (the
  /// system tells no radius). The place's capsule around the button is clear of them too.
  static func inset(width: CGFloat) -> CGFloat { (width * 0.175).rounded() }

  let main: Place
  let actions: [Place]

  init(main: Place, actions: [Place]) {
    self.main = main
    self.actions = actions
  }

  init(size: CGSize, count: Int) {
    let step = Self.step, inset = Self.inset(width: size.width)
    let main = CGPoint(x: size.width - inset, y: size.height - inset)
    self.main = Place(center: main, hasWord: false)
    let rows = min(count, Int((main.y - step / 2) / step))
    actions = (0 ..< count).map { index in
      index < rows
        ? Place(center: CGPoint(x: main.x, y: main.y - step * CGFloat(rows - index)), hasWord: true)
        : Place(center: CGPoint(x: main.x - step * CGFloat(index - rows + 1), y: main.y), hasWord: false)
    }
  }
}

/// The system's glass where it has it (watchOS 26), a plain dark disc before. Dense: over the light map the icons were
/// pale on a clearer one, the blue flag's contrast 2.3 of the 3 it needs.
struct RoundButtonStyle: ButtonStyle {
  @Environment(\.palette) private var palette
  @Environment(\.isEnabled) private var isEnabled
  var tint: Color?

  func makeBody(configuration: Configuration) -> some View {
    let label = configuration.label
      .opacity(isEnabled ? 1 : 0.4)
      .frame(width: 40, height: 40)
    Group {
      if #available(watchOS 26.0, *) {
        label.glassEffect(.regular.tint(tint ?? palette.panel.opacity(0.85)).interactive(isEnabled), in: .circle)
      } else {
        label
          .background(tint ?? palette.panel, in: Circle())
          .overlay(Circle().stroke(palette.primaryText.opacity(0.3), lineWidth: 1))
          .opacity(configuration.isPressed ? 0.6 : 1)
      }
    }
    .frame(width: SpeedDialPlaces.step, height: SpeedDialPlaces.step)
    .contentShape(Rectangle())
  }
}

/// A small circle the map is seen through, darker on the light map, outlined brighter on the dark one; `shift` moves it
/// in its target.
struct MapCircleStyle: ButtonStyle {
  static let size: CGFloat = 32

  @Environment(\.palette) private var palette
  let isDarkMap: Bool
  var shift: CGFloat = 0

  func makeBody(configuration: Configuration) -> some View {
    configuration.label
      .frame(width: Self.size, height: Self.size)
      .background(palette.panel.opacity(isDarkMap ? 0.5 : 0.65), in: Circle())
      .overlay(Circle().stroke(palette.primaryText.opacity(isDarkMap ? 0.35 : 0.2), lineWidth: 1))
      .opacity(configuration.isPressed ? 0.6 : 1)
      .offset(x: shift)
      .frame(width: SpeedDialPlaces.step, height: SpeedDialPlaces.step)
      .contentShape(Rectangle())
  }
}

/// Glass is drawn once for all the buttons, and they part as drops do.
private struct GlassGroup<Content: View>: View {
  @ViewBuilder let content: Content

  var body: some View {
    if #available(watchOS 26.0, *) {
      GlassEffectContainer(spacing: 4) { content }
    } else {
      content
    }
  }
}
