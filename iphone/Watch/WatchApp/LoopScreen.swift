import CoreLocation
import SwiftUI

/// What is wished of a round trip: each chosen in a list of its own, kept for the next time.
enum LoopWish: String, CaseIterable {
  case surface, climb, direction

  var title: String { L("watch_loop_\(rawValue)") }
}

/// The wishes as they are stored.
struct LoopWishes: DynamicProperty {
  @AppStorage("WatchLoopSurface") var surface = WatchLoopSurface.any
  @AppStorage("WatchLoopClimb") var climb = WatchLoopClimb.any
  /// An eighth of the compass from the north clockwise, or -1 for any direction.
  @AppStorage("WatchLoopDirection") var side = -1

  func chosen(_ wish: LoopWish, towards: WatchRoutePoint?) -> LoopChoice {
    switch wish {
    case .surface: .surface(surface)
    case .climb: .climb(climb)
    case .direction: towards != nil ? .towards : .side(side)
    }
  }
}

/// A row of a wish's list.
enum LoopChoice: Hashable {
  case surface(WatchLoopSurface)
  case climb(WatchLoopClimb)
  /// -1 for any.
  case side(Int)
  case towards

  static func all(of wish: LoopWish) -> [LoopChoice] {
    switch wish {
    case .surface: [WatchLoopSurface.any, .trails, .paved].map(surface)
    case .climb: [WatchLoopClimb.any, .flatter, .hilly].map(climb)
    case .direction: (-1 ... 7).map(side) + [.towards]
    }
  }

  var isAny: Bool { [.surface(.any), .climb(.any), .side(-1)].contains(self) }

  var title: String {
    switch self {
    case .surface(.trails): L("watch_loop_surface_trails")
    case .surface(.paved): L("watch_loop_surface_paved")
    case .surface: L("watch_loop_surface_any")
    case .climb(.flatter): L("watch_loop_climb_flatter")
    case .climb(.hilly): L("watch_loop_climb_hilly")
    case .climb: L("watch_loop_climb_any")
    case .side(let side): L("watch_direction_" + (side < 0 ? "any" : CompassFace.sides[side]))
    case .towards: L("watch_loop_towards")
    }
  }

  fileprivate var image: String {
    switch self {
    case .surface(.trails): "tree.fill"
    case .surface(.paved): "road.lanes"
    case .climb(.flatter): "arrow.right"
    case .climb(.hilly): "mountain.2.fill"
    case .side(0 ... 7): "location.north.fill"
    case .towards: "mappin.and.ellipse"
    default: "point.topleft.down.to.point.bottomright.curvepath"
    }
  }

  /// Of the button and the row of the wish: any climb and any side have the sign of what they are about.
  fileprivate var wishImage: String {
    switch self {
    case .climb(.any): "mountain.2.fill"
    case .side(-1): "location.north.fill"
    default: image
    }
  }

  fileprivate func sign(ofWish: Bool = false) -> some View {
    let degrees = if case .side(let side) = self { Double(max(side, 0)) * 45 } else { 0.0 }
    return Image(systemName: ofWish ? wishImage : image)
      .rotationEffect(.degrees(degrees))
      // Right to left the turn is mirrored: the east would be on the left.
      .environment(\.layoutDirection, .leftToRight)
  }
}

