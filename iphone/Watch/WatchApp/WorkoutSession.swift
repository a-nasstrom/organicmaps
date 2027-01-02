import CoreLocation
import HealthKit
import os
import SwiftUI

/// What the workout of a navigation measured so far, as the watch's workouts show it.
struct WorkoutMetrics: Equatable {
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

/// An outing as a workout of Health, when the user allows it: the heart rate, steps and energy are measured and saved
/// there, and every tap reaches the wrist with the screen off. Without the access there is no session: it would
/// measure for nothing and end the workout of another app. The background location (MapModel) keeps the app running
/// either way.
@MainActor
final class WorkoutSession: NSObject, ObservableObject {
  @Published private(set) var metrics = WorkoutMetrics()
  /// Health allowed the workout to measure the heart rate, steps and energy.
  @Published private(set) var isMeasuring = false
  @Published private(set) var profile = BodyProfile()
  /// The maximum heart rate the user set, beats a minute; 0 for the one of the age in Health.
  @Published var maxHeartRateSetting: Int {
    didSet { UserDefaults.standard.set(maxHeartRateSetting, forKey: Self.maxHeartRateKey) }
  }

  private static let maxHeartRateKey = "WatchMaxHeartRate"

  /// The maximum heart rate of the zones: the one set, or else the age's (Tanaka); nil without both.
  var maxHeartRate: Double? {
    maxHeartRateSetting > 0 ? Double(maxHeartRateSetting) : ageMaxHeartRate
  }

  /// By the age in Health, nil without it.
  var ageMaxHeartRate: Double? {
    profile.ageYears.map { WatchWorkoutAnalysis.maxHeartRate(age: $0) }
  }

  /// A heart rate in its zone's color, as the summaries' zones; nil without a maximum.
  func color(ofHeartRate heartRate: Double) -> Color? {
    maxHeartRate.map { HeartRateZones.color(of: heartRate, maxHeartRate: $0) }
  }

  /// The app's short note is shown before the system's Health request, as Apple asks: what the data is
  /// for, and that a request follows. Asked once per start of the app.
  @Published private(set) var isAskingHealth = false
  /// The system's Health request not answered yet (the note answered "Later"): the metrics offer to ask again.
  /// Once answered, the system does not ask again: the access is changed in Health on the iPhone.
  @Published private(set) var canAskHealth = false
  private var hasAskedHealth = false
  /// The outing under way, with a session or without; nil between outings.
  private var kind: WatchWorkoutKind?

  private let store = HKHealthStore()
  private var session: HKWorkoutSession? {
    didSet { WristTaps.hasSession = session != nil || prepared != nil }
  }

  private var builder: HKLiveWorkoutBuilder?
  /// The way of the workout, saved with it so that Fitness, Health and the apps reading Health show it.
  private var routeBuilder: HKWorkoutRouteBuilder?
  /// Saved: the workout and its route.
  private static let shareTypes: Set<HKSampleType> = [HKObjectType.workoutType(), HKSeriesType.workoutRoute()]
  private let logger = Logger(subsystem: "app.organicmaps.watch", category: "workout")

  private static let readTypes: Set<HKObjectType> = [
    HKQuantityType(.heartRate), HKQuantityType(.distanceWalkingRunning), HKQuantityType(.distanceCycling),
    HKQuantityType(.stepCount), HKQuantityType(.activeEnergyBurned),
    // The body, for the energy estimated when it is not measured.
    HKQuantityType(.bodyMass), HKCharacteristicType(.dateOfBirth), HKCharacteristicType(.biologicalSex),
    // The cardio fitness shown in the summaries.
    HKQuantityType(.vo2Max),
  ]

  /// Health may be written to: only then an outing is a workout.
  private var isAllowed: Bool {
    HKHealthStore.isHealthDataAvailable() &&
      store.authorizationStatus(for: HKObjectType.workoutType()) == .sharingAuthorized
  }

