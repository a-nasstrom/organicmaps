import AppIntents
import SwiftUI

/// The kinds of the recording the Action button of Apple Watch Ultra starts, as the menu's "Record Track".
enum WatchWorkoutStyle: String, AppEnum {
  case walk
  case bike
  case car

  static let typeDisplayRepresentation: TypeDisplayRepresentation = "start_track_recording"
  static let caseDisplayRepresentations: [WatchWorkoutStyle: DisplayRepresentation] = [
    .walk: DisplayRepresentation(title: "watch_workout_walk", image: .init(systemName: "figure.walk")),
    .bike: DisplayRepresentation(title: "button_layer_cycling", image: .init(systemName: "bicycle")),
    .car: DisplayRepresentation(title: "watch_workout_drive", image: .init(systemName: "car.fill")),
  ]

  var routeType: WatchRouteType {
    switch self {
    case .walk: .pedestrian
    case .bike: .bicycle
    case .car: .car
    }
  }
}

/// The Action button of Apple Watch Ultra starts a recording (Settings → Action Button → Workout → Organic Maps);
/// during it, a press marks the place. Apple asks for these intents in the watch app itself, not an extension.
struct RecordWorkoutIntent: StartWorkoutIntent {
  static let title: LocalizedStringResource = "start_track_recording"
  static var suggestedWorkouts: [RecordWorkoutIntent] {
    [.init(style: .walk), .init(style: .bike), .init(style: .car)]
  }

  /// The system launches the app before the intent runs.
  static let openAppWhenRun = true

  @Parameter(title: "start_track_recording")
  var workoutStyle: WatchWorkoutStyle

  init() {
    workoutStyle = .walk
  }

  init(style: WatchWorkoutStyle) {
    workoutStyle = style
  }

  var displayRepresentation: DisplayRepresentation {
    WatchWorkoutStyle.caseDisplayRepresentations[workoutStyle] ?? DisplayRepresentation(title: "start_track_recording")
  }

  @MainActor
  func perform() async throws -> some IntentResult {
    AppModel.shared.startRecording(type: workoutStyle.routeType)
    return .result(actionButtonIntent: MarkPlaceIntent())
  }

  /// A workout started in the app, a navigation or a recording, gets the same press: the place marked.
  static func offerMarkingPlaces() {
    Task { try? await RecordWorkoutIntent().donate(result: .result(actionButtonIntent: MarkPlaceIntent())) }
  }
}

/// The Action button during a workout: the position saved to My Places, as a waypoint of the way.
struct MarkPlaceIntent: AppIntent {
  static let title: LocalizedStringResource = "watch_mark_place"

  @MainActor
  func perform() async throws -> some IntentResult {
    AppModel.shared.markPlace()
    return .result()
  }
}

extension View {
  /// The screen's main action by Double Tap (watchOS 11, Series 9 and Ultra 2 and later): one at a time on the
  /// screen, so `isMain` says whether this button is the one now.
  @ViewBuilder func mainAction(_ isMain: Bool = true) -> some View {
    if #available(watchOS 11.0, *), isMain {
      handGestureShortcut(.primaryAction)
    } else {
      self
    }
  }
}
