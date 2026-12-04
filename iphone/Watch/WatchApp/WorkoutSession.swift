import HealthKit
import os

/// Navigation on the watch runs as a workout, as the watch's own navigation apps do: watchOS keeps the
/// app running with the screen off, so positions keep coming and the taps before turns reach the
/// wrist. The workout is saved to Health when the user allows it there; the session runs without that.
@MainActor
final class WorkoutSession: NSObject {
  private let store = HKHealthStore()
  private var session: HKWorkoutSession?
  private var builder: HKLiveWorkoutBuilder?
  private let logger = Logger(subsystem: "app.organicmaps.watch", category: "workout")

  var isRunning: Bool { session != nil }

  func start(for type: WatchRouteType) {
    guard session == nil, HKHealthStore.isHealthDataAvailable() else { return }
    let configuration = HKWorkoutConfiguration()
    configuration.activityType = switch type {
    case .pedestrian: .hiking
    case .bicycle: .cycling
    default: .other
    }
    configuration.locationType = .outdoor
    do {
      let session = try HKWorkoutSession(healthStore: store, configuration: configuration)
      session.delegate = self
      self.session = session
      let start = Date()
      session.startActivity(with: start)
      // The session alone keeps the app running; the workout is recorded only when Health allows it.
      store.requestAuthorization(toShare: [HKObjectType.workoutType()], read: []) { _, _ in
        Task { @MainActor in self.beginCollection(session: session, start: start) }
      }
    } catch {
      logger.error("Cannot start a workout: \(error.localizedDescription)")
    }
  }

  private func beginCollection(session: HKWorkoutSession, start: Date) {
    guard self.session === session,
          store.authorizationStatus(for: HKObjectType.workoutType()) == .sharingAuthorized else { return }
    let builder = session.associatedWorkoutBuilder()
    builder.dataSource = HKLiveWorkoutDataSource(healthStore: store, workoutConfiguration: session.workoutConfiguration)
    self.builder = builder
    builder.beginCollection(withStart: start) { [logger] _, error in
      if let error {
        logger.warning("Workout collection did not start: \(error.localizedDescription)")
      }
    }
  }

  func stop() {
    guard let session else { return }
    let builder = builder
    self.session = nil
    self.builder = nil
    session.end()
    builder?.endCollection(withEnd: Date()) { [logger] _, _ in
      builder?.finishWorkout { _, error in
        if let error {
          logger.warning("Workout not saved: \(error.localizedDescription)")
        }
      }
    }
  }
}

extension WorkoutSession: HKWorkoutSessionDelegate {
  nonisolated func workoutSession(_: HKWorkoutSession, didChangeTo _: HKWorkoutSessionState,
                                  from _: HKWorkoutSessionState, date _: Date) {}

  nonisolated func workoutSession(_: HKWorkoutSession, didFailWithError error: Error) {
    Logger(subsystem: "app.organicmaps.watch", category: "workout")
      .error("Workout failed: \(error.localizedDescription)")
  }
}