  /// The workout's id, its summary's and the one it is saved to Health with: it is deleted there by it.
  private(set) var workoutId = UUID()
  /// Each heart rate measured, beats per minute: the app's workout journals it.
  var onHeartRate: ((Double) -> Void)?
  /// Health's session paused (true) or resumed from outside the app, by the system's controls or Siri: the user's,
  /// kept and told rather than undone (review 5, P2-4).
  var onPausedOutside: ((Bool) -> Void)?
  /// The way of a recovered workout so far, for the route of Health's session taken back: copied as the recovery
  /// begins, as the app's workout may be gone (saved at once) before Health answers.
  private var recoveredRoute: [CLLocation] = []
  /// Health's session a killed app left is asked for once.
  private var hasRecovered = false
  /// Asked for, the answer not come yet.
  private var isRecovering = false
  /// What the user chose for the recovered workout before Health's session came back: done to it then, saved with
  /// the end the core gave it.
  private enum RecoveredOutcome { case save(Date, UUID), discard }
  private var recoveredOutcome: RecoveredOutcome?
  /// Not measured yet: on the approach to a route's start.
  private var waitsToCollect = false

  /// Counted down to: the sensors warm up.
  private var prepared: HKWorkoutSession? {
    didSet { WristTaps.hasSession = session != nil || prepared != nil }
  }

  /// Before the start: the session `start` goes on with.
  func prepare(for kind: WatchWorkoutKind) {
    guard WorkoutRules.beginsSession(isAllowed: isAllowed, isRunning: session != nil || prepared != nil) else {
      return
    }
    prepared = try? makeSession(for: kind)
    prepared?.prepare()
  }

  /// No workout began after all, or it took the session over.
  func endPrepared() {
    prepared?.end()
    prepared = nil
  }

  private func makeSession(for kind: WatchWorkoutKind) throws -> HKWorkoutSession {
    let configuration = HKWorkoutConfiguration()
    configuration.activityType = Self.activityType(of: kind)
    configuration.locationType = .outdoor
    return try HKWorkoutSession(healthStore: store, configuration: configuration)
  }

  /// With `collecting` false nothing is measured yet, as on the approach to a route's start: from
  /// `beginCollecting()`.
  func start(for kind: WatchWorkoutKind, collecting: Bool = true) {
    guard self.kind == nil else { return }
    self.kind = kind
    wantsPaused = false
    untoldPauses = []
    waitsToCollect = !collecting
    canAskHealth = false
    metrics = WorkoutMetrics()
    beginSession(from: Date(), way: [])
    guard HKHealthStore.isHealthDataAvailable() else { return }
    store.getRequestStatusForAuthorization(toShare: Self.shareTypes, read: Self.readTypes) { status, _ in
      Task { @MainActor in
        guard self.kind != nil else { return }
        self.canAskHealth = status == .shouldRequest
        if self.canAskHealth, !self.hasAskedHealth {
          self.isAskingHealth = true
        }
      }
    }
  }

  /// Health's session for the outing under way, when it may be: its workout is counted from `start`, with the way and
  /// the pauses until now.
  private func beginSession(from start: Date, way: [CLLocation]) {
    guard let kind, WorkoutRules.beginsSession(isAllowed: isAllowed, isRunning: session != nil) else { return }
    if prepared?.workoutConfiguration.activityType != Self.activityType(of: kind) {
      endPrepared()
    }
    do {
      let session = try prepared ?? makeSession(for: kind)
      session.delegate = self
      self.session = session
      prepared = nil
      requestedState = nil
      session.startActivity(with: Date())
      if !waitsToCollect {
        beginCollection(session: session, start: start, way: way)
      }
    } catch {
      logger.error("Cannot start a workout: \(error.localizedDescription)")
    }
  }

  static func activityType(of kind: WatchWorkoutKind) -> HKWorkoutActivityType {
    switch kind {
    case .walk: .walking
    case .ride: .cycling
    @unknown default: .walking
    }
  }

  /// The start's access question is answered, the system's too (run report W7): the app's workout begins anew if it
  /// went nowhere yet.
  var onAccessAnswered: (() -> Void)?
  /// When the app's workout began and its way until now, for Health's allowed on the way to take them in.
  var workoutStart: (() -> Date?)?
  var workoutWay: (() -> [CLLocation])?

