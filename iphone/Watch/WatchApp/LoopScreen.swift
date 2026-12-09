import CoreLocation
import SwiftUI

/// A round trip where no trail fits: the way of travel, about how long and how hard; the routes found from
/// the user (or the map's center) back to it, to plan as any route.
struct LoopScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  @EnvironmentObject private var model: MapModel
  @AppStorage("WatchLoopType") private var type = WatchRouteType.pedestrian
  /// In kilometers or miles, as the units of the settings.
  @AppStorage("WatchLoopLength") private var length = 10
  @AppStorage("WatchLoopGrade") private var grade = 3
  /// Nil before a search.
  @State private var loops: [WatchLoop]?
  /// While searching.
  @State private var progress: Double?
  @State private var searchStart: CLLocationCoordinate2D?

  private var unitMeters: Double { model.imperialUnits ? 1609.344 : 1000 }
  private var lengthRange: ClosedRange<Int> { type == .bicycle ? 5 ... 200 : 1 ... 60 }

  var body: some View {
    List {
      Section {
        HStack {
          typeButton(.pedestrian, "figure.walk")
          typeButton(.bicycle, "bicycle")
        }
        .listRowBackground(Color.clear)
      }
      Section(L("length")) {
        Stepper(value: $length, in: lengthRange, step: type == .bicycle ? 5 : 1) {
          Text(WatchDistance(value: Double(length) * unitMeters, unit: .meters).formatted)
            .frame(maxWidth: .infinity)
        }
      }
      // Its row shows its name and the grade chosen.
      Picker(marquee: L("elevation_profile_difficulty"), selection: $grade) {
        ForEach(1 ... 5, id: \.self) { grade in
          gradeLabel(grade).tag(grade)
        }
      }
      Section {
        if let progress {
          ProgressView(value: progress)
          Button(marquee: L("cancel"), role: .cancel) { navigator.cancelLoops() }
        } else {
          Button(marquee: L("watch_loop_find"), action: find)
        }
      }
      if let loops {
        Section {
          if loops.isEmpty {
            Text(L("watch_loop_not_found"))
              .foregroundStyle(.secondary)
          }
          ForEach(Array(loops.enumerated()), id: \.offset) { _, loop in
            Button {
              if let searchStart {
                app.follow(loop, from: searchStart, type: type)
              }
            } label: {
              row(loop)
            }
          }
        }
      }
    }
    .navigationTitle(L("watch_loop_title"))
    .onChange(of: type) { length = min(max(length, lengthRange.lowerBound), lengthRange.upperBound) }
    .onDisappear {
      if progress != nil {
        navigator.cancelLoops()
      }
    }
  }

  private func typeButton(_ value: WatchRouteType, _ image: String) -> some View {
    Button {
      type = value
      loops = nil
    } label: {
      // The chosen one filled, as a segmented control.
      Image(systemName: image)
        .font(.title3)
        .foregroundStyle(type == value ? .black : .white)
        .frame(maxWidth: .infinity, minHeight: 40)
        .background(type == value ? Color.white : Color.white.opacity(0.15), in: Capsule())
    }
    // A row with several buttons needs a style, or a tap triggers all of them.
    .buttonStyle(.plain)
  }

  private func gradeLabel(_ grade: Int) -> some View {
    HStack(spacing: 6) {
      Circle()
        .fill(ElevationView.slopeColors[grade - 1])
        .frame(width: 8, height: 8)
      Text(L("watch_loop_grade_\(grade)"))
    }
  }

  private func row(_ loop: WatchLoop) -> some View {
    HStack(spacing: 6) {
      Circle()
        .fill(ElevationView.slopeColors[min(max(loop.grade, 1), 5) - 1])
        .frame(width: 8, height: 8)
      Text(WatchDistance(value: loop.lengthMeters, unit: .meters).formatted)
      Text("↗ \(Measurement.altitude(loop.ascentMeters))")
        .foregroundStyle(.secondary)
    }
    .lineLimit(1)
    .minimumScaleFactor(0.7)
  }

  private func find() {
    let start = model.myLocation?.coordinate ?? model.center
    searchStart = start
    loops = nil
    progress = 0
    Task {
      let found = await navigator.loops(from: start, type: type, lengthMeters: Double(length) * unitMeters,
                                        grade: grade) { share in
        DispatchQueue.main.async {
          if progress != nil {
            progress = share
          }
        }
      }
      progress = nil
      loops = found
    }
  }
}
