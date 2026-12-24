import SwiftUI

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