  /// The user read the note: the system asks for Health access, then the outing is a workout if allowed.
  func answerHealth(allow: Bool) {
    isAskingHealth = false
    hasAskedHealth = true
    guard kind != nil else { return }
    guard allow else {
      onAccessAnswered?()
      return
    }
    store.requestAuthorization(toShare: Self.shareTypes, read: Self.readTypes) { _, _ in
      Task { @MainActor in
        self.canAskHealth = false
        self.loadProfile()
        // The outing may be over by the answer.
        guard self.kind != nil else { return }
        self.onAccessAnswered?()
        self.beginSession(from: self.workoutStart?() ?? Date(), way: self.workoutWay?() ?? [])
      }
    }
  }

  /// Asks for Health again, by the app's note and the system's request, during the outing.
  func askHealth() {
    guard canAskHealth, kind != nil else { return }
    isAskingHealth = true
  }

  /// The workout measured from now on, after the approach to the route's start.
  func beginCollecting() {
    guard waitsToCollect else { return }
    waitsToCollect = false
    metrics = WorkoutMetrics()
    if let session {
      beginCollection(session: session, start: Date(), way: [])
    }
  }

  private func beginCollection(session: HKWorkoutSession, start: Date, way: [CLLocation]) {
    let builder = measure(session, way: way)
    // A pause that goes on is the session's own from now.
    let pauses = untoldPauses.filter { $0.1 >= start } + (wantsPaused ? [(.resume, Date())] : [])
    untoldPauses = []
    builder.beginCollection(withStart: start) { [logger] _, error in
      if let error {
        logger.warning("Workout collection did not start: \(error.localizedDescription)")
      }
      guard !pauses.isEmpty else { return }
      Task { @MainActor in self.tell(pauses, to: builder) }
    }
  }

  /// The sensors' data go to the session's builder, the way to a route's, with what was walked before.
  private func measure(_ session: HKWorkoutSession, way: [CLLocation]) -> HKLiveWorkoutBuilder {
    let builder = session.associatedWorkoutBuilder()
    let dataSource = HKLiveWorkoutDataSource(healthStore: store, workoutConfiguration: session.workoutConfiguration)
    // Steps, as the walk's pages show them, whatever the activity collects by default.
    dataSource.enableCollection(for: HKQuantityType(.stepCount), predicate: nil)
    builder.dataSource = dataSource
    builder.delegate = self
    self.builder = builder
    isMeasuring = true
    if store.authorizationStatus(for: HKSeriesType.workoutRoute()) == .sharingAuthorized {
      routeBuilder = HKWorkoutRouteBuilder(healthStore: store, device: nil)
      addRoute(way)
    }
    return builder
  }

  /// A position of the way (one kept by the core's WorkoutRouteFilter), for the route saved with the workout.
  func addRoute(_ location: CLLocation) {
    addRoute([location])
  }

  private func addRoute(_ way: [CLLocation]) {
    guard !way.isEmpty else { return }
    routeBuilder?.insertRouteData(way) { [logger] _, error in
      if let error {
        logger.warning("Route positions not added: \(error.localizedDescription)")
      }
    }
  }

  /// Whether Health's session should stand: it follows from the state it is in, now or when it changes (a recovered one
  /// comes back running or paused, a pause asked for is under way), never resumed while running (watchos-2 N2: "Unable
  /// to perform 'resume' from current state 'Running'"), as Wear OS's exercise.
  private var wantsPaused = false
  /// When Health's session was last asked to pause.
  private var pausedAt: Date?
  /// The state the app last asked Health's session for: a change to another is not the app's.
  private var requestedState: HKWorkoutSessionState?
  /// The pauses and resumes in turn while nothing was measured, for a session allowed on the way.
  private var untoldPauses: [(HKWorkoutEventType, Date)] = []

