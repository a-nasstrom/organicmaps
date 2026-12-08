import HealthKit
import os

/// What the workout of a navigation measured so far, as the watch's workouts show it.
struct WorkoutMetrics: Equatable {
  var start: Date?
  /// Beats per minute, the latest.
  var heartRate: Double?
  var averageHeartRate: Double?
  var maxHeartRate: Double?
  var distanceMeters: Double?
  var steps: Int?
  var energyKcal: Double?
}

/// The user's body as Health keeps it, for the energy the watch does not measure; nothing when unknown.
struct BodyProfile: Equatable {
  var weightKg: Double?
  var ageYears: Double?
  var sex = WatchSex.unknown
  /// The latest the watch estimated on outdoor walks and runs, in ml/(kg·min).
  var vo2Max: Double?
}

/// Navigation on the watch runs as a workout, as the watch's own navigation apps do: watchOS keeps the
/// app running with the wrist down and the screen off, so positions keep coming and the taps before
/// turns reach the wrist. When Health allows it, the workout measures the heart rate, distance, steps
/// and energy and is saved there; the session runs without that.
@MainActor
final class WorkoutSession: NSObject, ObservableObject {
  @Published private(set) var metrics = WorkoutMetrics()
  /// Health allowed the workout to measure the heart rate, steps and energy.
  @Published private(set) var isMeasuring = false
  @Published private(set) var profile = BodyProfile()

  private let store = HKHealthStore()
  private var session: HKWorkoutSession?
  private var builder: HKLiveWorkoutBuilder?
  private let logger = Logger(subsystem: "app.organicmaps.watch", category: "workout")

  private static let readTypes: Set<HKObjectType> = [
    HKQuantityType(.heartRate), HKQuantityType(.distanceWalkingRunning), HKQuantityType(.distanceCycling),
    HKQuantityType(.stepCount), HKQuantityType(.activeEnergyBurned),
    // The body, for the energy estimated when it is not measured.
    HKQuantityType(.bodyMass), HKCharacteristicType(.dateOfBirth), HKCharacteristicType(.biologicalSex),
    // The cardio fitness shown in the summaries.
    HKQuantityType(.vo2Max),
  ]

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
      metrics = WorkoutMetrics(start: start)
      session.startActivity(with: start)
      // The session alone keeps the app running; the workout is measured only when Health allows it.
      store.requestAuthorization(toShare: [HKObjectType.workoutType()], read: Self.readTypes) { _, _ in
        Task { @MainActor in
          self.beginCollection(session: session, start: start)
          self.loadProfile()
        }
      }
    } catch {
      logger.error("Cannot start a workout: \(error.localizedDescription)")
    }
  }

  private func beginCollection(session: HKWorkoutSession, start: Date) {
    guard self.session === session,
          store.authorizationStatus(for: HKObjectType.workoutType()) == .sharingAuthorized else { return }
    let builder = session.associatedWorkoutBuilder()
    let dataSource = HKLiveWorkoutDataSource(healthStore: store, workoutConfiguration: session.workoutConfiguration)
    // Steps are not collected for hiking by default.
    dataSource.enableCollection(for: HKQuantityType(.stepCount), predicate: nil)
    builder.dataSource = dataSource
    builder.delegate = self
    self.builder = builder
    isMeasuring = true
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
    isMeasuring = false
    session.end()
    builder?.endCollection(withEnd: Date()) { [logger] _, _ in
      builder?.finishWorkout { _, error in
        if let error {
          logger.warning("Workout not saved: \(error.localizedDescription)")
        }
      }
    }
  }

  /// What Health allows to read of the user's body.
  override init() {
    super.init()
    // The summaries tell the zones by the age and the cardio fitness also without a workout running; nothing
    // is read before Health allows it.
    if HKHealthStore.isHealthDataAvailable() {
      loadProfile()
    }
  }

  private func loadProfile() {
    var profile = BodyProfile()
    if let birth = try? store.dateOfBirthComponents(), let date = Calendar.current.date(from: birth) {
      profile.ageYears = Date.now.timeIntervalSince(date) / (365.25 * 24 * 3600)
    }
    switch (try? store.biologicalSex())?.biologicalSex {
    case .female: profile.sex = .female
    case .male: profile.sex = .male
    default: break
    }
    self.profile = profile
    let query = HKSampleQuery(sampleType: HKQuantityType(.bodyMass), predicate: nil, limit: 1,
                              sortDescriptors: [NSSortDescriptor(key: HKSampleSortIdentifierEndDate,
                                                                 ascending: false)]) { _, samples, _ in
      let kilograms = (samples?.first as? HKQuantitySample)?.quantity.doubleValue(for: .gramUnit(with: .kilo))
      Task { @MainActor in self.profile.weightKg = kilograms }
    }
    store.execute(query)
    let vo2Max = HKSampleQuery(sampleType: HKQuantityType(.vo2Max), predicate: nil, limit: 1,
                               sortDescriptors: [NSSortDescriptor(key: HKSampleSortIdentifierEndDate,
                                                                  ascending: false)]) { _, samples, _ in
      let unit = HKUnit.literUnit(with: .milli).unitDivided(by: HKUnit.gramUnit(with: .kilo).unitMultiplied(by: .minute()))
      let value = (samples?.first as? HKQuantitySample)?.quantity.doubleValue(for: unit)
      Task { @MainActor in self.profile.vo2Max = value }
    }
    store.execute(vo2Max)
  }

  private func update(from builder: HKLiveWorkoutBuilder, types: Set<HKSampleType>) {
    guard builder === self.builder else { return }
    for case let type as HKQuantityType in types {
      guard let statistics = builder.statistics(for: type) else { continue }
      switch type {
      case HKQuantityType(.heartRate):
        let bpm = HKUnit.count().unitDivided(by: .minute())
        metrics.heartRate = statistics.mostRecentQuantity()?.doubleValue(for: bpm)
        metrics.averageHeartRate = statistics.averageQuantity()?.doubleValue(for: bpm)
        metrics.maxHeartRate = statistics.maximumQuantity()?.doubleValue(for: bpm)
      case HKQuantityType(.distanceWalkingRunning), HKQuantityType(.distanceCycling):
        metrics.distanceMeters = statistics.sumQuantity()?.doubleValue(for: .meter())
      case HKQuantityType(.stepCount):
        metrics.steps = statistics.sumQuantity().map { Int($0.doubleValue(for: .count())) }
      case HKQuantityType(.activeEnergyBurned):
        metrics.energyKcal = statistics.sumQuantity()?.doubleValue(for: .kilocalorie())
      default:
        break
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

extension WorkoutSession: HKLiveWorkoutBuilderDelegate {
  nonisolated func workoutBuilder(_ builder: HKLiveWorkoutBuilder, didCollectDataOf types: Set<HKSampleType>) {
    Task { @MainActor in self.update(from: builder, types: types) }
  }

  nonisolated func workoutBuilderDidCollectEvent(_: HKLiveWorkoutBuilder) {}
}
