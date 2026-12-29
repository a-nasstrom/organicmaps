import CoreLocation
import SwiftUI

/// A round trip where no trail fits: the way of travel, about how long and how hard; the routes found from
/// the user (or the map's center) back to it, to plan as any route.
struct LoopScreen: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var model: MapModel
  @AppStorage("WatchLoopType") private var type = WatchRouteType.pedestrian
  /// In kilometers or miles, as the units of the settings.
  @AppStorage("WatchLoopLength") private var length = 10
  /// 0 for any difficulty (by the length alone), else 1 (easy) … 5.
  @AppStorage("WatchLoopGrade") private var grade = 3
  /// An eighth of the compass from the north clockwise, or -1 for any direction.
  @AppStorage("WatchLoopDirection") private var direction = -1
  /// While searching.
  @State private var progress: Double?
  /// Of the last search: the answer of a stopped one is not shown.
  @State private var searchNumber = 0

  private var unitMeters: Double { model.imperialUnits ? 1609.344 : 1000 }
  /// One of them, whichever was stored.
  private var chosenLength: Int { WatchLists.loopLength(isBicycle: type == .bicycle, nearest: length) }

  var body: some View {
    ScrollViewReader { proxy in
      list
        // The results come below the button: shown, not left out of sight (the full run: it looked as if the button
        // did nothing).
        .onChange(of: app.foundLoops?.loops.count) { _, count in
          if count != nil {
            withMotion { proxy.scrollTo(Self.resultsID, anchor: .top) }
          }
        }
        // Opened with those found before: at the one looked at.
        .task {
          guard let found = app.foundLoops else { return }
          // Again once the rows there are laid out: till then their place is a guess.
          for _ in 0 ..< 2 {
            try? await Task.sleep(for: .milliseconds(50))
            if let chosen = found.chosen.flatMap(found.loops.firstIndex) {
              proxy.scrollTo(chosen, anchor: .center)
            } else {
              proxy.scrollTo(Self.resultsID, anchor: .top)
            }
          }
        }
    }
  }

  private static let resultsID = "results"

  private var list: some View {
    List {
      Section {
        HStack {
          typeButton(.pedestrian, "figure.walk")
          typeButton(.bicycle, "bicycle")
        }
        .buttonsRow()
      }
      Section(L("length")) {
        // Another wheel for each way of travel: SwiftUI crashes when the list of a turning one is replaced.
        LengthWheel(lengths: WatchLists.loopLengths(isBicycle: type == .bicycle).map(\.intValue),
                    unit: L(model.imperialUnits ? "mi" : "km"), chosen: chosenLength) { [type] in
          // Of the wheel shown, not of the one just replaced, still turning.
          if type == self.type {
            length = $0
          }
        }
        .id(type)
        .listRowBackground(Color.clear)
        .listRowInsets(EdgeInsets())
      }
      // Each step lights one more bar of a rising scale; its name is only told.
      Section {
        Stepper(value: clamped($grade, 0 ... 5), in: 0 ... 5) {
          GradeScale(grade: clamped($grade, 0 ... 5).wrappedValue)
            .frame(maxWidth: .infinity)
        }
        .accessibilityLabel(L("elevation_profile_difficulty"))
        .accessibilityValue(gradeTitle(clamped($grade, 0 ... 5).wrappedValue))
      } header: {
        Text(L("elevation_profile_difficulty"))
          .lineLimit(1)
          .minimumScaleFactor(0.7)
      }
      Picker(row: L("watch_loop_direction"), selection: $direction) {
        ForEach(-1 ... 7, id: \.self) { direction in
          directionLabel(direction).tag(direction)
        }
      }
      Section {
        if let progress {
          ProgressView(value: progress)
            .accessibilityLabel(L("watch_loop_title"))
          Button(row: L("cancel"), role: .cancel, action: stop)
        } else {
          Button(action: find) { MarqueeText(text: L("watch_loop_find")) }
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
              app.follow(loop, from: found.start, type: found.type)
            } label: {
              row(loop, isChosen: loop == found.chosen)
            }
            .accessibilityAddTraits(loop == found.chosen ? .isSelected : [])
          }
        } header: {
          // How many were found.
          let title = "\(L("watch_loop_title")) · \(found.loops.count)"
          Text(title)
            .lineLimit(1)
            .minimumScaleFactor(0.7)
            .accessibilityLabel(title.signsInWords)
        }
        .id(Self.resultsID)
      }
    }
    .screenTitle(L("watch_loop_title"))
    // A value stored out of bounds by an earlier build.
    .onAppear { grade = min(max(grade, 0), 5) }
    .onDisappear(perform: stop)
  }

  private func typeButton(_ value: WatchRouteType, _ image: String) -> some View {
    Button {
      // At once a length of the new way of travel.
      length = WatchLists.loopLength(isBicycle: value == .bicycle, nearest: length)
      type = value
      app.foundLoops = nil
    } label: {
      // The chosen one filled, as a segmented control.
      Image(systemName: image)
        .font(.title3)
        .foregroundStyle(type == value ? palette.panel : palette.primaryText)
        .frame(maxWidth: .infinity, minHeight: 40)
        .background(type == value ? palette.primaryText : palette.primaryText.opacity(0.15), in: Capsule())
    }
    // A row with several buttons needs a style, or a tap triggers all of them.
    .buttonStyle(.touchTarget(top: 2, bottom: 2))
    .accessibilityLabel(value.title)
    .accessibilityAddTraits(type == value ? .isSelected : [])
  }

  /// The watch's stepper on a stored value let a tap past its bound (the grade became 6): kept within it.
  private func clamped(_ value: Binding<Int>, _ range: ClosedRange<Int>) -> Binding<Int> {
    Binding(get: { min(max(value.wrappedValue, range.lowerBound), range.upperBound) },
            set: { value.wrappedValue = min(max($0, range.lowerBound), range.upperBound) })
  }

  private static let directionKeys = ["n", "ne", "e", "se", "s", "sw", "w", "nw"]

  private func directionLabel(_ direction: Int) -> some View {
    HStack(spacing: 6) {
      if direction < 0 {
        Image(systemName: "circle.dotted")
        MarqueeText(text: L("watch_direction_any"))
      } else {
        Image(systemName: "location.north.fill")
          .rotationEffect(.degrees(Double(direction) * 45))
          // Right to left the turn is mirrored: the east would be on the left.
          .environment(\.layoutDirection, .leftToRight)
        MarqueeText(text: L("watch_direction_\(Self.directionKeys[direction])"))
      }
    }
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
    let start = model.myLocation?.coordinate ?? model.center
    app.foundLoops = nil
    progress = 0
    searchNumber += 1
    let number = searchNumber
    let lengthMeters = Double(chosenLength) * unitMeters
    let grade = clamped($grade, 0 ... 5).wrappedValue
    let bearing = direction >= 0 ? Double(direction) * 45 : nil
    Task { [type] in
      let found = await navigator.loops(from: start, type: type, lengthMeters: lengthMeters, grade: grade,
                                        bearing: bearing) { share in
        DispatchQueue.main.async {
          if number == searchNumber, progress != nil {
            progress = share
          }
        }
      }
      guard number == searchNumber else { return }
      progress = nil
      app.foundLoops = AppModel.FoundLoops(loops: found, start: start, type: type)
    }
  }

  /// Stopped, by its button or as its screen is left, a search tells nothing: not that there are none here.
  private func stop() {
    guard progress != nil else { return }
    searchNumber += 1
    progress = nil
    navigator.cancelLoops()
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
    .frame(height: 64)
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

/// Of the difficulty asked for, 0 for any.
private func gradeTitle(_ grade: Int) -> String {
  L(grade == 0 ? "watch_loop_grade_auto" : "watch_loop_grade_\(grade)")
}

/// Five bars rising from easy to very hard, lit up to the grade in the grades' colors; none for any difficulty.
private struct GradeScale: View {
  @Environment(\.palette) private var palette
  let grade: Int

  var body: some View {
    HStack(alignment: .bottom, spacing: 4) {
      ForEach(1 ... 5, id: \.self) { bar in
        RoundedRectangle(cornerRadius: 2)
          .fill(bar <= grade ? ElevationView.slopeColors[bar - 1] : palette.primaryText.opacity(0.2))
          .frame(width: 7, height: 6 + CGFloat(bar) * 5)
      }
    }
    .told(gradeTitle(grade))
  }
}