  /// Auto-pause: the workout's time and Health's stop while the user stands. `since`: the pause began earlier, as the
  /// app's workout dates it (a stop settled late): its time until now is told to Health's builder as a pause and a
  /// resume, before the session's own pause from now, so that each resume follows one pause (review 7 P2) and Health's
  /// time agrees with the summary's.
  func pause(since start: Date? = nil) {
    if let start {
      addPause(from: start, to: Date())
    }
    let now = Date()
    pausedAt = now
    wantsPaused = true
    if builder == nil {
      untoldPauses.append((.pause, now))
    }
    reconcilePause()
  }

  /// A stop Health's session ran through (a pause settled only at its resume): told to its builder as a pause and a
  /// resume at the core's dates.
  func addPause(from start: Date, to end: Date) {
    addEvents([(.pause, start), (.resume, end)])
  }

  /// A pair of Health's events, the first more than a second before the second.
  private func addEvents(_ pair: [(HKWorkoutEventType, Date)]) {
    guard pair.count == 2, pair[0].1 < pair[1].1.addingTimeInterval(-1) else { return }
    if let builder {
      tell(pair, to: builder)
    } else {
      untoldPauses += pair
    }
  }

  private func tell(_ pauses: [(HKWorkoutEventType, Date)], to builder: HKLiveWorkoutBuilder) {
    let events = pauses.map { type, date in
      HKWorkoutEvent(type: type, dateInterval: DateInterval(start: date, duration: 0), metadata: nil)
    }
    builder.addWorkoutEvents(events) { [logger] _, error in
      if let error {
        logger.warning("Pauses not dated back: \(error.localizedDescription)")
      }
    }
  }

  /// `since`: the workout went on earlier, as the app's workout dates it (a vehicle's end, review 9 P1-1): its time
  /// until now is told to Health's builder as a resume and a pause, before the session's own resume from now.
  func resume(since start: Date? = nil) {
    if let start {
      // Not before the session's own pause: a stop told late may be left before it was told, and Health wants its events
      // in turn (review 9 P2).
      addEvents([(.resume, max(start, pausedAt?.addingTimeInterval(1) ?? start)), (.pause, Date())])
    }
    wantsPaused = false
    if builder == nil {
      untoldPauses.append((.resume, Date()))
    }
    reconcilePause()
  }

  private func reconcilePause() {
    guard let session else { return }
    if wantsPaused, session.state == .running {
      requestedState = .paused
      session.pause()
    } else if !wantsPaused, session.state == .paused {
      requestedState = .running
      session.resume()
    }
  }

  /// Health's session changed state: a pause or a resume the app did not ask for, from running or paused, is the
  /// user's and is kept; any other change (a session that came to run after a pause was asked) makes the app's wish
  /// true.
  private func didChange(to state: HKWorkoutSessionState, from previous: HKWorkoutSessionState) {
    let isAsked = state == requestedState
    if isAsked {
      requestedState = nil
    }
    let isOutside = !isAsked && [HKWorkoutSessionState.running, .paused].contains(previous) &&
      [HKWorkoutSessionState.running, .paused].contains(state) && (state == .paused) != wantsPaused
    if isOutside {
      wantsPaused = state == .paused
      onPausedOutside?(wantsPaused)
    } else {
      reconcilePause()
    }
  }

  /// Ends Health's workout at `end`: the core's end (WatchWorkout.endDate), where a pause began when it was ended
  /// while paused, as the summary shows and Wear saves.
  func stop(at end: Date) {
    let id = workoutId
    workoutId = UUID()
    endOuting()
    guard let session else {
      // A recovered workout saved before Health's session came back: saved when it comes.
      if isRecovering {
        recoveredOutcome = .save(end, id)
      }
      return
    }
    finish(session, id: id, at: end)
  }

  private func endOuting() {
    kind = nil
    waitsToCollect = false
    isAskingHealth = false
    untoldPauses = []
  }