/// A round trip where no trail fits: the way of travel, about how long, what is wished of it and where it starts; the
/// routes found back to the start, to plan as any route.
struct LoopScreen: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var model: MapModel
  @AppStorage("WatchLoopType") private var type = WatchRouteType.pedestrian
  /// In kilometers or miles, as the units of the settings.
  @AppStorage("WatchLoopLength") private var length = 10
  private var wishes = LoopWishes()
  /// While searching.
  @State private var progress: Double?
  /// The search begins with the first position.
  @State private var isWaitingForUser = false
  @State private var isAskingForStart = false
  /// Of the last search: the answer of a stopped one is not shown.
  @State private var searchNumber = 0
  /// Not left for a list of a wish only.
  @State private var isOpened = false

  private var unitMeters: Double { model.imperialUnits ? 1609.344 : 1000 }
  /// One of them, whichever was stored.
  private var chosenLength: Int { WatchLists.loopLength(isBicycle: type == .bicycle, nearest: length) }

  var body: some View {
    ScrollViewReader { proxy in
      list
        // The results come below the settings: shown, not left out of sight (the full run: it looked as if the button
        // did nothing).
        .onChange(of: app.foundLoops?.loops.count) { _, count in
          if count != nil {
            withMotion { proxy.scrollTo(Self.resultsID, anchor: .top) }
          }
        }
        // Opened with those found before: at the one looked at.
        .task {
          guard !isOpened else { return }
          isOpened = true
          guard let found = app.foundLoops, let chosen = found.chosen.flatMap(found.loops.firstIndex) else { return }
          // Again once the rows there are laid out: till then their place is a guess.
          for _ in 0 ..< 2 {
            try? await Task.sleep(for: .milliseconds(50))
            proxy.scrollTo(chosen, anchor: .center)
          }
        }
    }
    .confirmationDialog(L("watch_no_location"), isPresented: $isAskingForStart, titleVisibility: .visible) {
      Button(L("choose_on_map")) { app.chooseOnMap(.loopStart) }
      Button(L("watch_wait_for_gps"), action: waitForUser)
      Button(L("cancel"), role: .cancel) {}
    }
    .onChange(of: model.isLocating) {
      if isWaitingForUser, model.myLocation != nil {
        find()
      }
    }
  }

  private static let resultsID = "results"

  private var list: some View {
    List {
      Section {
        TypePicker(types: [.pedestrian, .bicycle], selected: type) { value in
          // At once a length of the new way of travel.
          length = WatchLists.loopLength(isBicycle: value == .bicycle, nearest: length)
          type = value
          app.foundLoops = nil
        }
        .buttonsRow()
        // Another wheel for each way of travel: SwiftUI crashes when the list of a turning one is replaced.
        LengthWheel(lengths: WatchLists.loopLengths(isBicycle: type == .bicycle).map(\.intValue),
                    unit: L(model.imperialUnits ? "mi" : "km"), chosen: chosenLength) { [type] in
          // Of the wheel shown, not of the one just replaced, still turning.
          if type == self.type {
            length = $0
          }
        }
        .id(type)
        .buttonsRow()
        actions
          .buttonsRow()
      }
      Section {
        ForEach(LoopWish.allCases, id: \.self) { wish in
          let choice = wishes.chosen(wish, towards: navigator.loopTowards)
          NavigationLink(value: Screen.loopWish(wish)) {
            label(wish.title, value: value(of: choice), isAny: choice.isAny) { choice.sign(ofWish: true) }
          }
        }
        NavigationLink(value: Screen.routeEnd(.loopStart)) {
          let start = navigator.loopStart
          label(L("watch_start_point"), value: start.map(name(of:)) ?? L("p2p_your_location"), isAny: start == nil) {
            Image(systemName: start == nil ? "location.fill" : "mappin.and.ellipse")
          }
        }
      }
      if let found = app.foundLoops {
        Section {
          if found.loops.isEmpty {
            Text(L("watch_loop_not_found"))
              .foregroundStyle(.secondary)
          }
          ForEach(Array(found.loops.enumerated()), id: \.offset) { _, loop in
            Button {
              app.follow(loop, of: found)
            } label: {
              row(loop, isChosen: loop == found.chosen)
            }
            .accessibilityAddTraits(loop == found.chosen ? .isSelected : [])
          }
        } header: {
          // How many were found.
          let title = "\(L("watch_loop_title")) • \(found.loops.count)"
          Text(title)
            .lineLimit(1)
            .minimumScaleFactor(0.7)
            .accessibilityLabel(title.signsInWords)
        }
        .id(Self.resultsID)
      }
    }
    .screenTitle(L(isWaitingForUser ? "watch_waiting_for_gps" : "watch_loop_title"))
    // Back from the map or its lists with nothing taken.
    .onAppear {
      navigator.wantedEnd = nil
      // Those found from another start or towards another point.
      if let found = app.foundLoops,
         found.chosenStart != navigator.loopStart || found.towards != navigator.loopTowards {
        app.foundLoops = nil
      }
    }
    .onDisappear(perform: stop)
  }

  /// What is wished, each by its sign, blue when chosen, and Find; the search and its cancel in their place.
  @ViewBuilder
  private var actions: some View {
    if progress != nil || isWaitingForUser {
      HStack(spacing: 8) {
        if let progress {
          ProgressView(value: progress)
            .accessibilityLabel(L("watch_loop_title"))
        } else {
          ProgressView()
            .frame(maxWidth: .infinity)
            .accessibilityLabel(L("watch_waiting_for_gps"))
        }
        Button(action: stop) { Image(systemName: "xmark") }
          .buttonStyle(RowCircleStyle())
          .accessibilityLabel(L("cancel"))
      }
      .padding(.leading, 8)
    } else {
      HStack(spacing: 0) {
        ForEach(LoopWish.allCases, id: \.self) { wish in
          let choice = wishes.chosen(wish, towards: navigator.loopTowards)
          Button { app.path.append(.loopWish(wish)) } label: { choice.sign(ofWish: true) }
            .buttonStyle(RowCircleStyle(tint: choice.isAny ? nil : palette.action.opacity(0.3),
                                        sign: choice.isAny ? palette.primaryText.opacity(0.7) : palette.action))
            .accessibilityLabel(wish.title)
            .accessibilityValue(value(of: choice))
        }
        Button(action: find) { Image(systemName: "magnifyingglass") }
          .buttonStyle(RowCircleStyle(tint: palette.goodSurface))
          .accessibilityLabel(L("watch_loop_find"))
          .mainAction()
      }
      .frame(maxWidth: .infinity)
    }
  }

  /// Of a point its name, or what it is.
  private func value(of choice: LoopChoice) -> String {
    guard choice == .towards, let point = navigator.loopTowards else { return choice.title }
    return name(of: point)
  }

  private func name(of point: WatchRoutePoint) -> String {
    point.name.isEmpty ? L("core_placepage_unknown_place") : point.name
  }

  private func label(_ title: String, value: String, isAny: Bool, @ViewBuilder sign: () -> some View) -> some View {
    Label {
      VStack(alignment: .leading, spacing: 0) {
        MarqueeText(text: title)
        MarqueeText(text: value)
          .font(.footnote)
          .foregroundStyle(.secondary)
      }
    } icon: {
      sign()
        .foregroundStyle(isAny ? AnyShapeStyle(.secondary) : AnyShapeStyle(palette.action))
    }
    .labelStyle(.row)
  }

  /// Its shape, length and climb; under them the place it goes round, which tells it apart from the others (the
  /// core's rule, the same as on Wear OS).
  private func row(_ loop: WatchLoop, isChosen: Bool) -> some View {
    HStack(spacing: 6) {
      LoopOutline(loop: loop, color: ElevationView.slopeColors[min(max(loop.grade, 1), 5) - 1])
        .frame(width: 30, height: 30)
      VStack(alignment: .leading, spacing: 0) {
        HStack(spacing: 6) {
          Text(WatchDistance(value: loop.lengthMeters, unit: .meters).formatted)
          Text("↗ \(Measurement.altitude(loop.ascentMeters))")
            .foregroundStyle(.secondary)
            .accessibilityLabel(Spoken.named("elevation_profile_ascent", Measurement.altitude(loop.ascentMeters)))
        }
        .lineLimit(1)
        .minimumScaleFactor(0.7)
        let place = WatchLists.loopPlace(loop.waypointNames)
        if !place.isEmpty || isChosen {
          HStack(spacing: 4) {
            MarqueeText(text: place)
              .foregroundStyle(.secondary)
            // Here the numbers stay whole.
            if isChosen {
              Spacer(minLength: 0)
              Image(systemName: "checkmark")
                .fontWeight(.semibold)
                .foregroundStyle(palette.good)
                .accessibilityHidden(true)
            }
          }
          .font(.footnote)
        }
      }
    }
  }

  private func find() {
    isWaitingForUser = false
    let chosen = navigator.loopStart
    guard let start = chosen?.coordinate ?? model.myLocation?.coordinate else {
      isAskingForStart = true
      return
    }
    let request = WatchLoopRequest()
    request.type = type
    request.start = start
    request.lengthMeters = Double(chosenLength) * unitMeters
    request.climb = wishes.climb
    request.surface = wishes.surface
    request.side = wishes.side
    let towards = navigator.loopTowards
    request.towards = towards.map { CLLocation(latitude: $0.coordinate.latitude,
                                               longitude: $0.coordinate.longitude) }
    app.foundLoops = nil
    progress = 0
    searchNumber += 1
    let number = searchNumber
    Task { [type] in
      let found = await navigator.loops(request) { share in
        DispatchQueue.main.async {
          if number == searchNumber, progress != nil {
            progress = share
          }
        }
      }
      guard number == searchNumber else { return }
      progress = nil
      app.foundLoops = AppModel.FoundLoops(loops: found, start: start, chosenStart: chosen, towards: towards,
                                           type: type)
    }
  }

  private func waitForUser() {
    guard model.canLocate(retry: waitForUser) else { return }
    isWaitingForUser = true
    // It came during the question.
    if model.myLocation != nil {
      find()
    }
  }

  /// Stopped, by its button or as its screen is left, a search tells nothing: not that there are none here.
  private func stop() {
    isWaitingForUser = false
    guard progress != nil else { return }
    searchNumber += 1
    progress = nil
    navigator.cancelLoops()
  }
}

