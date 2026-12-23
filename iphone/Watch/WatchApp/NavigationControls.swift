import SwiftUI

/// The controls of the navigation, as the Workout app's, in the core's order, the same as on Wear OS
/// (wearable::screen::GetControls): Pause or Continue first and largest, used at every stop; then a lap by hand, Stop,
/// the way back to the start. Pause is there from the start, waiting on the approach to a route's start (no workout
/// counts yet), and the way back, which comes later, is last: nothing moves under the finger when they come (U5).
/// Under them, why the workout stands: the user's pause or the automatic one. The voice is in the settings only, as on
/// Wear OS (the user's choice).
struct NavigationControls: View {
  @Environment(\.palette) private var palette
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  @State private var isAskingWayBack = false

  private var controls: [WatchControl] {
    WatchLists.controls(countsLaps: navigator.startTime != nil && navigator.countsLaps,
                        canGoBackToStart: navigator.canGoBackToStart)
      .compactMap { WatchControl(rawValue: $0.intValue) }
  }

  var body: some View {
    VStack(spacing: 8) {
      if let activity = navigator.activity, controls.first == .pause {
        pauseButton(isWaiting: activity.waitsForRoute)
      }
      LazyVGrid(columns: [GridItem(.flexible(), alignment: .top), GridItem(.flexible(), alignment: .top)],
                spacing: 10) {
        ForEach(controls.filter { $0 != .pause }, id: \.self) { control in
          switch control {
          case .lap:
            self.control(L("watch_lap"), "flag.2.crossed.fill", palette.pause) {
              navigator.markLap()
            }
          case .stop:
            StopNavigationButton { ask in
              self.control(L("navigation_stop_button"), "xmark", palette.danger, action: ask)
            }
          // As the Compass app's Backtrack.
          case .backToStart:
            self.control(L("watch_back_to_start"), "arrow.uturn.backward", palette.good) {
              isAskingWayBack = true
            }
          default:
            EmptyView()
          }
        }
      }
      // Under the controls, which it would move under the finger when the automatic pause comes.
      if let pause = navigator.pause {
        // The first seconds of a lost signal read as on the bars, not as a pause (S7, review 9).
        let title = navigator.isPauseProvisional ? "watch_waiting_for_gps"
          : pause == .byUser ? "watch_paused" : "watch_auto_pause"
        Label(L(title), systemImage: "pause.fill")
          .font(.footnote.weight(.semibold))
          .foregroundStyle(palette.pause)
          .lineLimit(1)
          .minimumScaleFactor(0.7)
      }
    }
    .confirmationDialog(L("watch_back_to_start"), isPresented: $isAskingWayBack, titleVisibility: .visible) {
      Button(L("watch_back_same_way")) { goBack(sameWay: true) }
      Button(L("watch_back_by_route")) { goBack(sameWay: false) }
      Button(L("cancel"), role: .cancel) {}
    }
  }

  /// The pause by hand, or the way on from it; the full width, as large as a gloved finger wants it.
  private func pauseButton(isWaiting: Bool) -> some View {
    let isPaused = navigator.pause == .byUser
    let color: Color = isPaused ? palette.good : palette.pause
    let title = L(isPaused ? "continue_button" : "watch_pause")
    return Button {
      navigator.setPausedByUser(!isPaused)
    } label: {
      Label(title, systemImage: isPaused ? "play.fill" : "pause.fill")
        .font(.headline)
        .lineLimit(1)
        .minimumScaleFactor(0.7)
        .foregroundStyle(palette.fillText)
        .frame(maxWidth: .infinity, minHeight: 52)
        .background(color, in: Capsule())
    }
    .buttonStyle(.plain)
    .disabled(isWaiting)
    .opacity(isWaiting ? 0.4 : 1)
    .accessibilityLabel(title)
  }

  private func goBack(sameWay: Bool) {
    app.path.removeAll()
    navigator.backToStart(sameWay: sameWay)
  }

  private func control(_ title: String, _ image: String, _ color: Color,
                       action: @escaping () -> Void) -> some View {
    VStack(spacing: 4) {
      Button(action: action) {
        Image(systemName: image)
          .font(.title3.weight(.semibold))
          .foregroundStyle(color)
          .frame(width: 64, height: 44)
          .background(color.opacity(0.25), in: Capsule())
      }
      .buttonStyle(.plain)
      // The title under it, not the symbol's name ("Undo" for back to the start).
      .accessibilityLabel(title)
      Text(title)
        .font(.footnote)
        .lineLimit(1)
        .minimumScaleFactor(0.7)
        .accessibilityHidden(true)
    }
  }
}

/// Stops the navigation after "Stop navigation?", unless that is turned off in the settings, as the Workout
/// app ends a workout; then its summary is shown on the map.
struct StopNavigationButton<Label: View>: View {
  @ViewBuilder let label: (_ ask: @escaping () -> Void) -> Label
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator
  @AppStorage(Navigator.stopConfirmationKey) private var confirms = true
  @State private var isAsking = false

  var body: some View {
    label {
      if confirms, navigator.activity != nil {
        isAsking = true
      } else {
        stop()
      }
    }
    .confirmationDialog(L(isRecording ? "watch_stop_recording_question" : "watch_stop_navigation_question"),
                        isPresented: $isAsking, titleVisibility: .visible) {
      Button(L("navigation_stop_button"), role: .destructive, action: stop)
      Button(L("cancel"), role: .cancel) {}
    }
  }

  /// A recording: no route followed, nor a recovered one to follow once a position comes; also a navigation whose
  /// route could not be restored, as on Wear OS.
  private var isRecording: Bool {
    navigator.phase == .idle && navigator.activity != nil && !navigator.isWaitingToResume
  }

  private func stop() {
    app.path.removeAll()
    navigator.stop()
  }
}

/// Records the way without a route, as the phone's track recording, measured as a workout: a walk or a ride;
/// its start is kept to go back, and at the end the way may be saved as a track.
struct StartWorkoutScreen: View {
  @EnvironmentObject private var app: AppModel
  @EnvironmentObject private var navigator: Navigator

  var body: some View {
    List {
      HStack {
        ForEach(WatchWorkoutKind.recorded, id: \.self) { kind in
          Button {
            navigator.rememberChosen(kind)
            app.startRecording(kind: kind)
          } label: {
            Image(systemName: kind.systemImage)
              .font(.title3)
              .frame(maxWidth: .infinity, minHeight: 36)
          }
          // A row with several buttons needs a style, or a tap triggers all of them.
          .buttonStyle(.bordered)
          .accessibilityLabel(kind.title)
        }
      }
      .listRowBackground(Color.clear)
      Text(L("watch_start_workout_hint"))
        .font(.footnote)
        .foregroundStyle(.secondary)
        .listRowBackground(Color.clear)
    }
    .navigationTitle(L("start_track_recording"))
  }
}

extension WatchWorkoutKind {
  /// What a recording is started as, in the menu's order, as on Wear OS.
  static let recorded: [WatchWorkoutKind] = [.walk, .ride]

  var systemImage: String {
    switch self {
    case .ride: "bicycle"
    default: "figure.walk"
    }
  }

  var title: String {
    switch self {
    // The way of travel, not the trails' layer ("Cycling routes").
    case .ride: L("routing_options_cycling")
    default: L("watch_workout_walk")
    }
  }
}