  /// A workout being ended, from the app's stop until it is in Health. It holds the session: the builder's reference to
  /// it is weak, and a session nobody holds never tells that it has ended (watchos-2 N3).
  private final class Ending {
    let id: UUID
    let session: HKWorkoutSession
    let builder: HKLiveWorkoutBuilder
    let routeBuilder: HKWorkoutRouteBuilder?
    let end: Date
    var isSaving = false
    /// Deleted by the user meanwhile.
    var isDeleted = false
    /// Signaled when all is done.
    let done = DispatchSemaphore(value: 0)

    init(id: UUID, session: HKWorkoutSession, builder: HKLiveWorkoutBuilder, routeBuilder: HKWorkoutRouteBuilder?,
         end: Date) {
      self.id = id
      self.session = session
      self.builder = builder
      self.routeBuilder = routeBuilder
      self.end = end
    }
  }

  private var endings: [UUID: Ending] = [:]
  /// The session tells that it has ended in milliseconds; without it the workout is saved after this.
  private static let endTimeout: TimeInterval = 10

  /// The order: 1. the session is asked to end, the sensors stop; 2. it has ended (`didEnd`); 3. `save`: the builder's
  /// collection ends at `end`, then the workout and its route are saved, or thrown away when deleted meanwhile. Not
  /// saved before 2: "Unable to finish a workout that is not currently ended" (run report W5).
  private func finish(_ session: HKWorkoutSession, id: UUID, at end: Date) {
    let builder = builder
    let routeBuilder = routeBuilder
    self.session = nil
    self.builder = nil
    self.routeBuilder = nil
    isMeasuring = false
    guard let builder else {
      log(id, "stopped, not measured: nothing to save")
      if session.state != .ended {
        session.end()
      }
      return
    }
    log(id, "stopped, its end \(end.formatted(date: .omitted, time: .standard))")
    let ending = Ending(id: id, session: session, builder: builder, routeBuilder: routeBuilder, end: end)
    endings[id] = ending
    stayAwake(for: ending)
    if session.state == .ended {
      didEnd(ending)
      return
    }
    session.end()
    Task {
      try? await Task.sleep(for: .seconds(Self.endTimeout))
      if !ending.isSaving {
        logger.warning("The workout's session did not tell its end")
        didEnd(ending)
      }
    }
  }

  /// The outing kept the app running with the wrist down; once it has ended, this does until the workout is saved.
  private func stayAwake(for ending: Ending) {
    let done = ending.done
    let timeout = 2 * Self.endTimeout
    ProcessInfo.processInfo.performExpiringActivity(withReason: "Saving a workout") { isExpired in
      if isExpired {
        done.signal()
      } else {
        _ = done.wait(timeout: .now() + timeout)
      }
    }
  }

  private func didEnd(_ ending: Ending) {
    guard !ending.isSaving else { return }
    ending.isSaving = true
    log(ending.id, "session ended")
    Task {
      await save(ending)
      endings[ending.id] = nil
      ending.done.signal()
    }
  }

  private func save(_ ending: Ending) async {
    let id = ending.id
    let builder = ending.builder
    let metadata = [HKMetadataKeyExternalUUID: id.uuidString]
    if !ending.isDeleted {
      do {
        try await builder.addMetadata(metadata)
      } catch {
        logger.warning("Workout saved without its id, not to be deleted by it: \(error.localizedDescription)")
      }
      do {
        // Not before the collection began: Health may have been allowed late.
        try await builder.endCollection(at: max(ending.end, builder.startDate ?? ending.end))
      } catch {
        // The collection may have ended with the session: finishing tells.
        logger.warning("Workout collection did not end: \(error.localizedDescription)")
      }
    }
    if ending.isDeleted {
      builder.discardWorkout()
      log(id, "deleted before it was saved: discarded")
      return
    }
    do {
      let workout = try await builder.finishWorkout()
      if let workout {
        log(id, "saved to Health, \(workout.startDate.formatted(date: .omitted, time: .standard))–" +
          workout.endDate.formatted(date: .omitted, time: .standard))
        try await ending.routeBuilder?.finishRoute(with: workout, metadata: metadata)
      } else {
        log(id, "saved to Health, the watch locked")
      }
    } catch {
      logger.error("Workout or its route not saved: \(error.localizedDescription)")
      // Nothing is collected after the stop, whatever failed.
      builder.dataSource = nil
    }
    if ending.isDeleted {
      await deleteSaved(id)
    }
  }