/// The list of a wish: a tap chooses and leads back.
struct LoopWishScreen: View {
  let wish: LoopWish
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  private var wishes = LoopWishes()

  init(wish: LoopWish) {
    self.wish = wish
  }

  var body: some View {
    let chosen = wishes.chosen(wish, towards: navigator.loopTowards)
    List(LoopChoice.all(of: wish), id: \.self) { choice in
      Button { choose(choice) } label: {
        HStack {
          Label { MarqueeText(text: choice.title) } icon: { choice.sign() }
            .labelStyle(.row)
          if choice == chosen {
            Spacer(minLength: 0)
            Image(systemName: "checkmark")
              .font(.footnote.weight(.semibold))
              .foregroundStyle(palette.good)
              .accessibilityHidden(true)
          }
        }
      }
      .accessibilityAddTraits(choice == chosen ? .isSelected : [])
    }
    .screenTitle(wish.title)
  }

  private func choose(_ choice: LoopChoice) {
    switch choice {
    case .surface(let surface): wishes.surface = surface
    case .climb(let climb): wishes.climb = climb
    case .side(let side):
      wishes.side = side
      navigator.loopTowards = nil
    case .towards:
      app.chooseOnMap(.loopTowards)
      return
    }
    app.path.removeLast()
  }
}

