# Wearables: feature specs

The behavior of the watch app's features, precise enough to maintain them, to catch regressions and
to reimplement them on another watch platform (Wear OS). The plan of the next ones is in
[WEARABLES_PLAN.md](WEARABLES_PLAN.md); the design of the whole in [WEARABLES.md](WEARABLES.md).

Each feature has one section, kept up to date with the code:

```
## <Feature>

What the user sees: the behavior in a few sentences.
Rules: each rule with its constant and why (a source, or "our choice" with the reason).
Core: the libs/wearable API that implements it (file, class, function).
watchOS: the bridge and the Swift layer (files), what is platform specific.
Wear OS: what the port needs (the core call, the platform pieces to write).
Tests: the unit tests that pin the rules (file, test names).
Regression checks: the steps in the watch simulator and what must be seen.
History: the commits that changed the behavior, newest first.
```

Contents: [Turn notices](#turn-notices), ["Then" turn](#then-turn),
[Arrival, stops and loops](#arrival-stops-and-loops), [Stops while navigating](#stops-while-navigating),
[Wrong way](#wrong-way), [Position on the route](#position-on-the-route),
[Rerouting](#rerouting), [Tracks and trails](#tracks-and-trails), [Back to start](#back-to-start),
[Compass button and map orientation](#compass-button-and-map-orientation), [Map marks](#map-marks),
[Workout route](#workout-route), [GPS simulator](#gps-simulator).

## Turn notices

What the user sees: two taps on the wrist for each turn, as the phone's two voice instructions: a
light one some hundreds of meters before it ("In 300 meters turn right") and the turn's own at it
(left, right or a generic maneuver). Only while on the route.

Rules:
- The approaching notice comes 35 s before the turn at the route's planned speed, clamped to 200–2000 m,
  plus the turn notice's lead. Source: Valhalla's early pre-transition alert (35 s).
- The turn notice comes 10 s before the turn, clamped on foot (and public transport, walked between its
  stops) to 30–50 m and in a vehicle to 40–250 m. Source: Valhalla's final alert (10 s, at least 40 m);
  the 30 m minimum on foot is our choice: with the saving GPS a position comes every 20 m, one of them
  must fall before the turn.
- The speed is the route's own to the turn (distance / the route's time to it), not the GPS speed, which
  is 0 at a stop and jumps after it; the GPS speed only when the route's time to the turn is under 1 s.
- A turn already closer than 170 m when it becomes the next one gets no approaching notice: its turn
  notice follows soon.
- Each turn is told at most once ahead and once at it. Turns without a maneuver and the destination are
  not told. Off the route nothing is told: the next turn is not the user's.
- Haptics (watchOS `WKHapticType`): approaching `.click`; turn `.navigationLeftTurn`,
  `.navigationRightTurn` by its side, else `.navigationGenericManeuver`. Turned off by the setting "Taps
  before turns".

Core: `libs/wearable/route_follower.*`: `RouteFollower::Update` gives `State::m_notice`
(`Notice::Approaching`, `Notice::Turn`); `GetNotice`, `GetLeadMeters`.

watchOS: `MWMWatchRouter` (`updateWithLocation:` maps the notice), `Navigator.playNotice`.

Wear OS: call `RouteFollower::Update` per position through JNI, map the notices to vibration patterns
(distinct left and right ones).

Tests: `route_follower_tests.cpp`: `RouteFollower_TurnNotices`, `RouteFollower_NoApproachingNoticeForCloseTurn`,
`RouteFollower_Guidance`; `guidance_simulation_tests.cpp`: every walk checks each turn is told at most
once ahead and once at it (`TestEachTurnOnce`).

Regression checks: in the simulator, a walking route with turns about 300 m apart, walked by
`xcrun simctl location <udid> start --speed=1.4`; one light tap and one turn tap per turn.

History: 334a862 (timing by the route's speed).

## "Then" turn

What the user sees: under the next turn, "Then" and the turn after it when it comes soon after.

Rules: shown when the turn after the next one is within 13 s at the route's speed or within the next
turn's lead distance, whichever is larger. Source: Valhalla joins two maneuvers within 13 s.

Core: `RouteFollower::State::m_thenTurn`, `m_thenPedestrianTurn`.

watchOS: `TurnPanel` in `NavigationViews.swift`.

Wear OS: the same state field.

Tests: `RouteFollower_Guidance` (the left turn told with the right one).

History: 334a862.

## Arrival, stops and loops

What the user sees: arriving at a stop, a tap and "Stop reached" for 4 s instead of the next turn, the
stop's letter gone from the map; arriving at the destination, a tap and the workout's summary.

Rules:
- A stop or the destination is reached when the position matched on the route passes it (as
  `RoutingSession::PassCheckpoints`, the destination within 20 m), or within 25 m of it in a straight
  line, also from another side than the route's. Source: Ferrostar's arrival by distance; 25 m is our
  choice (the GPS's error plus a few steps).
- Stops are passed in order; the route is matched only within the part up to the next stop.
- A loop (start and end within 50 m of each other) counts as finished by the straight line only after
  half of it, not at its start.
- Haptic `.success` for both.

Core: `RouteFollower::Update`: `State::m_stopReached`, `State::m_finished`, `State::m_completion`.

watchOS: `Navigator.didUpdate` (drops the first stop, the banner with `isStopReached`, the summary on
finish), `MapScreen` (`StatusPanel` "watch_stop_reached").

Wear OS: the same state; the banner and the summary in the app.

Tests: `RouteFollower_Stops`, `RouteFollower_StopFromAnotherSide`, `RouteFollower_FinishFromAnotherSide`,
`RouteFollower_LoopNotFinishedAtItsStart`; the simulated walks check `m_finished`.

Regression checks: a route with two stops; walk to the first one from the side: the banner, the letter
gone, guidance to the next one.

History: b5c3813 (banner), d865822 (by distance), a3795a9 (stops).

## Stops while navigating

What the user sees: while navigating, places on the map or in the lists do not change the route (no
"Route from", "Add stop", "Route to", no route to a bookmark or along a track); their card offers only
saving. A tap on a stop's letter offers to remove it (a red bin), to skip it; the route is rebuilt from
the position through the other stops and the guidance goes on.

Rules: to change the route otherwise, stop the navigation and plan again (the user's decision,
December 2026). Other navigators skip a stop the same way by hand (Google Maps "Remove next stop",
Garmin "Skip", Kurviger "Skip waypoints"); none skips automatically reliably.

Core: none beyond `RouteBuilder::Build` with the remaining checkpoints.

watchOS: `Navigator.canChangeRoute`, `canAddStop` (planning only), `removeStop`, `routePoint(near:)`;
`PlaceScreen.PlaceButtons` (save only while navigating, the bin for a route point, a lone button
centered); `ListScreens` (no "Route to" or "Follow" while navigating).

Wear OS: the same rules in its screens.

Tests: none in the core (UI rules); regression checks only.

Regression checks: start a route with two stops; tap a building: only the heart; tap a stop: the bin,
removing it rebuilds the route and the navigation goes on.

History: b5c3813.

## Wrong way

What the user sees: going back along the route, a tap and an orange "Turn around" instead of the next
turn, until going the route's way again.

Rules:
- The course is the GPS's when moving at 0.7 m/s or more, else from the positions 10 m or more apart.
- Against the route: the course more than 135° from the direction of the route's segment at the user, for
  3 positions in a row (our choice: a U-turn, not a bend of the way or the noise of a course).
- Also off the route within 50 m of it, by its nearest segment: the matching follows the route forward
  only and soon loses a user going back.
- Told once (`Notice::TurnAround`, haptic `.retry`) until the user goes the right way again.

Core: `RouteFollower::Update`: `State::m_wrongWay`, `Notice::TurnAround`; `GetCourse`.

watchOS: `Navigator.isWrongWay`, `MapScreen` (`StatusPanel` "watch_turn_around").

Wear OS: the same state.

Tests: `RouteFollower_WrongWay` (by the GPS course and by positions), `GuidanceSimulation_WalkingBack`;
the noisy walks check no false "turn around".

Regression checks: walk 50 m along a route, then back: "Turn around" after a few positions.

History: 8b91a10, a40cb4f.

## Position on the route

What the user sees: while navigating, the arrow on the route's line, pointing along it, when the GPS's
error explains the difference; elsewhere, where the user is.

Rules:
- On foot (and public transport): only within the fix's accuracy (at least 5 m) and at most 10 m, so that
  a path beside the route, on trails often a few meters away, is not hidden by the line (our choice; the
  phone does not snap walking).
- By bike and car: within the route's matching threshold (30 m, 50 m), as the phone.
- The arrow points along the route when the moving course is within 90° of it; going against or across
  it, along the course; standing, by the compass.
- Between the guidance's results, the last correction is kept for the new positions, not to jump.

Core: `RouteFollower::Update`: `State::m_shownPoint`, `m_snapped`, `m_routeBearing`.

watchOS: `MWMWatchNavigationState.shownCoordinate`, `Navigator.routeSnap`, `MapModel.setRouteSnap`,
`shownCoordinate`, `bearing`.

Wear OS: the same state; the offset kept between results.

Tests: `RouteFollower_SnapsWithinTheGpsError`, `GuidanceSimulation_PathBesideTheRoute` (a path 15 m
beside the route is never snapped), every simulated walk checks a shift of at most 10 m on foot.

Regression checks: walk along a route: the arrow on the line; walk 15 m beside it: the arrow off it.

History: 8b91a10, a40cb4f.

## Rerouting

What the user sees: off the route, "Off the route" with the distance back; after a few positions a new
route from the position through the remaining stops ("Recalculating").

Rules:
- Rebuilt after 3 positions in a row off the route (matched within the route's threshold: on foot 20 m,
  bike 30 m, car 50 m, or the fix's accuracy if larger), not while following a track.
- The pause after a rebuild ends: 10 s; after rebuilds in a row that found no route 30, 60, 120 s, and a
  next try only after 50 m of way (as Ferrostar backs off; our choice of the pauses). A build gives up
  after 30 s.
- By car the new route leaves in the direction of the last positions (the phone's `PositionAccumulator`:
  about 70 m of way), not back across the road with a U-turn. On foot and by bike no direction, as the
  phone.

Core: `RouteBuilder::Build(type, checkpoints, route, direction)`; the direction applied only when the
routing settings say so (`m_useDirectionForRouteBuilding`).

watchOS: `Navigator.didUpdate`, `rebuild(to:from:)`, `Constants.offRouteLimit`, `rebuildPauses`,
`retryMeters`; `MWMWatchRouter` feeds `routing::PositionAccumulator`.

Wear OS: the same rules; the backoff belongs to the app (it owns the background queue).

Tests: `GuidanceSimulation_DetourLeavesTheRoute` (a detour is taken as off the route), the noisy walks
(the drift never is). The backoff and the direction: regression checks only.

Regression checks: walk 100 m off a route: "Recalculating" once, a new route from the position.

History: 8b91a10, 668cb22 (30 s limit).

## Tracks and trails

What the user sees: a track or a trail is followed like a route: from its nearer end (or the tapped
point of a trail, in its direction or reversed), with a straight approach from the user, turn hints where
it bends, its heights.

Rules: as the phone's `routing::TrackRouter`; uncertain fixes (accuracy above the matching threshold) do
not move along a track, as `RoutingSession`; no rerouting along tracks.

Core: `RouteBuilder::BuildTrack`, `BuildTrailRoute`, `FindTrails`, `BuildTrail`.

watchOS: `Navigator.follow(track:...)`, trail previews in `MapScreen`.

Wear OS: the same core calls.

Tests: `RouteFollower_Track`, `trails_tests.cpp`.

History: 0c7e1b7, 53347c8.

## Back to start

What the user sees: during a workout (recording or navigating) more than 50 m from its start, "Back to
start": the same way back along the recorded positions, or the shortest route; the workout goes on and
ends there.

Rules: the way back starts at the recorded point nearest to the user among the last 50, not at the last
one; as the Compass app's Backtrack.

Core: `RouteBuilder::BuildTrack` (the same way) or `Build` (the shortest).

watchOS: `Navigator.backToStart(sameWay:)`, `canGoBackToStart`.

Wear OS: the same; the recorded positions kept by the app.

Tests: the core calls are covered by the track and route tests; regression checks for the choice.

History: eeaf11f.

## Compass button and map orientation

What the user sees: the position button is a compass needle (red north, white south, two tones each)
showing where the north is by the watch's compass, whichever way the map is turned.
- Map moved: a tap brings it back to the position.
- On the position, not navigating: a tap turns the map along the compass around the user (heading up),
  another back north up. Moving the map ends it.
- Navigating: the map turns by the way (the course, the compass when standing); a tap turns it north up,
  another back. Each navigation starts turned by the way.
- The Compass setting off: no compass at all (the sensor off), the button is the position's arrow, which
  turns only with the movement.

Rules:
- The map's heading changes only by 5° or more (fewer frames). A north up map is not turned by the
  compass; the position's arrow still is.
- Without a compass the needle shows the map's north.
- The arrow: the GPS course from 0.7 m/s, else the course of the last positions (10 m or the accuracy
  apart, kept 20 s), else the compass.

Core: none (the heading is passed to the renderer: `MWMWatchMap.setHeading`).

watchOS: `MapModel.tapPositionButton`, `isHeadingUp`, `isNorthUpNavigating`, `usesCompass`,
`northOnScreen`, `updateMapHeading`, `bearing`; `MapScreen.locationButton`, `CompassNeedle`;
`SettingsScreen` ("watch_compass").

Wear OS: the same states; the rotary input and the sensor manager's rotation vector for the heading.

Tests: none in the core; regression checks.

Regression checks: tap the button off the position, on it, again; walk west (`simctl location start`):
the map with the way up, the needle's red end to the right; navigating, tap: north up, tap: back.

History: 5fd9bd0, d89e94a, 90ab2c8, 28d0749.

## Map marks

What the user sees: the phone's bookmarks as discs in their color with a white rim over a soft shadow and
a white dot inside; places saved with the heart as pink discs with a white heart; the selected object
with a translucent halo; route points with their letters.

Rules (sizes in points of the watch): bookmark disc 7, heart disc 7.5 (pink 0xE8456B, the stored color
stays the phone's red), rim 1.5, shadow 45% black, blur 3, offset 1.2 down; halo 17 with a 2 edge;
route points 8 with their letter, the start of a route from the position a 3.5 ring. As Google Maps'
places (the user's choice).

Core: `libs/wearable/user_layer.*`: `MarkShape`, `UserFrame::Mark`, the radii.

watchOS: `WatchCanvas.mm` (`DrawUserFrame`, `AddHeart`).

Wear OS: the frame's marks are drawn by the platform canvas the same way.

Tests: `user_layer_tests.cpp`: `UserLayer_MarkShapes`, `UserLayer_Bookmarks`, `UserLayer_RoutePoints`.

History: d89e94a, 90ab2c8, fd5f02b.

## Workout route

What the user sees: every workout (a navigation or a recording) is saved to Health with its way, so
Fitness, Health and the apps reading Health (Strava) show it on a map; the distance done is counted
along the same positions.

Rules:
- A position is kept when its accuracy is 30 m or better (our choice: less accurate ones add their
  jitter to the distance and zigzags to the way; Apple's workout route sample keeps up to 50 m), when it
  is later than the last kept one, and when it is not a jump faster than the way of travel allows: on foot
  12 m/s, by bike 30 m/s, by car 70 m/s (our choice: above a sprinter, a descent, a highway). Positions
  closer than 1 s count as 1 s apart.
- A jump that 3 positions in a row confirm (each reachable from the one before) is where the user is:
  the way goes on from there, the jump not counted (a wrong first fix, a long tunnel).
- The distance is along the kept positions; the route saved has the same positions.
- The workout's activity: on foot hiking, by bike cycling, otherwise other; outdoor.
- The route is saved only when Health allows sharing workout routes (asked with the workouts, after the
  app's note); without it the workout is still kept by the app.

Core: `libs/wearable/workout_route.*`: `WorkoutRouteFilter::Add`, `GetDistanceMeters`,
`GetLastAddedMeters`.

watchOS: `MWMWatchWorkoutRoute` (`MWMWatchRouter.h`); `Navigator.update` (the distance, the positions
passed on), `WorkoutSession` (`HKWorkoutRouteBuilder.insertRouteData`, `finishRoute(with:)` after
`finishWorkout`, `HKSeriesType.workoutRoute()` in the shared types).

Wear OS: the same filter through JNI; the route as the exercise route of Health Services / Health
Connect.

Tests: `workout_route_tests.cpp`: `WorkoutRoute_SteadyWalk`, `WorkoutRoute_InaccurateAndLatePositions`,
`WorkoutRoute_OutlierDropped`, `WorkoutRoute_ConfirmedJump`, `WorkoutRoute_SpeedByWayOfTravel`,
`WorkoutRoute_Dropout`, `WorkoutRoute_SimulatedWalk` (1 km with drift and dropouts within 3%).

Regression checks: record a walk of about 140 m (`simctl location start`): the distance about 130–140 m;
with Health allowed, the workout in the Fitness app of the paired iPhone with its route on the map.

History: step 1 of the plan.

## GPS simulator

What it is: a development tool, not part of the app: fixes along a route or a line every 20 m (the
saving GPS) at the route's speed, with seeded drifting noise (a sine of 80–140 m period), dropouts and
detours to the side, to test guidance over whole routes.

Core: `libs/wearable/wearable_tests/gps_simulator.*` (`Simulate`, `GpsSimulation`, `Detour`).

Tests: `guidance_simulation_tests.cpp`; the real map walk with `OMIM_ROUTE_MAP=<path to an .mwm>`.

History: ceba0be.