  /// The user deleted the workout: not saved when it is still ending, else deleted from Health with its route. Those
  /// saved by an earlier version carry no id and stay.
  func delete(_ id: UUID) {
    if let ending = endings[id] {
      log(id, "deleted while it is saved")
      ending.isDeleted = true
    } else if case .save(_, id) = recoveredOutcome {
      recoveredOutcome = .discard
    } else {
      Task { await deleteSaved(id) }
    }
  }

  private func deleteSaved(_ id: UUID) async {
    guard HKHealthStore.isHealthDataAvailable() else { return }
    let predicate = HKQuery.predicateForObjects(withMetadataKey: HKMetadataKeyExternalUUID,
                                                allowedValues: [id.uuidString])
    for type in Self.shareTypes where store.authorizationStatus(for: type) == .sharingAuthorized {
      do {
        let count = try await store.deleteObjects(of: type, predicate: predicate)
        log(id, "deleted from Health: \(count) of \(type.identifier)")
      } catch {
        logger.warning("Not deleted from Health: \(error.localizedDescription)")
      }
    }
  }

  /// A step of a workout's end, to follow in the log beside `healthd`'s.
  private func log(_ id: UUID, _ step: String) {
    logger.notice("Workout \(id.uuidString.prefix(8), privacy: .public): \(step, privacy: .public)")
  }

  // MARK: Recovery after a kill

  /// Health's session the killed app left (HKHealthStore.recoverActiveWorkoutSession), taken back paused, with its
  /// builder collecting again: the app's workout is recovered from its journal meanwhile. After a reboot there is
  /// none. From the launch and from WKApplicationDelegate.handleActiveWorkoutRecovery, once.
  func recoverHealth(route: [CLLocation]) {
    guard !hasRecovered, HKHealthStore.isHealthDataAvailable() else { return }
    hasRecovered = true
    recoveredRoute = route
    isRecovering = true
    store.recoverActiveWorkoutSession { session, error in
      Task { @MainActor in
        self.isRecovering = false
        defer { self.recoveredOutcome = nil }
        if let error {
          self.logger.warning("No workout to recover: \(error.localizedDescription)")
        }
        guard let session else { return }
        self.adopt(session)
      }
    }
  }

  private func adopt(_ session: HKWorkoutSession) {
    // A new one began before the answer came, or Health is not allowed any more: the old one only ends.
    guard self.session == nil, isAllowed else {
      endUnsaved(session)
      return
    }
    logger.info("Workout session recovered")
    session.delegate = self
    self.session = session
    wantsPaused = false
    requestedState = nil
    metrics = WorkoutMetrics()
    // The route of the killed process is gone with it: anew from the journal's positions.
    _ = measure(session, way: recoveredRoute)
    switch recoveredOutcome {
    case .save(let end, let id):
      finish(session, id: id, at: end)
    case .discard:
      discard()
    case nil:
      // Until the user answers, as the app's workout.
      pause()
    }
  }

  /// Health's session a killed app left without a journal to recover (a route's approach not counted, a journal not
  /// readable): ended unsaved, so that the next workout does not run on it, paused and of the wrong kind.
  func endOrphanedSession() {
    guard !hasRecovered, HKHealthStore.isHealthDataAvailable() else { return }
    hasRecovered = true
    store.recoverActiveWorkoutSession { session, _ in
      Task { @MainActor in
        guard let session, session !== self.session, session !== self.prepared else { return }
        self.logger.info("Workout session of a killed app without a journal ended")
        self.endUnsaved(session)
      }
    }
  }

  /// A session not taken back ends, and what its builder collected is thrown away with it (review 2 R3-12).
  private func endUnsaved(_ session: HKWorkoutSession) {
    session.end()
    if store.authorizationStatus(for: HKObjectType.workoutType()) == .sharingAuthorized {
      session.associatedWorkoutBuilder().discardWorkout()
    }
  }