/// The platform's wheel for a number: a swipe turns it, and the crown once it is tapped. Its lengths never change: a
/// wheel with others is another view.
private struct LengthWheel: View {
  @Environment(\.palette) private var palette
  let lengths: [Int]
  let unit: String
  let chosen: Int
  let onChoose: (Int) -> Void

  var body: some View {
    Picker(L("length"), selection: Binding(get: { chosen }, set: onChoose)) {
      ForEach(lengths, id: \.self) { length in
        // Heavy and rounded, as the side panel's digits; whole, without the "9.0" of a measured distance.
        Text("\(length) \(unit)")
          .font(.system(size: 26, weight: .heavy, design: .rounded))
          .foregroundStyle(palette.primaryText)
          .lineLimit(1)
          .minimumScaleFactor(0.6)
          .tag(length)
      }
    }
    .pickerStyle(.wheel)
    .labelsHidden()
    .frame(height: 52)
  }
}

/// The loop's shape, north up, in the color of its grade, with its start: where it goes from the user.
private struct LoopOutline: View {
  @Environment(\.palette) private var palette
  let loop: WatchLoop
  let color: Color

  var body: some View {
    Canvas { context, size in
      let points = loop.outline.map(\.coordinate)
      guard let first = points.first, points.count > 1 else { return }
      // Meters east and north of the start: shapes are small enough for a flat projection.
      let metersPerDegree = 111_320.0
      let east = metersPerDegree * cos(first.latitude * .pi / 180)
      let local = points.map { CGPoint(x: ($0.longitude - first.longitude) * east,
                                       y: ($0.latitude - first.latitude) * metersPerDegree) }
      let xs = local.map(\.x), ys = local.map(\.y)
      let width = max(xs.max()! - xs.min()!, 1), height = max(ys.max()! - ys.min()!, 1)
      let inset = 3.0
      let scale = min((size.width - 2 * inset) / width, (size.height - 2 * inset) / height)
      // Centered, the north up.
      let dx = (size.width - width * scale) / 2, dy = (size.height - height * scale) / 2
      let place = { (p: CGPoint) in
        CGPoint(x: dx + (p.x - xs.min()!) * scale, y: size.height - dy - (p.y - ys.min()!) * scale)
      }
      var path = Path()
      path.addLines(local.map(place))
      context.stroke(path, with: .color(color), style: StrokeStyle(lineWidth: 2, lineCap: .round, lineJoin: .round))
      let start = place(local[0])
      context.fill(Path(ellipseIn: CGRect(x: start.x - 3, y: start.y - 3, width: 6, height: 6)), with: .color(palette.primaryText))
    }
    .accessibilityHidden(true)
  }
}