  /// The recovered workout goes on: Health's session taken back, or a new one after a reboot.
  func continueRecovered(kind: WatchWorkoutKind, collecting: Bool) {
    if session != nil {
      self.kind = kind
      resume()
    } else {
      start(for: kind, collecting: collecting)
    }
  }

  /// The recovered workout is deleted: Health's session ends without saving.
  func discard() {
    endOuting()
    guard let session else {
      if isRecovering {
        recoveredOutcome = .discard
      } else {
        // Ended by the system before the answer, and saved then.
        delete(workoutId)
      }
      return
    }
    log(workoutId, "discarded")
    workoutId = UUID()
    let builder = builder
    self.session = nil
    self.builder = nil
    routeBuilder = nil
    isMeasuring = false
    if session.state != .ended {
      session.end()
    }
    builder?.discardWorkout()
  }

  /// What Health allows to read of the user's body.
  override init() {
    maxHeartRateSetting = UserDefaults.standard.integer(forKey: Self.maxHeartRateKey)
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

  /// Ended as the app asked: saved now. Ended, or failed and ended, without `stop()`: let go of, or `start()` would do
  /// nothing until the app starts again.
  private func sessionEnded(_ session: HKWorkoutSession, at date: Date, error: Error?) {
    if let ending = endings.values.first(where: { $0.session === session }) {
      if session.state == .ended {
        didEnd(ending)
      }
      return
    }
    // Already let go of by `stop()`.
    guard session === self.session else { return }
    if let error {
      logger.error("Workout failed: \(error.localizedDescription)")
      // Still running: kept.
      guard session.state == .ended || session.state == .stopped else { return }
    } else {
      logger.warning("Workout ended by the system")
    }
    finish(session, id: workoutId, at: date)
    // From now on as without the access. What was measured stays for the summary.
    metrics.heartRate = nil
  }

  private func update(from builder: HKLiveWorkoutBuilder, types: Set<HKSampleType>) {
    guard builder === self.builder else { return }
    for case let type as HKQuantityType in types {
      guard let statistics = builder.statistics(for: type) else { continue }
      switch type {
      case HKQuantityType(.heartRate):
        let bpm = HKUnit.count().unitDivided(by: .minute())
        metrics.heartRate = statistics.mostRecentQuantity()?.doubleValue(for: bpm)
        if let heartRate = metrics.heartRate {
          onHeartRate?(heartRate)
        }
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
  nonisolated func workoutSession(_ session: HKWorkoutSession, didChangeTo state: HKWorkoutSessionState,
                                  from previous: HKWorkoutSessionState, date: Date) {
    guard state == .stopped || state == .ended else {
      Task { @MainActor in
        if session === self.session {
          self.didChange(to: state, from: previous)
        }
      }
      return
    }
    Task { @MainActor in self.sessionEnded(session, at: date, error: nil) }
  }

  nonisolated func workoutSession(_ session: HKWorkoutSession, didFailWithError error: Error) {
    Task { @MainActor in self.sessionEnded(session, at: Date(), error: error) }
  }
}

extension WorkoutSession: HKLiveWorkoutBuilderDelegate {
  nonisolated func workoutBuilder(_ builder: HKLiveWorkoutBuilder, didCollectDataOf types: Set<HKSampleType>) {
    Task { @MainActor in self.update(from: builder, types: types) }
  }

  nonisolated func workoutBuilderDidCollectEvent(_: HKLiveWorkoutBuilder) {}
}

/// The app's note before a system's request for access (Health, the location, the motion): what it is for and
/// what comes next, in a few lines rather than the system's screens alone. Answered by its buttons: without
/// the access the app goes on without what it gives.
struct AccessNote: View {
  let image: String
  let color: Color
  let title: String
  let text: String
  let answer: (Bool) -> Void

  var body: some View {
    QuestionScreen(image: image, color: color, title: title, text: text) {
      AnswerButton(title: L("continue_button"), kind: .main) { answer(true) }
      AnswerButton(title: L("later")) { answer(false) }
    }
  }
}
