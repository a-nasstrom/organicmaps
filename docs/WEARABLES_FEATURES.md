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
[Off the route](#off-the-route), [Rerouting](#rerouting), [Approach to the start](#approach-to-the-start), [Tracks and trails](#tracks-and-trails), [The main menu](#the-main-menu), [Cards](#cards), [Back to start](#back-to-start),
[Compass button and map orientation](#compass-button-and-map-orientation), [Smooth movement](#smooth-movement),
[Always On](#always-on), [Countdown before the start](#countdown-before-the-start), [Ready to go](#ready-to-go), [Hands-free shortcuts](#hands-free-shortcuts),
[From the watch face and a tile](#from-the-watch-face-and-a-tile), [Metric pages](#metric-pages),
[Ahead](#ahead), [Personal time on the route](#personal-time-on-the-route), [Voice instructions](#voice-instructions),
[Finish after sunset](#finish-after-sunset), [Route chevrons](#route-chevrons),
[Auto-pause, laps, short workouts](#auto-pause-laps-short-workouts), [Height and climb](#height-and-climb),
[Other ways](#other-ways), [Round trip variants](#round-trip-variants), [A route by points](#a-route-by-points),
[The ends of a planned route](#the-ends-of-a-planned-route),
[Map marks](#map-marks), [The map's look](#the-maps-look), [The map of an outing](#the-map-of-an-outing), [Ring of scale](#ring-of-scale), [Picking a point](#picking-a-point), [Bookmark lists](#bookmark-lists), [The phone's route](#the-phones-route),
[Workout route](#workout-route), [GPS simulator](#gps-simulator).

## Turn notices

What the user sees: two taps on the wrist for each turn, as the phone's two voice instructions: a
light one some hundreds of meters before it ("In 300 meters turn right") and the turn's own at it
(left, right or a generic maneuver). Only while on the route.

Rules:
- The approaching notice comes 35 s before the turn at the route's planned speed, clamped to 200–2000 m,
  plus the turn notice's lead. Source: Valhalla's early pre-transition alert (35 s).
- The turn notice comes 10 s before the turn, clamped on foot to 30–50 m and by bicycle to 40–250 m. Source: Valhalla's final alert (10 s, at least 40 m);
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
- A tap never cuts off one as important or more: it comes 0.3 s after it (`screen::GetTapDelay`). The most important
  first: the next turn (before it, at it, "turn around"; the start of an outing too, as the first turn's comes right
  after it); the route (off it, back on it, its start, a stop, the arrival); the rest (a place ahead, the sunset, a lap,
  a mark, a pause, the countdown's numbers). Of those that wait, the most important is kept, of equal ones the last; the
  others are left out, as each has its card. An answer to a finger on the map is left out while another tap plays. Apple
  does not document how long its haptics last: 1 s is taken for a turn's, 0.6 s for the others.
- With "Taps before turns" off, a stop reached and the arrival are still told, as are the workout's own taps.
- The watch's own state is out of the app's reach: no public API tells Silent Mode, Haptics off in Sounds &
  Haptics, or a Focus (`WKInterfaceDevice.play` has no result). Apple's guide: in Silent Mode the haptic still
  comes and only its sound is muted; how Haptics off or a Focus treat an app's haptics is not documented.
  So nothing depends on a tap being felt: the next turn and the guidance's states are always on the screen
  (and on the Always On screen). No hint about it in the settings (the user's call: plain enough). Sources: developer.apple.com `WKInterfaceDevice/play(_:)`, Apple developer
  forums 131246 (a haptic plays with its sound, silent when the watch is), Apple Watch User Guide (Silent,
  Theater, Do Not Disturb, Focus; Maps: sounds don't play in Silent Mode).

Core: `libs/wearable/route_follower.*`: `RouteFollower::Update` gives `State::m_notice`
(`Notice::Approaching`, `Notice::Turn`); `GetNotice`, `GetLeadMeters`.

watchOS: `MWMWatchRouter` (`updateWithLocation:` maps the notice), `Navigator.playNotice`; `WristTaps`: every tap of
the app goes through it, a line in the log each (category `taps`).

Wear OS: `Guide.tell`, `TurnTaps`: the notices as vibration patterns (distinct left and right ones); the order of the
taps is seen in `adb shell dumpsys vibrator_manager` (none of ours `cancelled_superseded`). They are vibrations of an
alarm (`USAGE_ALARM`): without a usage the system takes the short ones for an answer to a touch, silent with touch
vibration off or while the battery is saved. Only the answer to a finger on the map (`picked`) is one. "Do not
disturb" and the bedtime mode let alarms through, so our taps come there; "Total silence" and the theater mode mute
everything, ours too (`ignored_app_ops` in that journal): before reading it look at `settings get global zen_mode` (0).

Tests: `navigation_screen_tests.cpp`: `NavigationScreen_ATapNeverCutsOffAMoreImportantOne`; `TurnTapsTest.kt`;
`route_follower_tests.cpp`: `RouteFollower_TurnNotices`, `RouteFollower_NoApproachingNoticeForCloseTurn`,
`RouteFollower_Guidance`; `guidance_simulation_tests.cpp`: every walk checks each turn is told at most
once ahead and once at it (`TestEachTurnOnce`).

Regression checks: in the simulator, a walking route with turns about 300 m apart, walked by
`xcrun simctl location <udid> start --speed=1.4`; one light tap and one turn tap per turn.

History: 334a862 (timing by the route's speed).

## "Then" turn

What the user sees: the turn after the next one, small at the end of the next turn's line, when it comes soon
after.

Rules: shown when the turn after the next one is within 13 s at the route's speed or within the next
turn's lead distance, whichever is larger. Source: Valhalla joins two maneuvers within 13 s.

Core: `RouteFollower::State::m_thenTurn`, `m_thenPedestrianTurn`.

watchOS: not shown on the map since the side panel (the owner's choice: nothing else in it); the voice tells it.

Wear OS: the same state field; the rows thin, as the round screens are smaller still.

Tests: `RouteFollower_Guidance` (the left turn told with the right one).

History: 334a862; one-line panels after step 6; the side panel in stage H.

## The side panel

What the user sees: during an outing (a recording, a route followed, the phone's navigation) a near-black panel on
the left of the map. From the top: the heart rate, or the sign of a lost position or a pause in its place; the next
turn, a bare thick arrow over its distance, both larger and brighter when it is near or just told; the average
speed, the largest text of the screen, with its unit; two warm lines, the climb and the distance left, each beside its
sign. One pale line parts the panel from the map; the progress along the route fills it from the bottom, brighter
than the route. A tap opens the outing's
[cards](#cards), with the phone's route the menu. One notice at a time is told over the map's part, in a capsule as wide
as its words, in the middle.

Rules: the core's, one for both watches: which numbers, the panel's width, the notice of those that wait.
- On Wear OS every row ends at the line on the right (the owner's choice of 2026-12-23), 3% of the screen's width from it
  and at least as far from the screen's edge; a sign is on the right of its number, where it stays as the digits change,
  the speed's unit under it.
- On Wear OS the heart rate and the signs of a pause, an automatic one and a lost position have one place and one weight:
  another state changes the sign and the number's brightness.
- On Wear OS the panel is a grid of seven rows, each always at its own height (the owner's choice of 2026-12-24), on a
  route and free: the state, the sign (a turn, off the route), the distance to it, the large number, its unit, the
  climb, the distance or the arrival. A row with nothing to show stays empty, no other moves into its place.
- On the Apple Watch every row stays in the middle (the owner's choice of the same day), at least 5% of the screen's
  width free on the left, 4% before the line, a sign on the left of its number; the last row is above the corner's curve
  on every size.
- The large number is never squeezed: one that does not fit is smaller, by how many digits it has; a distance always has
  the size of three.
- On the way to a route's start the distance left is to it: the start's flag beside it.
- One panel for a walk and a ride, for now (the owner's choice of 2026-12-23). Without a route the lines are the climb and
  the distance done. Along the phone's route, not measured on the watch, the large number is the distance left, the lines
  the climb left and the arrival.
- The distance to the finish is there once: with the finish as the next turn it is under the flag and the arrival is in
  the line. Where the large number is that distance, the flag is alone.
- Two lines on every screen; where only one is known, on the Apple Watch it is larger under its sign.
- The speed is whole from 10 up, with one decimal below; the arrival has no AM, PM or "+1", which do not fit.
- The large number is dimmed while it is not of now: the position lost, a pause.
- A pause that may be the GPS's has the lost position's sign alone; "Waiting for GPS" comes once it is lost.
- The heart is in its zone's color, as the zones count from the known maximum.
- While a route is built or shown before the start during an outing, or a [card](#the-one-card-over-the-map) lies over
  the map (a trail, a point chosen or asked for), the panel would be empty or under the card: it gives way to the mark
  of the [minimal panel](#the-minimal-panel), beside the clock, whatever the setting, and the map has the whole
  width (`PanelShow::Mark`). After the start or the cross the chosen panel is back. It slides out and in as the followed
  position goes to its new place; what was in the middle of a map left there goes aside with the panel that comes, so
  that the user is not under it. At once with reduced motion.
- The phone's route taken over starts by itself in a moment: the panel stays, the card of its building beside it.
- A place looked at covers nothing of the panel, its card is beside it, so is the one of a watch without maps. A route
  being planned without a recording has neither panel nor mark.
- Along the phone's route the map is an outing's too: along the way, leaned, the position low.
- Nearer than 10 m the turn has no distance ("0 m" told nothing): its arrow alone, emphasised.
- Off the route the turn's place has the warning's sign over the distance to the route, from the first position off it
  (not in a wander of the GPS), some 10 s before that is sure and told; from then on the distance is the notice's, to
  the point to rejoin. On the approach the distance is to it, or to the route itself within the corridor where the user
  joins it. Nearer than 10 m the user is on the route: no sign, off it for sure too, as going back along a route by the
  roads, which is matched forward only. Not in a break of a way back; against the route the notice alone tells it.
- The followed position is in the middle of the map's part.

Core: `side_panel.*` (`GetPanelShow`, `GetSidePanel`, `GetSpeedText`, `GetArrivalText`, `GetNotice`, `TellsMark`), `GetFollowedAnchor`;
`RouteFollower::State::m_metersToRouteShown` (`Guidance`).

watchOS: `SidePanel.swift` (`AppModel.sidePanel` tells the core of the outing), `TurnGlyph.swift` (the arrows and the
finish's flag, one stroke), `AppModel.notice` (`NavigationNotices.swift`), `MapModel.panelWidth`. The large number's size goes by its
metric: two digits for the speed (smaller with a decimal), three for a distance. A tap on the panel, a swipe
over it or Double Tap opens the [cards](#cards) and the metric pages after them (`MapScreen.openFromPanel`); the small
chevron at the panel's bottom tells of it. With the phone's route, which has none, a tap opens the menu. The menu button
is there only without the panel.

- During an outing, on a route or free, neither a tap nor a long press on the map opens a card, whatever is under the finger
  (the owner's decision, 2026-12-25; `screen::MayMapTapOpenCard`): a touch by the way covered the map. A point is chosen from
  the menu only ([Picking a point](#picking-a-point)); its card, with its buttons, keeps to the map's part beside the panel
  (`PlaceCard.isBesidePanel`; `placeCard` in `MapScreen.kt` on Wear OS), as also while the phone navigates. While a route
  is planned the taps work, also with a recording going on.
- Over the cards the same notice is told in one line above them, the cards stay in reach. On Wear OS a route planned
  again is the sign alone there, in a capsule of the same color: its words did not fit and ran, for half a second.
- A notice's plate is one on each watch (`StatusPanel`), never wider than its words: a full capsule in one line; two
  lines keep its corners, the sign and the number in the middle of their height. Too long for the map's part it is
  tried in this order, the largest words first: in a row, a line down to 0.9 of its size, then two lines; with a number
  the sign and the number over the words, without one the words alone, a sign is never alone over them; the same
  smaller; the same with a shorter text; it runs last. Over the cards it is one line that gets smaller, then runs.
- On Wear OS its top is right under the circle of the position's button (`TopPlaces.under`), on every size of the screen,
  and it is as high as its lines in every language: two of them leave the arrow in the middle of the screen seen.
- The number has a place of its own, the widest it becomes, with digits of one width: the plate does not change as the
  distance to the route does. A tap on the plate stays there, beside it the map is touched as ever; the position does not
  move for a notice.
- The waiting mark's has no sign in two lines, on Wear OS over the cards neither. So has the finish after the sunset on
  both watches, told without the sunset's time where only the warning fits.
- In a right-to-left language the panel and the map are not mirrored, or the panel would lie over the position; the
  texts and the notices keep the language's direction.
- Back's card has a neutral sign, only Stop has the color of danger; on the light fills (Go, Continue) the signs are
  dark (`palette.fillText`).

Wear OS: `SidePanelView.kt`. A tap on the panel, the main action or a swipe up from the bottom of the screen
(`Modifier.swipeUpFromBottom`, `MapScreen.kt`) opens the outing's cards, its pages under them and the settings last; a small
handle under the panel's lines tells of them. With the phone's route, which has none, a tap opens the menu. A screen
reader has each number with its metric's title and the turn as the voice says it (`VoiceNotices::GetDirectionText`).
Over the cards the same notices (`OutingNotice`) are told in one line in the title's place; their plate is in
`NoticePlate.kt`.

Tests: `side_panel_tests.cpp`, `NoticePlateTest.kt` (how a notice is laid out in its room), the parity fixtures
`side_panel.expected` and `enums.expected`.

## The minimal panel

What the user sees: with the panel's setting (Settings, Outing screen) on "Minimal", a small round mark at the top left
over the map, with one number, or the next turn as it comes near, and a rim that fills along the route. A tap on it
opens the cards, as on the panel. The usual panel is the default.

Rules: the core's, one for both watches.
- Either the usual panel or the minimal one: the guidance is never hidden altogether.
- The mark has one place, beside the clock, where the menu's button is without an outing: a card lies lower, so the mark
  does not move as one comes and goes. By the setting and under a card it is the same.
- The number is the usual panel's large one: the average speed, along the phone's route not measured on the watch the
  distance left; a dash without its value.
- The turn takes the number's place while the usual panel emphasises it: from 60 m on foot, 150 m by bicycle, or just told
  by the voice. Nearer than 10 m its sign is alone. The finish has its distance here along the phone's route too.
- The color tells the state, the first that holds, as the notices are ordered: a route built again and a lost position
  (`Look::m_accent`), against the route or off it (`m_danger`), a pause (`m_pause`). The number, the sign and the rim take
  it; in the usual state each has its own.
- The color is not all: each state but the usual one has its sign (`MinimalState`), as on the usual panel and the dimmed
  screen. No position: the crossed out location; a route built again: two round arrows, still, not the notice's sign on
  Wear OS, whose arrow would be read as a turn without its words; the user's pause: two bars; the auto-pause, over by
  itself as the user moves: the bars in a circle. It is over the number, in place of its unit, or beside the near turn.
- Under a sign the number is much smaller than alone, so that both have air around them inside the rim (the user's word),
  and a wide one, "12,5", is about as high as "0,0".
- Off the route the sign of warning has the distance back to it below, laid out as a near turn, in place of the number
  (`MinimalPanel::m_metersToRoute`), as the usual panel tells it. While the distance is not known the sign is over the
  number.
- Against the route the sign to turn around is alone, in the number's place (`MinimalPanel::m_isSignAlone`). So is any
  state's sign when the number is a distance, along the phone's route: under the sign, without its unit, it would be read
  as the way back.
- A screen reader has the state's words, off the route the distance back, then the number or the turn.
- While a route is built again the old one's turn is not shown.
- The rim is the part of the route done; without a route there is none.
- The map has the panel's width back (`GetPanelShare` is 0): the followed position is in the middle of the screen, low
  while the map is turned along the way, and the names and the ring of scale have the whole screen. The names of places
  and the ring's text keep clear of the mark.
- The notices are the usual panel's, asked with its turn: a far one puts some of them off too. They are told beside the
  mark, at the same height as beside the usual panel: the position in the middle of the screen stays seen.
- The section of the outing's screen is the first in the settings, one list for both: the panel, the compass, the zoom
  buttons, the appearance, the [countdown](#countdown-before-the-start). The compass, the zoom buttons and the
  appearance were in the map's section before.

Wear OS: the mark is 25 % of the screen's width (48 dp of the smallest screen's 192), as far from the left as from the
top, by the rim of the circle (`MARK_PLACE`). `OutingPanel.kt` chooses the form, `MinimalPanelView.kt` draws it,
`MapModel.panelMark` keeps the names off it, `MapSettings.panelForm` keeps the setting. The dimmed screen is the same
with both forms. In a pause the arrow of a roundabout is smaller: the exit's number, the arrow and the pause's sign are
beside each other.

watchOS: the mark is 44 points on the 40 mm, larger with the screen, clear of the roundest corner, the Ultra's. It is
under the bar of the top buttons, whose empty place takes its taps: of its own width, since after a return to the map
the bar would leave 10 points of it. `MinimalPanelView.swift`, `MapScreen`, `MapModel`
(`minimalPanelFrame`), `SettingsScreen` (`.panel`), kept as "WatchPanelForm". The dimmed screen is the same with both
forms.

Core: `side_panel.*` (`PanelForm`, `GetMinimalPanel`, `GetMinimalColor`, `GetPanelShare`), `GetSettings`
(`screen_lists.*`). Bridges: `WatchMinimalPanel`; `MinimalPanel` (`SidePanel.kt`).

Tests: `side_panel_tests.cpp` (`MinimalPanel_*`), `minimal_in` and `minimal` in `side_panel.expected`.

Regression checks of the minimal panel, light and dark: free and on a route; a turn near and here; against the route,
off it, built again; no GPS; a pause by the user and an auto-pause (stand for half a minute); a point picked from the
menu and a place opened from the search, with their cross: the mark stays where it is; a route planned on the way; a
notice of two lines without a route: the position is seen under it; a tap on the mark's middle and edges opens the
cards, one on the map beside and under it moves nothing and opens nothing; the clock with the sign of no iPhone, Arabic.
After each return to the map, twice in a row, the mark's middle and the usual panel's top still open the cards: from the
cards, the menu, a sheet, a question, the place's dial and the wrist down; without an outing the menu's button opens it.

Regression checks: a route planned, a trail and a point asked for during a recording: the mark, its tap, the cross (the position
is seen beside the panel), the start, all without a jump of the map; on the 40 mm and the Ultra: a walk and a ride, on a
route and free; pause; leave the route (its
notice beside the panel, then over the cards); a tap on the panel, a swipe over it; a tap and a long
press on the map (nothing, no ring), a point picked from the menu (the card under the mark); the same with
`-AppleLanguages "(ar)"`.

History: stage H, proposal 2 of [WEARABLES_PLAN_H.md](WEARABLES_PLAN_H.md).

## Arrival, stops and loops

What the user sees: arriving at a stop, a tap and "Stop reached" for 4 s instead of the next turn, the
stop's letter gone from the map; arriving at the destination, a tap and the workout's summary; back at a mark, a tap
and "You have arrived!", the outing goes on ([Back to start](#back-to-start)).

Rules:
- A stop or the destination is reached when the position matched on the route passes it (as
  `RoutingSession::PassCheckpoints`, the destination within 20 m), or within 25 m of it in a straight
  line, also from another side than the route's. Source: Ferrostar's arrival by distance; 25 m is our
  choice (the GPS's error plus a few steps).
- Stops are passed in order; the route is matched only within the part up to the next stop.
- A loop (start and end within 50 m of each other) counts as finished by the straight line only after
  half of it, not at its start.
- Haptic `.success` for both.
- The outing ends at any route's finish but a mark's, by the core's rule (`WorkoutSession::OnArrival`).

Core: `RouteFollower::Update`: `State::m_stopReached`, `State::m_finished`, `State::m_completion`;
`WorkoutSession::OnArrival`.

watchOS: `Navigator.didUpdate` (drops the first stop, the banner with `reached`, the summary on
finish), `MapScreen` (`StatusPanel` "watch_stop_reached").

Wear OS: the same state; the banner and the summary in the app.

Tests: `RouteFollower_Stops`, `RouteFollower_StopFromAnotherSide`, `RouteFollower_FinishFromAnotherSide`,
`RouteFollower_LoopNotFinishedAtItsStart`; the simulated walks check `m_finished`.

Regression checks: a route with two stops; walk to the first one from the side: the banner, the letter
gone, guidance to the next one.

History: b5c3813 (banner), d865822 (by distance), a3795a9 (stops).

## What to do with a place

What the user sees: a capsule at the bottom of the map has the place's name, its distance and, at its end, one round
button, the dial; the cross that closes the place is at the screen's top, instead of "My position", as while a point is
picked. The dial opens the actions out of itself, round buttons in a column over it, the map stays in sight; each acts
at once and folds the dial, nothing is confirmed (the owner's decision, 2026-12-25). The main button, a cross then, and
a tap beside the buttons fold it.

| State | Actions, in order |
|---|---|
| No route | Route to, Route from, [By points](#a-route-by-points), Direction; Add to marks is on the place's own page |
| No route, a start chosen | Route to, Route from, Direction, Add to marks |
| The phone's route shown | Route to, Route from, By points, Add to marks |
| A free walk or ride | Route to, Direction, Add to marks |
| A route planned | Route to (its finish moves, the stops stay), Add stop, Route from |
| [An end of the route wanted](#the-ends-of-a-planned-route), from its overview | Route from, Route to or Add destination, whichever is wanted; Add to marks |
| A track or a trail planned | Route to, Add to marks |
| Navigating | Add to marks |
| A point of the route (planned: any; navigating: a stop) | Remove stop; Delete for the start and the finish |
| The point the direction to which is shown, taken by its mark | Clear the direction |

Rules:
- "Route to" without a start goes from the user at once. While no position is known the [card](#the-way-to-a-route)
  tells that it is waited for, and the first one builds the route; "Route from" on another place builds it too. Without
  the location access the start is asked for: no position will come.
- What needs the position (its button, a route's or a recording's start, a direction) opens the note of the location
  access when none can come, and goes on by itself once it can. So does the location switched off for the whole watch,
  told by its own words: on Wear OS (`LocationLack`) Continue opens the watch's location settings; watchOS lets no app
  open them and tells the switch as a refused access, so the app asks for it too (`MapModel.isLocationSwitchedOff`).
- "Route from" with a finish chosen builds the route again from there, a start chosen before is replaced.
- "Add destination" of the overview takes one place, as on the phone: once it is taken, the next one tapped is a place
  as any other, its "Route to" moves the finish. The cross before that leaves the route as it was; "Already on the
  trail" takes nothing, the next place is still waited for.
- "Add stop" goes where it lengthens the way least in straight lines, not always before the finish; from a bookmark too.
- A place saved already has "Remove from marks" instead. No Direction while the phone's route is shown.
- The dial has four at most: "By points" takes the heart's place there, a tap on the card's words opens the page with it.
- How far the place is comes from one formula, the core's: the same number on the card, on the place's page, in the
  search results, on the plate of a picked point and beside the direction's mark (the systems' own rounded one distance
  to 300 and to 310 ft). It goes with the position while the card is open.

The dial (`SpeedDial.swift`, a trial for the owner; for any list of actions, nothing of a place in it):
- Buttons of 44 pt (the discs 40), on 40 mm too. What does not fit over the main button is beside it: on 40 mm the
  fourth.
- Icons only, an action's word beside it the first three times it is shown: "Route from" and "Direction" are both arrows,
  and the words lie over the point. The one beside the main button has no room for a word. VoiceOver reads them always.
- A word is one line, shorter than what VoiceOver and TalkBack say where that is long ("Из меток" for "Убрать из меток":
  the strings `watch_*_short`); one still too long runs, with reduced motion it ends in an ellipsis.
- A single action is the main button itself: a point of the route and the direction's have the bin there, navigating the
  heart. Double Tap opens the dial, then does "Route to"; never a removal.
- While it is open the card is not seen but keeps its place, or the map would slide, and the bar at the top is hidden:
  even empty it takes the taps over the upper button.
- The main button is 17.5 % of the screen's width from its edges: nearer, the round corners of the Ultra and of 46 mm
  cut it (measured by the cases' masks of the eight sizes, 40 to 49 mm).
- The system's glass from watchOS 26, plain dark discs on 10 and 11. The glass is dense: on a clearer one, over the
  light map, the blue flag had a contrast of 2.3 of the 3 an icon needs, now 4.8. The capsule is opaque.
- Moves for 0.3 s only, with Reduce Motion it fades.
- It folds when the screen dims and when the app is left.
- In a language written from right to left it is at the left, as the capsule's end; beside the panel, which is at the
  left in every language, it stays on the map's side.

Core: `screen::GetPlaceActions` (`screen_lists.hpp`), `GetStopIndex`, `FormatDistance` (`pick_point.hpp`).

watchOS: `PlaceScreen.swift` (`PlaceDial`, `AppModel.placeActions(onPage:)`, `perform`; the place's
own page has the same actions as icons and always the heart, which leaves the page open), `Navigator.addStop`,
`waitingDestination`, `DistanceReader`, `UserPosition`; the bridge `WatchLists.placeActions`,
`index(ofStop:...)`, `MWMWatchMap.formattedDistance(from:to:)`.

Wear OS: `SpeedDial.kt` (`SpeedDial`, its places `SpeedDialPlaces`, `SpeedDialTest`), `PlaceButtons.kt` (`PlaceDial`,
`placeActions`, `perform`; the place's own page has the same as icons), `Navigator.addStop`, `waitingDestination`,
`MapModel.distanceText`; `WearMapNative.nativePlaceActions`, `nativeStopIndex`,
`nativeDistanceBetween`. The dial there differs by the round screen:
- The main button is at the bottom in the middle, under the place's card, the actions go from it up along the right rim,
  the first at the top; what would come to the clock is at the left of the main button (on 192 dp the fourth).
- On a square screen the rim is its lower right corner and the right side: the three actions there may be on an outing
  are beside the panel, not over its numbers. The fourth is in the lower left corner.
- Each has 48 dp of the watch itself: the screens are drawn smaller on a watch under 227 dp (`ScaledToWatch`), a finger
  is not. All are whole inside the circle.
- The buttons of the place's own page have the same 48 dp: four in one row on a large watch, in two rows on a small one,
  drawn as 44 to be inside the circle there: each is pressed in half of the gaps around it too.
- So have the round buttons over the map, the buttons of the cards and the rows of the lists (`TouchTargets.kt`): what
  is drawn may be smaller than its target.
- The rows of the lists keep inside the circle at their height (`RoundLists.kt`): the system narrows them toward the
  rim the same on any screen, on a round one they get as much smaller as the circle asks for, with the system's reduced
  motion too. What has no surface of a row's (tiles, charts, tables, the buttons of the loop) does so line by
  line. A square screen has the system's own.
- A list of Wear OS opens from its title: until the user scrolls it, it goes back there as rows come or grow
  (`ListLayout`; the system holds the row in the middle of the screen instead). A choice of two and the start of a
  recording stand in the middle of the screen when all of it fits (`ListForm.SHORT`).
- The one main answer of a screen or a question is the button along the lower arc (`Answers.kt`), over the list and
  seen at once: Retry of what comes from the phone, Continue of the permission notes and of an
  interrupted workout. Its word is short and never runs: smaller or in two lines where
  a language has it longer. The other answers are the rows above it. A question of yes or no has the system's two
  buttons. All questions are drawn in the scale of the screens around them.
- The discs are opaque: the system has no glass.
- The words are shown all together while one of them is new: the one beside the fourth button is higher than its own.
- With the system's reduced motion the buttons are at once at their places.

Tests: `ScreenLists_PlaceActions`, `PickPoint_StopGoesWhereTheWayGrowsLeast`, `PointDirection_OneDistanceEverywhere`,
`WatchBridge_PlaceActionsAreTheCore`, `WatchBridge_StopIndexIsTheCore`, `EnumNames_FixtureIsTheCore`,
`RoundListsTest`.

Regression checks: every state of the table; two stops, the second nearer to the start: it is B; "Route to" before the
first position.

## The one card over the map

What the user sees: whatever is open over the map has one card at its bottom, two lines of words and one round button,
and one cross at the top right, in the place of "my position". The cross goes one step back, on Wear OS the swipe back
too.

| Open | Words | Button | A tap on the words |
|---|---|---|---|
| A point being [chosen](#picking-a-point) | what is under the mark; the distance, without a position the coordinates | blue: takes it | the same |
| A [route by points](#a-route-by-points) | by its step | by its step | all its points on the map |
| A [trail](#tracks-and-trails) | its name; its length and climb | the blue flag "To here", as on a place's dial: a route to it; none while a route is followed | its page |
| The way of a past workout | its name; its length and climb | green: follows it | its summary |
| The [phone's route](#the-phones-route) before the start | its length, large; where it goes and the time, else "Route from phone" | green: starts it on the watch | the whole route on the map |
| A map to download, zoomed in where there is none | its name; its size, the progress or why it failed | green: downloads, again after a failure | nothing |
| A stop [passed by](#stops-while-navigating) | its letter in the orange circle of the map; how far it is | "Skip", wide and blue: skips it | nothing |
| Without maps on the watch | "No maps", "Download maps" | blue: opens Maps | the same |
| A [way to a route](#the-way-to-a-route) | by its step | by its step | the route's overview |

Rules:
- Of two things open the last opened has the card; its cross brings back the one before: a place or a point over a trail
  or over the phone's route, a trail over a route planned (not while it is built). A map is offered by itself only
  without anything opened by the user.
- What the user goes on to from a place (a route, a direction), a navigation and the phone's route shown close the trail
  or the way looked at before: it is not back after them.
- While a map downloads the system's ring in the button's place shows the progress, and waits for a network or the check
  as every wait. A file the servers do not have has no button.
- The button is there but takes no tap until what is under the mark is known; the height does not change.
- Without maps there is no cross: the menu and "my position" stay. Beside the usual panel this card is narrow.
- While the phone guides nothing of it is over the map, see [The phone's route](#the-phones-route).
- The arrows to the other trails under the finger stay at the sides.
- Wear OS: the swipe back begins at the left edge (15 % of the width, as over the lists) and is the map's own: the system
  gives none over it. Only while there is something to close, a dial too; elsewhere, or then, the finger moves the map.
- A line too long runs, in the size of the short ones: a name is as large as on a place's card.
- The words cross-fade when another thing takes the card, not when only its numbers change.

watchOS: `MapCard.swift` (`MapCardKind`, `AppModel.card`, `close`, `OpenMapCard`), `TrailFlipButtons`.

Wear OS: `OpenCard.kt` (`Openable.card` the order, `close`, `OpenMapCard`), `MapCard.kt`; the climb's sign in the line
is our icon (`ClimbMarquee`), the font's is too small. Tests: `OpenCardTest`.

By hand: a place over the phone's route; a point chosen over a trail; the phone's route moved to where there is no map.

## The way to a route

What the user sees: from the place chosen to the start one card stays at the bottom of the map, two lines of words and
one round button, and one cross at the top right, in the place of "my position", as over a place's card.

| Step | Words | Button | The cross, on Wear OS the swipe back too |
|---|---|---|---|
| An end is asked for | "Destination" or "Start point", "tap the map" | blue: the search | asks no more |
| The position is waited for, to build from it | "Finding GPS" | the system's spinner | drops the finish |
| The route is built | "Building…", the finish's name | the spinner | drops it, back to the one before |
| It is ready | its length, large; its climb and time | green, the way of travel: starts | drops the route; from a round trip, to the others found |
| Go waits for a recent position | "Finding GPS", the length | the spinner | ends the wait, the route stays |

Rules:
- A tap on the words of a built route opens its overview; at the other steps the words take the tap, not the map.
- The overview has its actions in one row of small round buttons under the time and the length: Cancel, Reverse (where
  the route can be), Show on Map, and Start in green, the way of travel its sign. Once the route is built, [Other
  ways](#other-ways) takes the place of Cancel where it may have them: back to the map, its cross drops the route. All
  are in sight as it opens, on 40 mm and 192 dp too, and scroll away with the list: nothing stays over the heights
  (the owner's choice of 2026-12-29). While the route is built all but Cancel stay, not usable; Start waits for a
  position as a spinner, a tap ends it.
- "Show on Map" closes the overview and shows the route whole, with its card. The overview's Cancel is the card's cross.
- The overview's last row is "Save" (the owner's choice of 2026-12-30: saved today, chosen another day): the route goes
  among the tracks of My places, and the row becomes a green check with "Saved", a state and not a button. Any route
  by its points has it, a round trip and another way too; not one along a track or a trail, nor the ruler.
  - "Saved" is read from the tracks: one of the same line is there, each point within 2 m, as the same route built
    again ends a rounding off. The track deleted, or the route changed in its points, order, way of travel or way,
    brings "Save" back.
  - Kept is the line of the way chosen, without the approach to a far start. The stops are not: a track of the watch is
    a line, a name and a color.
  - Its name is as the phone's, "from - to" without an end that has no name of its own (the user's place, bare
    coordinates); without both, the date and the time as a recording's. A round trip has its title, all the same one.
  - The map does not draw the track of the route's own line under it: it would show between the dashes of the way over
    the ground. The route closed, it is there.
- The disc under the spinner and under a download's ring is opaque: the map's names are not read through it.
- From one step to the next the card stays, its words and the button cross-fade for 0.2 s, at once with Reduce Motion.
- It comes and goes as a dial does, for 0.3 s (watchOS) or 0.25 s (Wear OS), at once with Reduce Motion. watchOS: the
  plate grows out of the round button to the left, then the words fade in; the cross takes it back into the button,
  which goes last. Wear OS: the button appears by the rim and the lens rises from the lower edge. The button takes taps
  from the first frame, and the map keeps clear of the whole card at once. Where another card takes its place, or the
  place's one becomes it on watchOS, and beside a panel nothing grows.
- The climb and the time are one line, "↗ 1240 m • 7 h 45 min": too long, it runs as every line, with Reduce Motion it
  ends in an ellipsis. The large length stands still. Without heights the time is alone.
- Over the phone's route before its start the card is alone: the route's own is back after it.
- A route by the roads shows its start, stops and finish as soon as it is built, the finish with its flag: the map moves
  once, and the line comes where they are. Only where the route would be shown whole: one changed on the map leaves the
  map as it is. Not built, by the cross or a failure, the map goes back to following, unless the user moved it.
- Another route in place of one planned (another finish, start, stop or way of travel, a round trip, a trail): the
  planned one stays on the map with its stops, as it lies, till the new one is there. Not built, by the cross, a failure
  or a map missing, the planned one is the way again with its card, points, way of travel and guidance, and the message
  is over it. Once the missing maps are there, the other one is built; their screen closed before, it is not.
- The same on the way, for [Back](#back-to-start): the route followed stays with its panel till the way back is there.
- A trail, a track and the phone's route are on the map already: it stays until the route is there.
- The ruler has its length alone, neither a time nor a start. Without a name "Building…" is alone, in the middle of the
  height.
- Beside the usual panel, only while the phone's route is taken over, the card is narrow and the button under it, as the
  place's card. The panel goes on with its numbers; with the small one the mark is beside the clock.
- The main action is the card's button, none while it waits.
- The screen readers say the whole phrases ("Planning the route…", "Waiting for GPS…") and once that the building began.
- In a language written from right to left the words and the button are as those of the place's card of that watch.

Core: `MarkShape::Finish` (`user_layer.hpp`), the finish's flag before there is a line; `RouteAside`
(`route_aside.hpp`), the planned route's guidance while another is built; `UserLayer::Project`, no track under its own
route. Tests: `UserLayer_FinishOfRouteBuilt`, `UserLayer_RouteOverItsTrack`,
`RouteAside_*`, `WearBridge_PlannedRoute*`, `WatchBridge_PlannedRoute*`, the same with `FollowedRoute`,
`NavigatorPlannedTest` (Wear OS).

watchOS: `MapCard.swift` (`MapCardPlate`, the place's card too; `MapCardContent`, `MapCard`), `NavigationRoute.swift`
(`RouteStep`, `Navigator.step`, `goBack`, `cardContent`; `SaveRouteRow`), `Navigator.plannedPoints`, `canBeSaved`,
`nameToSave`, `WatchLibrary.hasTrack`, `MapModel.setPlanned`.

Wear OS: `MapCard.kt` (`MapCardContent`, `MapCard`: the lens and the button at its end by the rim; `CardGrowth`),
`RouteBars.kt` (`RouteStep`, `routeStep`, `goBack`, `cardContent`), `Navigator.plannedFinish`, `PlanOnMap`; `saveRow` in
`RouteScreens.kt`, `canBeSaved` and `nameToSave` in `RouteEnds.kt`, `Library.hasTrack`. Tests: `RouteStepTest`,
`NavigatorSaveTest`, `LibraryTest`.

By hand: "Route from" on a place, then the search or a tap on another one; "Route to" with the location cleared;
a route of over 20 km through the mountains, its second line. Save a route, take the bicycle and go back on foot:
"Save", then "Saved" again; delete its track: "Save".

## Stops while navigating

What the user sees: while navigating, places on the map or in the lists do not change the route (no
"Route from", "Add stop", "Route to", no route to a bookmark or along a track); their card offers only
saving. To skip a stop it is chosen with [Map Point](#picking-a-point) of the menu: its card offers to remove it (a red bin); the
route is rebuilt from the position through the other stops, the way the user goes. The old one is followed until the new
one is there, and stays with its stops when none is found.

Rules: to change the route otherwise, stop the navigation and plan again (the user's decision,
December 2026). Other navigators skip a stop the same way by hand (Google Maps "Remove next stop",
Garmin "Skip", Kurviger "Skip waypoints"); none skips automatically reliably.

Core: `MayRemoveStop` (`pick_point.hpp`: a route by the roads, planned or followed); `RouteBuilder::Build` with the
remaining checkpoints.

A stop passed by (`wearable::MissedStop`): one tap, no voice, and
[the one card over the map](#the-one-card-over-the-map) asks whether to skip it, with how far it is, straight. The card
stands until answered or until the question goes by itself.
- The card is of its own look (the owner's choice, 28 December 2026): the stop's letter and mark as on the map, of the
  look's color too, with the distance on a dark plate, and one wide blue button "Skip". Beside the usual panel the
  plate is over the button; with the minimal mark on Apple Watch both are in one capsule, or, where a language's word
  leaves no room for it, as beside the panel. On Wear OS the button follows the rim: the system's `EdgeButton`, beside
  the panel our `RimShape` of the same kind. A word too long runs. It comes and goes as the other cards; a touch on
  the plate does nothing, the map does not get it. VoiceOver and TalkBack tell the stop and the distance once as the
  card comes, and call the button "Skip stop B", as the menu's row and the dimmed screen do.
- When all is true for 3 positions in a row: the user is farther from the stop in a straight line than the nearest they
  came since they left the way to it, by 40 m, 40 % of that nearest distance or twice the GPS's accuracy, the largest;
  and they are off the route for sure, or the way along it, the rebuilt one's too, got 50 m longer than it was. So a
  trail winding away from the stop on its way to it never asks.
- It goes by itself when the stop is reached or taken out, or the user is on the way to it again: 50 m less along the
  route, and 50 m and 20 % nearer in a straight line. Closed by the user, this stop is not asked about any more. A
  rebuild changes nothing in it: it lives beside `RouteRebuild`.
- Only the next stop of a route by the roads: not the finish, the approach, a trail, a track or the phone's route.
- While it stands, "Turn around", "Off route" and "Recalculating" are not shown (`GetNotice`), nor are they and "Back on
  the route" tapped or said (`MissedStop::Mutes`): they lead back to the stop. The turns, a lost position, a lap, a mark
  and the sunset are told as ever.
- Yes, by the card's button, Double Tap or "Skip stop B" of the outing's menu (there without the question too):
  `Navigator.skipStop`, `Guide.skipStop`, the same way as one removed by hand (`removeStop`). A route on through the rest, the way the user goes, not back; the old one is
  followed until it is there and stays when none is found, the question with it. The cross and the swipe back: no.
- What the user opened (a point being chosen, a place's card, a list, the menu) is over it: it waits under. With the
  wrist down it is told without buttons.
- The map meanwhile: the followed position at 0.36 of the height (`GetFollowedAnchor`), without the name of its way, and
  zoomed out once for the stop to be seen over the card with 30 % to spare, 10 % at the third level; not where more
  than three levels are needed, nor soon after a zoom by the user (`GetAskedZoom`). Both go back with the answer; no
  auto zoom meanwhile, and the ring of the scale does not come. A zoom by the user while it stands is theirs: it stays
  after the answer.
- Our choice of the numbers, by walks simulated over Carinthia on foot and by bicycle: never asked in 2800 walks along
  the line; asked in the median 130-230 m (100-175 s) past a stop 30-200 m aside on foot, 160-310 m (36-68 s) by
  bicycle.

watchOS: `SkipStopCard.swift`; `Navigator.canChangeRoute`, `canAddStop` (planning only), `canRemoveStop`,
`removeStop`, `routePoint(near:)`; [the place's actions](#what-to-do-with-a-place); `ListScreens` (no "Route to" or
"Follow" while navigating).

Wear OS: `SkipStopCard.kt`, `RimShape.kt`; the same rules in its screens: `Navigator.canRemoveStop`, `removeStop`,
`PointPicking.stops`, `AppState.takePicked`.

Tests: `PickPoint_StopsToRemove`, `WearBridge_PickIsTheCore`, `PointPickingTest`; `missed_stop_tests.cpp`
(`MissedStop_RealMap` on the real map), `SidePanel_Notice`, `NavigationScreen_StopAskedAnchor`,
`NavigationScreen_AskedZoom`, `NavigationScreen_AskedStopIsSeen`, `WatchBridge_MissedStop`, `WearBridge_MissedStop`,
`OpenCardTest`; the rest are regression checks.

Regression checks: start a route with two stops; pick a building from the menu: only the
mark is offered; pick a stop: removing it rebuilds the route and the navigation goes on.

History: b5c3813.

## Wrong way

What the user sees: going back along the route, an orange "Turn around" instead of the next turn, until going the
route's way again; a tap once that is sure.

Rules:
- The course is the GPS's when moving at 0.7 m/s or more, else from the positions 10 m or more apart.
- Against the route: the course more than 135° from the direction of the route's segment at the user, for
  3 positions in a row and over 20 m of way back (our choice: a U-turn, not a bend of the way, the noise of
  a course or a few steps back; MapLibre Navigation asks the distance to grow, OsmAnd a U-turn to last
  10 s).
- Also off the route within 50 m of it, by its nearest segment: the matching follows the route forward
  only and soon loses a user going back.
- Shown sooner than told: from 8 m back by the positions (as the arrow turns, see
  [Position on the route](#position-on-the-route)) with the receiver's own course against the route too (our choice).
  The old turn, its distance growing, stood there until it was told. Simulated on foot, a position each 5 m: gone 7-10 s
  after turning around, 18-22 s before; each 10 m 15-22 s, 23-29 s before; by bicycle 2-5 s, 4-8 s before.
- Without the receiver's course (a position alone, or with its speed): from 12 m back, when the last positions go back
  evenly (within 4 m of it) and at 0.6 to 1.4 of the pace before, so that a jump of the GPS or a user standing is not
  taken for it (our choices). Simulated on foot, half of the turns in 9 s, 9 of 10 in 12 s with a position each 1-4 s (28
  and 36 s before; 8 and 8 s with the course), 12 and 20 s with one each 5 m (30 and 36 s before; 10 and 16 s with the
  course). The tap is as before. A slip of the GPS back along the route as slow as a walk looks the same: of 1080
  wanders with 15 s of way it is shown in 54 while the user goes on, none before, and in 215 while they stand, 140
  before.
- Not by a wander of the GPS: while the receiver tells that the user stands or goes on, it is neither shown nor told,
  for 75 s at most. Simulated, up to 40 m along the route and across it for 20-60 s: none of 2880, told in 224 of the
  1440 standing before.
- Not where a track itself comes back, some meters before its far end: that is its way back.
- Told once (`Notice::TurnAround`, haptic `.retry`) until the user goes the right way again.
- Not on the approach within the corridor of a part of the route that may be joined there: the approach often comes back
  along the trail, and going along the trail itself is no mistake. It is held until the user is away from it.

Core: `RouteFollower::Update`: `State::m_wrongWay`, `Notice::TurnAround`; `GetCourse`.

watchOS: `Navigator.isWrongWay`, `MapScreen` (`StatusPanel` "watch_turn_around").

Wear OS: the same state.

Tests: `RouteFollower_WrongWay` (by the GPS course and by positions), `RouteFollower_StepsBackAreNotWrongWay`,
`GuidanceSimulation_WalkingBack`, `GuidanceSimulation_AlongTheTrailAgainstTheApproach`,
`GuidanceSimulation_TurnAroundHeldAtTheTrail`, `GuidanceSimulation_TurnedBackTheOldTurnGoes` (with both panels),
`GuidanceSimulation_WanderIsNotTurningBack`, `GuidanceSimulation_JumpBackWithoutACourse`,
`GuidanceSimulation_BackBeforeTheFarEndIsNotAgainst`;
the noisy walks check no false "turn around".

Regression checks: walk 50 m along a route, then back: "Turn around" after a few positions, the tap some 10 s later. The
emulators' `geo fix` always tells the course 0 (north), their test provider none.

History: step 2 (20 m of way back), 8b91a10, a40cb4f.

## Position on the route

What the user sees: while navigating, the arrow on the route's line, pointing along it, when the GPS's
error explains the difference; elsewhere, where the user is.

Rules:
- On foot: only within the fix's accuracy (at least 5 m) and at most 10 m, so that
  a path beside the route, on trails often a few meters away, is not hidden by the line (our choice; the
  phone moves a walker onto the route within its 20 m matching, `Route::MatchLocationToRoute`, keeping only
  the walker's direction).
- By bike: within the route's matching threshold (30 m), as the phone.
- The route's direction is that of the straightest 15 m of it with the user on them, the most centered of about as
  straight ones (our choice): the arrow and the map turn once, at a corner itself, and go round a bend with it. A piece
  shorter than 10 m (a step of the line to the side, the piece to the road where a rebuilt route begins) turns neither
  across the way and back. Until the first 8 m along a route tell which way the user goes, the course alone.
- Straight on where the route turns: once 8 m (or the fix's error) from where it turned have gone more than 60° off its
  new way, the course again (our choice), told by the positions: without the GPS's course the last one lags by 30 m.
- The arrow points along the route when the moving course is within 90° of it; going across it, along the course;
  standing, by the compass.
- Back along the route it points back along it once the positions are 8 m (or the fix's error) short of the farthest one,
  two of them in a row (our choice): the way done tells it before the course does, which without the GPS's needs 30 m,
  and before the tap of "Turn around", which needs 20 m to be sure.
- Between the guidance's results, the last correction is kept for the new positions, not to jump.
- While the guidance waits, another route built on the way, the arrow and the map turn along the user's own course, not
  the route's where it was matched last; the correction is kept until the course is 30° off that (our choice), then the
  arrow is at the position itself.

Core: `RouteFollower::Update`: `State::m_shownPoint`, `m_snapped`, `m_routeBearing` (`GetBearingAt`);
`PositionHeading::GetWayCourse`, `IsStillAlong`.

watchOS: `MWMWatchNavigationState.shownCoordinate`, `Navigator.routeSnap`, `MapModel.setRouteSnap`,
`dropTurnedSnap`, `shownCoordinate`, `bearing`.

Wear OS: the same state; the offset kept between results, `MapModel.holdRouteSnap` while the guidance waits.

Tests: `PositionHeading_TurnedWhileTheGuidanceWaits`, `RouteFollower_SnapsWithinTheGpsError`,
`GuidanceSimulation_WayCourseTurnedBackAfterATurn`,
`GuidanceSimulation_WayCourseOverShortPieces`, `GuidanceSimulation_WayCourseAtCorners`,
`GuidanceSimulation_WayCourseRoundABend`, `GuidanceSimulation_WayCoursePastATurn`,
`GuidanceSimulation_WayCourseForwardAgain`,
`GuidanceSimulation_PathBesideTheRoute` (a path 15 m
beside the route is never snapped), every simulated walk checks a shift of at most 10 m on foot.

Regression checks: walk along a route: the arrow on the line; walk 15 m beside it: the arrow off it.

History: 8b91a10, a40cb4f.

## Rerouting

What the user sees: off the route for sure (see [Off the route](#off-the-route)), a new route from the
position through the remaining stops ("Recalculating"); off the approach, a new approach, the route kept.

Rules:
- Rebuilt once off the route for sure (the core's `State::m_offRoute`), not while following a track. Until
  step 2 it was 3 unmatched positions in a row, the most hasty rule among the navigators studied (one
  position of 1 Hz GPS each second), and a few drifting positions could rebuild the route.
- The pause after a rebuild ends: 10 s; after rebuilds in a row that found no route 30, 60, 120 s, and a
  next try only after 50 m of way (as Ferrostar backs off; our choice of the pauses). A build gives up
  after 30 s. After six failures in a row the rebuilds stop until the user is back on the route or a new route is
  followed (C1). One state machine in the core for both watches, fed with the time and the positions, telling
  only "build now from here" and "give up" (`wearable::RouteRebuild`).
- After a reroute, one prompt: a new route's first 10 s give one turn notice, not one for each of the close turns
  of the way back (wearos-2 N3: four in 6 s) (`Guidance::kQuietSeconds`).
- A recovered navigation is the same kind of course it was (C1): by the roads, built anew from the user through
  its stops left, as a reroute, and rebuilt off it as before the kill; a trail or a track along its line from the
  journaled progress. The followed route keeps which it was (`FollowedRoute`, older files: the line).
- Any route starts on the way under the user, the nearest one within 10 m (the GPS's usual error). From a position 8 m
  beside a path, to a road 20-40 m away, the router led over the ground to the road for a slightly shorter route in
  41 of 324 starts on foot and 90 of 296 by bicycle (Carinthia, five areas), and from a road to a path in 22 of 240 and
  9 of 214; now from the way itself. Standing exactly on it, at the start or the finish, there was no such jump.
- So does a route end, and stop, on the way under the finger, the nearest one the vehicle may use within 15 m: a finger
  misses by some 2 mm, 15 m on a map near enough to tell a path from the road beside it. Of 120 taps 6 m off a trail
  with a road 20-50 m away (Carinthia, three woods) 12 on foot and 58 by bicycle led along the road and over the ground,
  up to 51 m; now none and 2, both by a path not for bicycles. A stop's letter stays at the tapped point, up to 15 m
  beside the line; the finish's flag is where the route ends, on the way (`IndexRouter::SetOnWayRadius`, off on the
  phone).
- Farther from any way, by a way not for the vehicle or avoided by the settings, or by one cut off from the others
  (steps, the lanes of a bus station) the route goes to the point itself, over the ground from the cheapest near way.
- A stretch over the ground, off any way, is dashed in the route's color, thinner than the route, without chevrons: from
  the start or a stop to the first way, from the last one to a stop or the finish. To a stop and back the same way it is
  one line. Shorter than 5 m, less than a dash, it is not told. A track and a way back are lines of their own, without
  such stretches (`GetGroundSegments`, `UserLayer::SetRoute`).
- A route is shown whole when it is first built, or another trail, track or round trip is chosen. Changed on the map (a
  stop added, moved or taken out, another start or finish) it leaves the map where the user looks, at their zoom; a
  double tap shows it whole. Changed in a list over the map (a bookmark for its finish or a stop, the route's points,
  the way of travel) it is shown whole once: the change may be far from what the map shows. A place's page counts as
  the map: its place is there (`showsWhole` and `isMapSeen` in both `Navigator`s).
- Shown whole, its ends, a chosen start and every stop are clear of the card and the buttons over the map, or, where the
  points leave no room for that, the whole of it is in the area free of them (`screen::FitOnScreen`).
- After leaving the route on another way, the new route goes on along it when that takes no more than 10 % and 3 minutes
  longer than back (our choice: about 250 m on foot); else back. Of 45 m along a street the route went back for 28 m of
  3.7 km. By the user's course off the route; a second build only when the first one goes back. Not over the breaks of a
  way back.

Core: `RouteBuilder::Build(type, checkpoints, route, timeout, course)`, `Guidance::GetOffRouteCourse`, `RouteRebuild`,
`Guidance`'s quiet start.

watchOS: `Navigator.update` asks `WatchRouteRebuild` and builds on its word, `rebuild(to:from:)`; `MWMWatchRouter`
feeds `routing::PositionAccumulator`.

Wear OS: the same, `Guide.update` with `RouterNative.nativeRebuild*`.

Tests: `GuidanceSimulation_DetourLeavesTheRoute` (a detour is taken as off the route), the noisy walks
(the drift never is), `GuidanceSimulation_OnePromptAfterAReroute`, `route_rebuild_tests.cpp` (the pauses, the 50 m,
the give-up), `FollowedRouteTest.keepsTheCourse`; on the real map `RouteBuilder_StartsOnTheWayUnderTheUserRealMap`,
`RouteBuilder_GoesOnAlongTheWayTakenRealMap`, `RouteBuilder_EndsAtThePointOffItsWaysRealMap`; over the ground
`RouteComposition_GroundSegments`, `UserLayer_RouteOverTheGround`; `NavigatorLocationTest`
(`aNewRouteAndOneChangedInAListAreShownWhole`).

Regression checks: walk 100 m off a route: "Recalculating" once, a new route from the position. Plan a route, zoom in on
its middle, add a stop there and take it out: the map stays. A finish in a field: dashed from the last way.

History: step 2 (rebuilt when off for sure), 8b91a10, 668cb22 (30 s limit).

## Off the route

What the user sees: off the route for sure, a tap (`.failure`) and a red "Off the route • 50 m" with an arrow to the
point of the route ahead to rejoin it (turned by the north of the watch, as the compass on the position button); the
tap again after a minute, then after 2.5 and 6 minutes while it lasts; back on the route, a tap (`.directionUp`) and
the next turn again. A position or two of drift beside the route is not told; the [side panel](#the-side-panel) has
the distance to the route meanwhile.

Rules (from the study of the navigators' code, see WEARABLES_REFERENCES.md, "Off the route"):
- Off the route for sure: positions not matching the route (matching: on foot 20 m, bike 30 m, or
  the fix's accuracy if larger) for 10 s and at least 2 of them (COROS alerts after 20 m for 10 s; the
  saving GPS gives a position every 20 m), while moving 10 m or being clearly away (twice the matching
  distance), as the phone counts only positions that moved (`m_moveAwayCounter`): drift while standing is
  not leaving.
- A wander of the GPS is not leaving (a forest, a canyon): the receiver measures the speed and the course apart from the
  position, and when by these, since the last position within 10 m of the line, the user has made less than 0.6 of the
  way off the route, it is not told. For 75 s at most, as their own error adds up; 80 m away on foot or 120 m by
  bicycle it is told at once. Nor is the distance to the route shown then, but the next turn as before
  (`State::m_isWander`). Simulated, 15-40 m for 20-60 s, standing and moving, a filter of 5 and 10 m: of 720
  outings told in 154 (after 14-56 s, most with a rebuild each 10-20 s) and shown in 340; now in 3 and 4, none of them
  standing. Leaving for good 40 m aside is told at the same second as before (on foot 26-39 s straight aside, 5 m/s by
  bicycle 15-18 s).
- Without the receiver's course the user's own way is taken from the positions, but no faster than 1.2 of the pace along
  the route before (of the last 30 s, set off from a stop 1.5 m/s on foot, 3.5 m/s by bicycle), or than 1.1 of the
  receiver's speed where it gives that: the rest across the route is the GPS's. Who goes on along the route less than
  half as fast as before has left it, whatever the speed (our choices). Simulated on foot, going on, 15-40 m aside in 6
  s and for 20-60 s: told in 14 of 270, 131 before; 38 m aside and back in 34 s: in 1 of 15, all before. Leaving is
  told at the same second as before, also from a stop or half as fast again. What this cannot tell: a wander aside no
  faster than the user walks is the same positions as a walk aside, and is told as one (38 m by a walk of 1.4 m/s).
- Positions less accurate than 50 m count neither way (OsmAnd's 50 m for routing, Ferrostar's accuracy
  limit).
- Back on the route at the first position within 0.75 of the matching distance (our choice: no flicker at the edge;
  OsmAnd tells "back on route" within 0.3 of its alert distance): in the simulated wanders before the GPS is quite back.
- The alert again after 60 s, then pauses 2.5 times longer (OsmAnd's voice); after a return shorter than a
  minute the pauses go on, they start anew only after a minute on the route. "Back on the route" only after
  an alert of being off it.
- Back on the route with a turn's first notice due: "back on the route" first, the turn's notice at the next
  position; a turn's own notice is never delayed.
- The point to rejoin: on the route, not more than 300 m behind the way done (as OsmAnd rejoins a track),
  the one with the least distance plus 0.1 of the route it skips (our choice), so the way back of an
  out-and-back or a later part of a loop is not taken for the way ahead.
- While off for sure no turn notices; the banner replaces the next turn.
- What is left, the time left and the arrival count the way back (the owner's decision B4, 2026-12-20): the
  straight way to the point to rejoin, at the user's pace on flat ground (the router's time on the route's flat
  stretches times the user's factor there; without a pace learned, the route's average), plus the rest of the
  route from that point at the user's pace on its grades, until a route rebuilt from where the user is replaces
  it. On the approach the same for "To the start", with the approach's rest. Before the user is off for sure
  (a position or two of drift) there is no point to rejoin and the user may still be on the route: the route's
  own numbers, from where it was matched last. The way done, the climbing left and the progress stay the
  route's own. 27 km away the bar said "350 m" before; now some 27 km and the hours to walk them.
- The alerts follow the "Taps before turns" setting.
- Measured on a 2.3 km walk with drifting positions (accuracy said to be 5 m): before step 2 the banner
  came and went about 57 times at 24–40 m of drift; now 1–21 times, 4–11 alerts, none up to 18 m of drift;
  with the accuracy the GPS reports none at all.

Core: `RouteFollower::Update`: `State::m_offRoute`, `m_rejoinPoint`, `m_rejoinDistanceMeters`,
`m_rejoinBearing`, `m_rejoinRouteMeters`, `Notice::OffRoute`, `Notice::BackOnRoute`; `UpdateOffRoute`,
`GetRejoinPoint`. What is left with the way back: `Guidance::SetLeft` (`State::m_leftMeters`, `m_leftSeconds`),
`PersonalPace::GetFlatSecondsPerMeter`; both apps show these, and take the way done from `m_distanceToEndMeters`.

watchOS: `MWMWatchNavigationState.offRoute`, `rejoinCoordinate`, `rejoinDistanceMeters`, `rejoinCourse`;
`Navigator.rejoinCourse`, `playNotice` (haptics), `didUpdate` (rebuild); `NavigationNotices.swift` (`StatusPanel` with
the rotated `location.north.fill`).

Wear OS: the same state; the arrow turned by the compass.

Tests: `guidance_simulation_tests.cpp`: `GuidanceSimulation_DetourLeavesTheRoute` (two alerts, one return,
the banner on and off once), `GuidanceSimulation_LongDetourRepeatsTheAlert` (alerts at once, after 1 and
2.5 more minutes), `GuidanceSimulation_PathAlongTheRouteEdge`, `GuidanceSimulation_StandingBesideTheRoute`,
`GuidanceSimulation_InaccuratePositionsTellNothing`, `GuidanceSimulation_RejoinAheadOnAnOutAndBack`,
`GuidanceSimulation_GpsWanderIsNotLeaving`, `_WanderWithoutACourse`, `_LeavingIsToldAsSoon`,
`_LeavingFasterWithoutACourse`, `_WanderIsNotForGood`, `_OffRouteCourse`; the
noisy walks and the real map walk: no alert, the banner never on. What is left: `GuidanceSimulation_LeftOnTheRoute`
(the route's own), `_LeftBesideTheRoute` (100 m beside: 100 m plus the rest), `_LeftAtTheUsersFlatPace`,
`_LeftBackOnTheRoute` (the arrival never more than 15 s earlier from a position to the next), `_LeftFarAway`
(27 km), `_LeftOffTheApproach`.

Regression checks: navigating, walk 60 m away from the route: nothing for some 10 s, then the rebuild; along
a trail (no rebuild), walk away: the red banner with the distance and the arrow to the trail.

History: step 2 of the plan.

## Tracks and trails

What the user sees: a track or a trail is followed like a route: from its nearer end (or the tapped
point of a trail, in its direction or reversed), with the way to it from the user, turn hints where the user may go
wrong, its heights.

Rules:
- As the phone's `routing::TrackRouter`; uncertain fixes (accuracy above the matching threshold) do not move
  along a track, as `RoutingSession`; no rerouting along tracks (off it, the arrow to the point ahead, see
  [Off the route](#off-the-route)).
- A hint, the tap and the panel's turn, is for a choice, not for a bend: `TrackRouter` knows no map and gives one at
  each bend of 45 degrees or more. It goes where the line follows one way of the map round the bend and nothing else
  leaves within 20 m; the panel tells the next real turn. It stays at a node of three ways or more, where the line
  leaves the ways or joins them, where it turns back along its way, and without a map of the place. A hairpin of the
  way itself is a bend as any other. A recorded track may lie up to 15 m beside its way; 50 m are compared before and
  after the bend.
- A bend by 20 to 45 degrees is told too, to its side, at a fork where another way no less important than the line's
  leads straighter on, by 10 degrees and 3 m aside within 10 m: who goes on by themself goes wrong. Not a driveway or
  a field track off the road the line goes on by, and only of a line that lies on the ways (3 m): the noise of a
  recorded track would make forks of its own. On foot the hint knows only left and right: at 4 % of these forks
  another way turns off to the same side by more than the line, and it is not told which of the two.
- Along the trails of Carinthia 3.65 hints per km on foot became 1.21, 1.67 by bicycle 0.95; none at a fork was lost.
  Of the forks where another way leads straighter on 941 of 8713 on foot are not told (2000 before), by bicycle 256 of
  1961 (498).
- The way to the track's first point: farther than 60 m, the approach (see
  [Approach to the start](#approach-to-the-start)), not part of the track's route; nearer, or without maps or
  a route found, straight from the user as the phone's.
- A trail is a place on the map: its card's button is the blue flag "To here" (O2). The route goes by the roads to the
  trail's point nearest to the user, or to the start chosen, straight and of all the trail's lines, those of the neighbour
  maps too, not to the point tapped; the finish has the trail's name. By the trail's way of travel; with a route of points
  planned, as any place: its finish moves, its stops and its way of travel stay, and while a destination is added the
  trail is that one, nearest to the finish before.
- Nearer than 25 m the user is on it: "Already on the trail" for 6 s, no route, a planned one stays.
- Without a position the route waits for one, or for a start chosen on the map, as to a place; the nearest point is of
  where the way comes from then.
- Along the trail only from its page: "To here", "Show on map" (the whole of it), then "Follow the trail" with the
  direction and the way of travel, its heights.
- A trail of "Trails nearby" opens on the map, whole, with the same card.
- Several trails under the finger are flipped through by the arrows at the sides of the map, between the buttons at the
  top and those at the bottom, so that the card has its whole width for the name. The zoom button makes way for them.

Core: `RouteBuilder::BuildTrack`, `BuildTrackWithApproach`, `BuildTrailRoute` (with the approach),
`FindTrails`, `BuildTrail`; `GetNearestTrailPoint`, `kOnTrailMeters`, `Notice::OnTrail`; `track_hints.*`
(`UpdateTrackHints`, `IsPlainBend`, `GetForkAngle`: the ways are read once for the bends within 500 m).

watchOS: `Navigator.follow(track:...)`, `changeDestination(to:at:)`, `buildWaiting`; `AppModel.route(to:)`, `open`,
`showWhole`; `TrailScreen`, `TrailFlipButtons` in `NavigationPreviews.swift`.

Wear OS: the [card](#the-one-card-over-the-map) at the bottom (`Lens`) is a lens on a round screen, a strip of the full
width on a square one, as high as its lines need inside the rim; the buttons around it are placed by `BottomPlaces`
(`BottomPlacesTest`). `TrailsState`, `TrailScreens.kt`, `Navigator.follow` (`Course`), `WearRouter::FollowTrail`,
`FollowTrack`; `TrailGoal`, `Navigator.routeTo`.

Tests: `RouteFollower_Track`, `trails_tests.cpp` (`Trails_NearestPoint`), `TrailGoalTest`, `OpenCardTest`,
`route_builder_tests.cpp`: `RouteBuilder_TrackApproachRealMap`; `track_hints_tests.cpp` (`TrackHints_*`).

By hand, in Klagenfurt (46.62128, 14.28600): "Trails nearby", "Wanderweg 34": 1.0 km to it; "Lendkanalweg": already on it.

Regression checks: at Weißensee (46.70677, 13.31698) "Trails nearby", "26a", followed on foot: at the start the panel
tells the left turn in 160 m; round the bends of the serpentine below no tap and no turn, only the next fork's.
At Hermagor (46.63005, 13.37197) "Hermagor - Radnig": "left" in 220 m, where a path goes straight on.

History: the approach apart after step 2, 0c7e1b7, 53347c8.

## Approach to the start

What the user sees: when a route's, a track's or a trail's start is far (over 60 m), the way there is the
approach, apart from the route: a green dashed line (over a white outline, thinner than the route); in the
route overview "To the start • 860 m • 11 min" and the switch "Approach in the workout"; while on it the
usual turn notices and at the bottom "To the start 860 m"; at the start a tap and "Route start" for 4 s, the
dashed line gone, the route guided from there.

Rules (the user's decisions, December 2026):
- Everything before the route's start is the approach: a start chosen on the map ("Route from"), a track's or
  a trail's first point. Starting at the user, there is none: within 60 m of the start the route starts at the
  user (as OsmAnd rejoins a track by a route only beyond 60 m).
- The approach is the shortest way by the map for the route's way of travel (on foot, by bike), built when the
  route is planned, so it is in sight before the start. Planned from a chosen start without a position yet, it comes
  with the first one, the route as it is; the guidance starts only after it, also from Go's wait. Without it the user far
  from the start would be off the route at once, led straight to the finish.
- The route's length, time, heights, difficulty, surfaces and progress are its own; the arrival in the
  overview counts the approach's time too.
- The approach ends within 25 m of the route's start, also reached another way than the approach's.
- It also ends on the route itself, wherever the user joins it (C0-1): positions within the route's matching corridor
  (20 m on foot, 30 m by bicycle, wider by a worse fix) going at least 10 m along it, and farther than the fix's
  error, for at least 70 % of the way between them; the route goes on from there. Gone against the route there before, from
  where the user turned back to go along it. Crossing the route, a jump or
  standing beside it does not end it, so an approach to a far start still leads there (`Guidance::JoinsRoute`).
- A recovered navigation's line goes on from its journaled progress (`GetResumeLine`: from the user's point on the
  line, the next turn still a turn), entered from the user with no approach to a start behind.
- Off the approach for sure, a new approach from the position (the same pauses as rebuilding a route); the
  route is kept.
- The workout: by default measured from the route's start (the session, when Health allows one, runs from the
  start of the guidance, its measuring waits); with "Approach in the workout" from the user's
  start. The choice is kept.
- The phone's route taken over far from it has the approach too: to its start, or back to it when the phone was on the
  way along it ([The phone's route](#the-phones-route)).
- The question "via the start or without it" on starting from a chosen start is gone: the approach is always
  there, the user may go to the route another way.

Core: `RouteBuilder::BuildApproach`, `BuildTrackWithApproach`; `libs/wearable/guidance.*`: `Guidance` (the
approach's `RouteFollower`, then the route's), `State::m_onApproach`, `m_toStartMeters`, `m_toStartSeconds`,
`Notice::RouteStart`; `UserLayer::SetApproach`.

watchOS: `MWMWatchRouter` (`buildApproachFrom:`, `approachLatLons`, `approachDistanceMeters`,
`approachTimeSeconds`, the state's `onApproach`, `toStartMeters`, `toStartSeconds`), `MWMWatchMap
setApproachLatLons:`; `Navigator` (`approach`, `isOnApproach`, `isRouteStarted`, `includesApproachInWorkout`,
`didReachRouteStart`, `buildLateApproach`, `rebuildApproach`), `WorkoutSession.start(for:collecting:)`, `beginCollecting()`;
`RouteOverview` (`approachRow`, the switch), `RemainingView` ("To the start"), `MapScreen` ("Route start").

Wear OS: the same core; `LateApproach.kt`; the workout's measuring from the route's start with Health
Services.

Tests: `GuidanceSimulation_LateApproach`, `NavigatorPlannedTest` (`theApproachComesWithThePosition` and after it),
`WatchBridge_PlannedRouteIsBackWhenAnotherIsNotBuilt`; `guidance_simulation_tests.cpp`: `GuidanceSimulation_ApproachThenRoute` (on the approach the route's
progress 0 and the way to the start shrinking, one "route start", then the route's two turns and its end),
`GuidanceSimulation_StartReachedAnotherWay`; `route_builder_tests.cpp`: `RouteBuilder_TrackApproachRealMap`
(no approach without maps or within 60 m; from 800 m an approach of 1.2 km by the streets, 49 points, the
longest leg 118 m; the track's route its own length); `user_layer_tests.cpp`: `UserLayer_Approach`.

Regression checks: in Klagenfurt (46.62128, 14.28600) a long tap on the trail "Wanderweg 34" to the west, on its page
"Follow the trail" on foot: the route 16.4 km (the trail), the overview "To the start 860 m • 11 min" and the switch;
Start: the green dashed approach along the streets, "To the start 860 m" at the bottom.

History: after step 2 of the plan.



## The main menu

What the user sees: what goes on now first, without a header and only when there is something: Stop, or the phone's
route, or "Go on with the watch" and the phone's Stop, then "Clear the direction". Under it three groups:
- Start: Record Track, Round trip.
- Route to a place: Search, Bookmarks and Tracks, Trails nearby.
- More: History, Maps, Map Styles and Layers, Share My Location, Settings.

Rules: the core's, one for both watches.
- The groups come as rows of the flat list, each before its own rows, as in the settings: a new row or group is added in
  the core, the platforms only name and draw it.
- While a recording runs there is no "Record Track"; Round trip stays, so no group is ever without a row. Without a
  position there is no "Share My Location".
- "Map Point" is only in the menu of an outing, where a tap on the map opens no card; without one a tap or a long tap does
  it. It is called as the card it opens. The button with the check mark and the screen reader's action stay "Pick a
  point": there it is what is done.
- "Trails nearby" lists only the trails; the round trip is a row of the menu, not of that screen.
- During an outing its [cards](#cards) take the menu's place, with a few of its rows, without groups.

Core: `screen_lists.*` (`GetMenu`, `MenuEntry`: `StartGroup`, `PlaceGroup`, `MoreGroup`).

watchOS: `MenuScreen` and `TrailsScreen` (`ListScreens.swift`), `RowGroup`, of the settings too. Strings
`watch_menu_start`, `watch_route_to_place`, `watch_menu_more`.

Wear OS: `MainMenu` (`WearApp.kt`), `MenuScreen`, `MenuHeader` (`ListScreens.kt`), `TrailsScreen` (`TrailScreens.kt`).

Tests: `screen_lists_tests.cpp` (`ScreenLists_Menu`, `ScreenLists_MenuGroups`: every state), the entries' names in
`enum_names_tests.cpp` and `EnumNamesTest.kt`.

Regression checks: on the smallest round watch and on 40 mm: the menu opens at its beginning, the crown or the bezel goes
over the headers to Settings; every row opens its own screen and "back" returns to the same place of the menu; Round trip
builds a loop and starts it; recording, the first row is Stop and "Start" has Round trip alone.

## Cards

What the user sees: the outing's controls as small cards, two by two, one move from the map: Pause (Continue while
paused by hand) · Mark · Back · Stop; Lap under them only with laps on. A card that does nothing now is pale and keeps
its place. Stop asks once, as set. After them the metrics (on watchOS a row, "Details", to their pages), and last
Map Styles and Layers, Share My Location (once there is a position) and the Settings: the rest of the menu is for after
the outing (the owner's choice of 2026-12-23 and 2026-12-24).

A mark is a place on the outing, "I was here": one press drops it where the user is, also while paused, with a tap, "Mark
3" for 4 s and a badge on the map at once. It is also saved to My Places, named by its time.

Rules: the core's, one for both watches.
- Within 15 m of the last mark it is the same mark: told again, not dropped nor saved again.
- On the approach to a route's start, where nothing is counted yet, only Stop works. The Action button saves the place alone there.
- Until the outing ends a mark is its badge alone on the map, the saved place's heart is not drawn under it (`UserLayer`).
- The notice waits after a lap's, before what is told in passing. It is never lost: near a turn, or while something more
  important is told, it waits, and has its 4 s in a row once there is room, with the wrist up and no other screen over
  it; of two marks the last one is told.
- Dropped while the position is lost a mark waits for the next one: the lost position's notice says so instead of its own
  words, "Mark 3 waits for GPS", as long as it waits. So does a mark dropped before the first position, after a relaunch
  too. Pressed again meanwhile, it is the same mark. No position in the whole outing: it is dropped with the end.
- During an outing the app's menu is out of reach, the owner's choice of 2026-12-23: the rest of the app waits for its
  end. Only the layers, sharing the position and the settings are there, a row each.

Core: `screen_lists.*` (`GetCards`, `GetOutingMenu`, `GetPages`: the cards first), `WorkoutSession::DropMark`, `GetMarks` (journaled),
`GetMarkToTell`, `OnMarkTold`, `GetWaitingMark`, `Notice::Mark`, `UserLayer::SetOutingMarks`.

watchOS: `Cards.swift` (`OutingCards`), first of `NavigationStatsScreen`'s pages; `StopNavigationButton`;
`Navigator.cards`, `dropMark`, `marks`, `markNotice`, `waitingMark`, `onNotice` (`SeenNotice` tells it, of the map or the
cards, whichever is seen); `AppModel.markPlace` (the card and the Action button);
`MapModel.setOutingMarks`; strings `watch_mark`, `watch_back`.

Wear OS: `Cards.kt` (`OutingCards`), first of `NavigationScreen`'s list; `Workout.dropMark`, `WorkoutEvents` (`markNotice`, `waitingMark`);
`AppSession.markPlace` (the card and the extra button); `MapRenderer.setOutingMarks`.

Tests: `screen_lists_tests.cpp`, `user_layer_tests.cpp`, `side_panel_tests.cpp`.

Regression checks: record a walk, a tap on the panel, then a swipe over it: the cards, at their end Layers, Share My Location, Settings; Pause, Continue; Mark, twice: "Mark 1" both times,
one badge on the map.

## Back to start

What the user sees: the Back card, more than 50 m from the outing's start or its last mark. One press leads back at once;
when both are away, one question: to the last mark or to the start. The outing goes on. The setting "Back
leads" (Settings, Outing): the way I came (the default), the shortest route, or ask each time, then the question's rows
tell both.
At the start the outing ends, as at any finish. At a mark it goes on (the owner's decision, 2026-12-24): the usual tap,
voice and "You have arrived!" for 4 s, the route gone from the map, the recording as before; Back then leads to the start.

Rules: the core's, one for both watches.
- Asked for on the way, the route followed stays till the way back is there: its line, stops, panel and numbers, with
  the "Building…" card beside them and the position over it (`GetFollowedAnchor`). The one router is busy, so the
  numbers to the turn and the finish stand still meanwhile; the newest position waits, the map turns along the user's
  own course ([the position on the route](#position-on-the-route)). Not built, by the cross, a
  failure or a map missing, the guidance goes on from that position: the stops passed stay passed, nothing is told
  twice, the recording was never touched, the message is over it. No stop is skipped, nothing is rebuilt and the map
  does not zoom by itself meanwhile.
- The followed route's file changes only once the way back starts: killed while it is built, the outing comes back with
  the route followed before.
- Along the track: from its last point to the target's first pass (within 25 m, once 50 m away), with its small bends left
  out (5 m). Loops stay as walked. What was walked there and back (within 20 m of itself) is left out: on the way home
  already, Back leads on home. It takes 100 m of it, 25 m from the user on: the legs of hairpins are as near.
- Where the GPS jumped to and came back from is left out too, and a gap or a jump on one of the two walks does not keep
  the other from being left out.
- A break is where the way is not known: over 60 m not counted, or across a GPS gap. A way is built there by the roads,
  straight where none lead, and drawn as an approach: it is only a proposal. Off it nothing is told, another way over the
  break is built, the rest stays.
- After a kill the breaks come back with the route; killed inside one, the way begins at its end, from the user.
- Which of the two it leads to is kept with the route over a kill. Killed after the arrival at a mark, the outing comes
  back as a recording, with no route missed (`WorkoutSession::IsNavigation`, journaled by the arrival).
- The history names the outing as without Back: the route followed before, the workout's own name, or where it began.
- The progress line goes on after a kill from what was done before it, on any route followed.

Core: `way_back.*` (`GetBackChoices`, `GetWayBack`, `GetResumeWayBack`), `WorkoutSession::OnArrival`, `IsNavigation`,
`RouteBuilder::BuildWayBack`, `RebuildWayBack`, `Guidance::GetBreaks`, `UserLayer::SetRoute` (its breaks).

watchOS: `Navigator.backChoices`, `goBack`, `coming` (the one built on the way), `rebuildWayBack`, `routeBreaks`,
`FollowedRoute.breaks`, `backMark`; `WaysBack` (`Cards.swift`); `SettingsScreen` (`.backLeads`); strings
`watch_back_to_mark`, `watch_back_to_the_start`, `watch_back_leads`, `watch_back_ask`,
`watch_back_same_way`, `watch_back_by_route`.

Wear OS: `Navigator.goBack`, `coming`, `Workout.backChoices`, `wayBack`, `WayBack.kt`; `Guide.rebuild` (another way over
a break);
`Workout.endsAtArrival`; `FollowedRoute.resumeWayBack` (its breaks and `backMark` are in the file);
`BackDialog` (`Cards.kt`), `BackLeadsScreen`.

Tests: `way_back_tests.cpp`, `user_layer_tests.cpp`, `TrailTest.kt`, `FollowedRouteTest.kt`; the route followed kept:
`WearBridge_FollowedRoute*`, `WatchBridge_FollowedRoute*`, `NavigatorPlannedTest` (`onTheWay…`, `killedWhile…`).

Regression checks: follow a route, Back, the cross while it is built: the guidance goes on. Record a walk, a mark, a
pause by hand over 100 m of it, walk on; Back: the question; to the start:
the breaks are dashed; walk off inside one: a new way; kill the app: Continue leads on, the breaks still dashed. Back to
the mark: "You have arrived!", no summary, the time and the distance go on; then Back to the start: the summary there.

History: eeaf11f; by the core, with marks, in stage H.

## Compass button and map orientation

What the user sees: while the map is turned the position button is a compass (the owner's choice, 2026-12-29; until
then a needle): in the middle the letters of the side the top of the watch looks at, by the rim the needle's two ends,
red at the north and white at the south, two tones each. Both by the watch's compass, whichever way the map is turned.
On a map north up it is the position's arrow; while the position is looked for, smaller inside the ring.
- Map moved: a tap brings it back to the position.
- On the position, not navigating: a tap turns the map with the user (heading up), another back north up. Moving the
  map ends it: the map stays turned as it was, the next tap brings it back to the position, north up. Without an
  outing it turns along the compass; on a recording along the way, however the watch is held,
  as navigating (the owner's rule, 2026-12-24; along the compass until then).
- Navigating: the map turns by the way (the course; standing, the last course is held 8 s, so the wrist's turns do
  not turn the map at each stop; then, and before the first course, the compass; with neither it is north up, the
  position in the middle, or stays as it was); a tap turns it north up, another back. Each navigation starts turned by
  the way.
- On a map turned so the position's arrow always looks up: by the compass too once the map goes by it. North up it keeps
  the outing's last course.
- The Compass setting off: no compass at all (the sensor off), the position's arrow turns only with the movement. On an
  outing the button turns the map along the way and back north up as with the compass on (the owner's decision,
  2026-12-24; until then it only brought the map back to the position): before the first direction the map stays north
  up, the position in the middle; standing it stays as it was, and the button shows the map's north. Without an outing
  the button only brings the map back to the position (`MayTurnMap`). Switched off on a map the compass turned, the map
  goes along the way, or north up until the next course; as the outing ends, north up.

Rules:
- The map's heading changes only by 5° or more (fewer frames). A north up map is not turned by the
  compass; the mark at the position still is.
- One heading for both watches, smoothed in the core (`wearable::PositionHeading`, D-D, 2026-12-21): the compass's
  look and the GPS course each by a time-weighted circular mean (a mean of unit vectors, so 359° and 1° give 0°).
  The compass: a mean of 1.5 s, so that the wrist's swing of ±30° while walking stays within some ±5° and the
  magnetometer's noise under 1°; a turn goes through when the mean of its last 0.25 s is 30° off or a smaller look is
  held a second (8° or more), 90 % of a quarter turn in 0.7 s. The course: a mean of 3 s, each course counting a
  second at most (rare ones, the power saved, as much as frequent ones); a turn when two courses in a row are 30° off,
  90 % of a quarter turn in 1.7 s, one wild course moving it some 20°. While the workout's session (else the map's
  `PositionTracker`, the same stop) says moving, the course is trusted from 0.5 m/s: a climb's switchbacks at
  0.7 m/s are followed within 1.9 s of each hairpin (review 8 P0-1); where nothing tells the moving, from 1.0 m/s
  until below 0.5 m/s. Slower or standing, the last trusted course is held 8 s, never a standing GPS's, then it is
  gone; without any position, after 60 s (review 8 P1-3). Without the GPS's course, the course of the last positions:
  two steps in a row the same way (within 45°), each beyond 10 m and both fixes' accuracies, trusted by the GPS's
  speed when it gives one, never a single jump (review 8 P1-4). NaN in a reading or a fix is ignored. The power plan's
  heading filter of 5° is applied by the core on both (watchOS's system does it again before).
- Those 8 s count from the stop itself, not from the automatic pause some 13 to 23 s later (Wear recheck 4, P3-1). By
  the GPS's speed below 0.5 m/s; without it by the positions (`PositionHeading::FindStop`, `GetSilentStop`, our
  choices): their even way over 8 s or more is under a quarter of the speed before, three of its errors added; or, with
  a distance filter, no position for three times the time one was due in. The automatic pause's own rule is unchanged.
  With a position each 5 m the course is gone 7 to 10 s after the stop on foot, 8 s by bicycle; 14 to 21 s on foot
  with one each 10 m (the saving GPS); on noise of 3 m some 21 s on foot, 13 s by bicycle. It was 20 to 23 s on foot with
  one each 5 m, 28 to 30 s with one each second. On such noise on foot the course is lost on the way for some 8 s once in some 15 minutes,
  the map then going by the compass; on 1 m never.
- After that stop only a clear way sets off anew (below), so a jump of the GPS does not turn the arrow back (P2-1:
  noise of 3 m with a position 11 m off).
- Turned back without the GPS's course (`PositionHeading::FindNewWay`, our choices): while moving for sure, the positions
  of the last 30 s are fitted by an even way, a bend and an even way back, and by the way before and standing since then.
  A turn is 135° or more, as fast as before (0.6 to 1.6 times), 8 m back already, and five times nearer to the
  positions than standing is. On foot the arrow turns 6 to 8 s after the user, by bicycle 2 s; on noise of 1 m 9 s (13 at
  most), of 3 m 16 s. Until 2026-12-24 it was told by the ends of the way: standing, with a position each 5 m only,
  noise of 3 m was taken for a turn, as the stop itself is told some 27 s late on such noise. So a step against the
  course (more than a quarter turn off it) also waits until it is five times the positions' own noise. Standing a
  minute on noise that wanders by 3 m the arrow and the map do not turn; by 4 to 6 m at up to 1 stop of 100 on foot (it
  was 16 to 51).
- Set off after a stop without the GPS's course: the session tells the moving 15 to 30 m late (the automatic pause's
  own rule, unchanged), but the way is told before it, by the same fit: at least 4 positions, 0.7 m/s, 10 m already,
  eight times nearer to the positions than standing. On foot the arrow and the map go along the way some 11 s after the
  user set off, 12 at most without noise (15 back the way they came), instead of 27; by bicycle 3 to 4 s instead of 7.
  After any stop of 10 s or more, so also right after the automatic pause, the map does not go back to the compass on
  the way. The way is kept until the session tells the moving. The same with the GPS's course (since 2026-12-26):
  where the GPS's speed is not exact enough for the session, as on the watch simulator, it waited for the session's
  moving, 25 to 30 s. With a position each 10 m (the saving GPS) it stays 20 s. Standing 3 minutes on noise of 3 to 4
  m it is taken for a way at up to 1 stop of 100, of 6 m at 6 to 17, most of them where the automatic pause itself
  ends by such noise.
- What each compass gives: watchOS's `CLHeading` is fused and tilt-compensated by the system, comes only on changes
  of the heading filter, with `headingAccuracy` (negative: no valid heading, not passed). Wear OS's rotation vector
  fuses the magnetometer, gyroscope and accelerometer, some 16 readings a second, with the sensor's accuracy status
  (unreliable, an uncalibrated magnetometer: not passed). Neither's accuracy weighs the mean yet.
- Without a compass the position button shows the map's north.
- The letters and the ends are of one number, the north on the screen, so they never tell different sides. Eight
  sides; the letters change 5° past the edge of two, the ends turn by steps of 5°, each step kept until a whole one
  off, at once as the needle did (`GetCompassSide`, `GetCompassTurn`). Nothing else draws the button anew: standing
  with a trembling wrist, some ±4° of the look, the needle was drawn about 66 times a minute, this not once
  (`PositionHeading_CompassOfATremblingWrist`). The guidance's arrows still turn by a degree.
- Shares of the button's height, ours, chosen by eye: one letter 0.38, two 0.27, an end 0.14 wide and 0.13 high, its
  tip 0.04 from the rim. The red end is at most 30° from the middle of the letters' side. Both are drawn as outlines
  around their middles, two smaller in a language whose widest would come nearer than 0.03 to an end. With the
  systems' fonts none does: the nearest are the Hungarian "DNy" on Apple Watch and the Japanese "北西" on Wear OS,
  1.5 and 1.7 pt of a button of 32 pt. watchOS's circle is the system's, 30 pt on 40 mm and 37 pt on 49 mm: the face
  takes the height the bar offers.
- On Wear OS the circle of the buttons over the map is 0.7 opaque on a dark map and 0.65 on a light one: at 0.5 the
  map's names were read between the letters. watchOS's glass blurs what is under it, but on a light map it is light:
  white on it had a contrast of 3.2 on 40 mm and 2.7 on 49 mm. There every button of the bar over the map, the menu, the
  position in all its states and the cross in its place, has one disc of the panel's color under its sign, 0.35 opaque,
  of the whole circle (`onMapBar`): 6.5 and 5.7 at least (the owner's choice, 2026-12-30). While the position is looked
  for the disc keeps its size, only the sign is smaller. The circle of the zoom button is its own, a little darker: 7.9.
- The letters are those of the maps and the weather of each language (`watch_compass_*`), two at most, "Ny" being one
  in Hungarian. Without such short ones, the Latin N, NE, E…: Ukrainian and Belarusian (their "ПнСх" has four),
  Hebrew, Persian, the languages of India and others. The screen reader tells the side's whole name.
- The position's mark is one family of two marks in all four views (the user's choice, 2026-12-23; until then the
  dot and a triangle everywhere but navigating and moving, see
  [step 19](WEARABLES_PLAN.md#step-19-where-the-user-looks-and-where-the-user-goes)):
  - On an outing (a route, the approach to it, a way back, a recording without a route; on Wear OS the phone's
    guidance too) the arrow where the user goes, moving, standing or paused; the circle of the accuracy
    only under a poor one (below). It is the core's trusted course (the GPS's, else the last positions'), on the route
    along it, as [the position on the route](#position-on-the-route). That course is gone 8 s after a stop, but the arrow keeps the
    outing's last one, and no other's: a new outing begins without the course held from before it
    (`PositionHeading::SetOuting`). Before the outing's first course it points where the watch looks, by the compass;
    also once the course is gone, on a map turned with the user, so that it looks up on it always.
  - Without a compass either (its setting off, no valid reading, the simulator) the outing's arrow points the last way
    known at all (`PositionHeading::GetLastWay`): the GPS's course from 0.5 m/s, though the session does not tell the
    moving yet, else the way from before the outing, however old, as the turned map stays too. So a recording begun on
    the way has its arrow at once, one begun standing with the first position of the way. Until 2026-12-26 it was the
    dot for 25 to 30 s, on a map already turned.
  - Along the route is within a quarter turn of it as it goes now, or as it went where the course's own positions are
    from: the course lags the route's turns by some 20 to 30 m when the GPS gives none, 3 s with the GPS's (our
    choice), and two turns close by would swing the arrow and the map there, back and there again.
  - Looking at the map without an outing, a route only planned too: the dot over the circle of the accuracy and,
    just off it, the arrow's tip where the watch looks: the compass only, never the course.
  - No direction known, on an outing too: the dot alone (on an outing only standing, without a compass, before any way).
- The arrow's tip at the dot is the arrow itself, smaller (4 to 9 points of size), so with its angle and notch; the
  dot's radius is 6. As an outing begins, the tip grows into the arrow for 0.35 s, turning to the way, and the dot
  shrinks under it; as it ends, back.
- Both are filled with the look's `m_position`, their edge outside the fill is of its `m_positionRim`: the route's
  blue with a white edge of 1.5 points on Light; white with a dark hairline of 0.5 points on Dark, Neon Blue and
  Roadster.
- The circle of the accuracy (the owner's choice, 2026-12-26; until then none on an outing):
  - Without an outing always. On an outing from worse than 20 m until 16 m or better again, so that a good signal keeps
    the map clean and one around the bound does not blink.
  - Its radius is the accuracy, but at most 0.42 of the screen's shorter side (our choice): on a walk's zoom that is
    some 30 to 35 m, so a poorer one is not told apart, only that it is poor. Uncut, 80 m tinted the whole map, without an edge to see.
  - It follows each fix while the map is seen, standing too. The distance filter (10 m looking at the map, 5 m on an
    outing) keeps the fixes of a user standing back, and the circle of the first one, 80 m, stayed until the first
    steps. So a second request without the filter runs beside the first, for this circle alone
    (`PowerPlan::m_followsAccuracy`): the recorded way, the guidance and the mark's own place go by the filter's fixes
    as before. Not on a rest, nor with the wrist down or a list over the map.
- Before the first position a ring turns by the edge of the position button, while a position may come: not without the
  location access, nor with the location off. With reduced motion it stands still, of dashes. Once a position is lost
  the mark is dimmed, without the ring, as on the phone: its button turns only until a position is known, and a silent
  GPS makes the arrow gray.
- The position lost, the mark is dimmed; so is a recovered workout's last journaled position before the first fix.

Core: `position_mark.hpp`: `PositionTracker` (moving and lost), `PositionMarker` (which mark, its sizes, its glide and
its circle), `GetAccuracyRadius`; `position_heading.hpp`: `HeadingMean` (one source smoothed), `PositionHeading` (the
look, the trusted course, `GetWayCourse` along the route, the speed), `GetMapTurn` (along the way on an outing, along
the compass without one), `MayTurnMap` (the button turns the map), `TurnMap` (where the map turns, by 5°),
`GetCompassSide` and `GetCompassTurn` (the button); the heading is passed to the renderer: `MWMWatchMap.setHeading`.

watchOS: `MapModel.tapPositionButton`, `isHeadingUp`, `isNorthUpNavigating`, `usesCompass`, `compassFace`, `north`
(`NorthOnScreen`), `updateMapHeading`, `bearing`, `positionMarker`, `updateMark`, `positionHeading` (`WatchHeading`),
`updateLayer`, `isMoving`; `MWMWatchPosition`; `MapScreen.locationButton`, `CompassButtonFace`, `MyPositionMark`,
`PositionArrow`; `AccuracyFollower`, `isLocating`, `LocatingRing`; `SettingsScreen` ("watch_compass").

Wear OS: done, the same states and rules: `android/wear/.../map/MapModel.kt` (`tapPositionButton`, `updateMapHeading`,
`bearing`, `positionMark`, `aimMark`), `MapTurning.kt` (`isHeadingUp`), `ShownPosition.kt`, `PositionMarker.kt`,
`PositionHeading.kt` (the core's look, course and speed), `MarkTracker.kt` (`isMoving`),
`WearMapNative.nativeTrackerState`, `nativeMarker*`, `nativeHeading*`, `nativeMapTurn`, `nativeTurnMap`,
`CompassFace.kt` (`NorthOnScreen`), `CompassNative`, `CompassButtonFace.kt`, `PositionArrow` (`MapButtons.kt`),
`PositionPainter.kt` (the dot and the arrow), `PositionSource` (`LocationSource.kt`), `AppState.isLocating`,
`Locating` (`MapButtons.kt`). The heading from the sensor manager's rotation vector, turned to the true north by
`GeomagneticField`. The Compass setting comes with the settings screen. Checked on the three emulator sizes with the
emulator's magnetic field turned (`adb emu sensor set magnetic-field`). The dot with a beam came here first
(2026-12-15), to watchOS on 2026-12-16; the triangle replaced the beam on 2026-12-20 (seen on the large emulator). The
button is a 32 dp circle in its 48 dp.

Tests: `position_mark_tests.cpp` (`PositionMark_EveryCombination`, `PositionMark_StandingKeepsTheLastDirection`,
`PositionMark_ANewOutingInheritsNoDirection`, `PositionMark_LooksUpOnATurnedMap`,
`PositionMark_TheTipGrowsIntoTheArrow`, `PositionMark_OneFamily`, `PositionMark_Angles`, `PositionMark_PoorAccuracy`,
`PositionMark_AccuracyFollowsTheLatestFix`, `PositionMark_AccuracyRadius`, the tracker's moving and lost),
`power_policy_tests.cpp` (`PowerPlan_FollowsAccuracy`), `PositionSourceTest.kt`; `position_heading_tests.cpp`
(`PositionHeading_SetOffWithTheGpsCourse`, the noise's spread, the wrap at north, the wrist's swing, quarter and half
turns of the compass and of the course, sparse courses, along the route and its turns close by, the speed's
hysteresis, standing with the wrist turning, no compass, the map turned with the Compass setting off, the compass's
sides and steps, the derived course, standing on the recheck's noise with a jump, the course gone soon after the stop
and going on after one); `compass_cases.hpp`, one turn of the wrist asked of the core and of both bridges;
`CompassLettersTest.kt`; regression checks.

Regression checks: tap the button off the position, on it, again; walk west (`simctl location start`): the map with
the way up, the button's W and its red end to the right; navigating, tap: north up, tap: back. The arrow's tip at the
dot on a watch with a compass (the simulator has none: check it with a heading set in code): turns with the wrist,
standing and walking without an outing, never the large arrow then; on a route and on a recording without one, on foot
and by bike, the arrow alone, still there minutes after a stop, the same way.

The switch to north up and back glides as the map's turns along the way do (`MapModel.updateMapHeading` sets
the heading the map turns to, 0 for north up; it jumped before while navigating).

History: 5fd9bd0, d89e94a, 90ab2c8, 28d0749; the glide to north up after step 7.

## Smooth movement

What the user sees: on a bright screen the position's arrow, the map following it and the map's turn glide to
each new position and heading at the screen's rate instead of jumping (most visible with the saving GPS, a
position every 20 m, and at the map's turns); the position button brings the map back to the position
gliding, also its turn and the position's place on the screen on an outing:
low while the map is turned along the way, in the middle north up (the core's `IsPositionLow`). With the wrist down no
map is drawn (see [Always On](#always-on)); the camera follows the latest position at once, so the map is
there when the wrist comes up.

How: the watch has a GPU, but apps reach it only through the system's layers (no Metal; drape needs one,
and a GPU emulated on the CPU, as SwiftShader or Mesa llvmpipe, needs a JIT that watchOS forbids). So the map
is composed on the CPU now and then, into a frame bigger than the screen, and the screen's compositor moves,
turns and scales the last frame to the camera at every step, as tiled web maps (Leaflet) move their tiles and
the phone's drape moves its camera over the cached geometry. The position's arrow and the dropped pin are
layers of their own over it.

Rules:
- The drawn position, the map's heading and the mark's angle go toward the latest ones (the directions as the
  core smoothed them) by
  1 − e^(−t/τ): τ 0.3 s for the position (there within a second), 0.12 s for the turns (within some 0.4 s);
  done within 0.3 m and 0.5° (our choice).
- Steps every 1/60 s, only while anything glides; they move the last frame, they do not compose one.
- A step of the glides is drawn only once something on the screen has moved by half a pixel since the last picture drawn
  (`IsShiftSeen`): the farthest of the map's points by the screen's edge, of the arrow's corners, of the circles' edges.
  While the frames ahead would show nothing, there are no steps either, for up to 9 frames (`GetGlidePause`): the core
  goes through them on copies, so the map begins to turn at the same frame as without a pause. A reading of the
  compass, a position, a tap or anything drawn ends the pause, and the steps it left out are made up for (`StepMark`).
  The last picture of a glide is the exact one; a drag, the zoom and the way back to the position are drawn at each
  step.
- Frames are 48 points bigger on each side (our choice: a turn of some 14° around the position low on the
  screen still fills it); a new one is composed (at most 15 a second, as when
  dragging) when the moved last frame leaves less than half of that margin around the screen's corners, when
  the zoom changes, and at rest when the frame is turned or scaled (sharp again, the labels upright).
  Moved only, the frame goes by whole pixels and stays sharp.
- Wear OS: a picture without the map (the black one of the dimmed screen) drops the frame's recording, as the system
  drops any `RenderNode`'s that is not drawn: the next picture with the map composes it at once
  (`MapRenderer.isComposeDue`, `RenderNode.hasDisplayList`).
- Zooming, the map always goes with the finger: first blurred, then sharp. The blurred picture where nothing sharper
  is ready is the cover: 1 to 4 tiles (up to 7 on a turned or leaned map) of a level 3 to 5 levels out, which show the
  screen as if zoomed out by 3 more levels. They are rendered at rest, 0.3 s after the last zoom or drag, not while
  the battery is saved, and the cache keeps them, and the tiles of the view, whatever its limit. The level is the same
  for three in a row, so that zooming on needs no new cover each time (`GetCoverZoom`).
- The tiles are rendered in one queue for the view the map goes to, not for the one shown: first the cover's where a
  square has nothing to draw, then the view's from the middle, then the cover ahead. Another view: the rest of the
  queue is dropped after the tile being rendered. The first change of the zoom from rest tells where it goes, so its
  tiles are rendered at once; after changes in a row (less than 0.3 s apart: quick taps, the crown) only empty squares
  are filled until 0.15 s of quiet, the levels between would come too late to be seen.
- Zooming out, a frame is composed up to a level ahead of the shown zoom, by the crown as by the buttons: there is
  nothing around the last one. Where it ends inside the screen all the same, the next one is composed at once, not
  after 1/15 s.
- The crown and the bezel set where the zoom goes; the shown one goes there each 1/60 s by 1 − e^(−t/τ), τ 0.07 s,
  done within 0.005 of a level (our choice). With Reduce Motion at once. The clicks felt are those of the crown's own
  place.
- Back to the position as the phone's camera (drape's `animation_constants.hpp`): 7 screens a second, at
  least 0.35 s (as the panning here), eased out; farther than 1.5 s at once.
- Jumps over 300 m (a position fixed anew) and a screen not bright: the latest at once, a frame composed for
  it when the map is drawn.
- The map's heading still changes only by 5° or more (the target), the glide smooths those steps.

Measured in the simulator, the same 20 m-step walk with a drag (before → after): frames composed 110 → 8; a
navigation of 40 s with turns: 20 frames, most at its start and after the map's turns. A frame of the screen
with its margin takes about as long as one of the screen did (7–11 ms on a Mac).

Core: `tile_plan.*` (`GetCoverZoom`, `TilePacer`, `GetTilePlan`), `WearableFramework::GetTilePlan`, in
`navigation_screen.*` `GlideZoom` and `GetFrameZoom`, `glide_picture.*`; both apps only ask. `MWMWatchMap`'s
conversions between points and the map take the camera, so they are pure.

watchOS: `MapLayer` (the frame with its `MapCamera`, its `Placement`, the `Position`), `MapModel` (`camera`,
`frameCamera`, `cameraEnd`, `frameSizePx`, `cameraDidMove`, `frameCoversScreen`, `updateLayer`, `requestRender`,
`renderTiles`, `crownZoom`, `glideZoom`; `shownPosition`, `shownMapHeading`, `shownBearing`, `moveShown`,
`startAnimating`, `stepShown`, `isGlideSeen`, `pauseGlide`, `endPause`, `turn`; `showMyPosition`, `Returning`,
`followedCenter`;
`Constants.positionSmoothingSeconds`, `turnSmoothingSeconds`, `animationStep`, `frameMarginPoints`,
`returnScreensPerSecond`, `returnMinSeconds`, `returnMaxSeconds`, `smoothingMaxJumpMeters`), `MapScreen`
(`MapLayerView`, `MyPositionMark`, `PositionArrow`). Taps select from the labels of the last frame, the point taken to
its pixels.

Wear OS: done, the same rules and constants: the frame of the CPU renderer, 48 dp bigger on each side, is recorded
into a `RenderNode` (no bitmap: the replay stays sharp) and replayed on the surface's hardware canvas, moved, turned
and scaled to the camera, at each Choreographer frame only while anything moves; the position is drawn over it on
the same canvas (`MapRenderer.kt`: `isComposeDue`, `frameCoversScreen`, `drawScene`; `MapTiles.kt`: the tiles,
one for each picture while the map moves; `MapZooming.kt`; `Glide.kt`, `FrameSteps.kt`; `MapModel.kt`: `moveShown`,
`stepped`, `showMyPosition`, `Returning`). Evicted tiles are not recycled while a recorded frame may draw them.

Tests: `tile_plan_tests.cpp` (the cover's level, the steps of taps, the crown, a drag and of saving, the order, how many
tiles the cover and quick taps take), `navigation_screen_tests.cpp` (`NavigationScreen_GlideZoom*`,
`NavigationScreen_FrameZoom`), `glide_picture_tests.cpp` (a row of compass readings and positions gone through with and
without the rule: never half a pixel apart, the same at rest); regression checks.

Regression checks: walk with 20 m steps (`wearable_gps_simulator --step 20`, `simctl location start`): the map
follows, the arrow stays at the center, few frames composed (signposts "Frame"); drag fast: no empty edges until the
finger outruns the margin; tap − quickly eight times and turn the crown there and back: the map goes with the finger,
no empty squares, the ring of scale as large; navigating with turns: the map turns without jumps or empty corners, its
labels upright once it stops; the position button after a drag: the map glides back; long tap: the object under the
finger is selected; wrist up after Always On: the map at the position at once.

History: after step 2 of the plan; then the frames moved by the compositor and the gliding return.

## Always On

What the user sees: with the wrist down during navigation or a recording (a workout, or the background location
without one, keeps the app on screen, dimmed) no map and no workout metrics, only what to do next, light text on black:
- navigating, the next turn (its sign, the distance, the street after it), or the guidance's state instead:
  rerouting, route start, stop reached, turn around, off the route with the distance back (no arrow back: the
  compass is off with the wrist down); below, what is left in minutes and its distance ("To the start" on
  the approach);
- recording without a route, the minutes and the distance so far.
While the workout stands, its minutes stand too, and the panel's sign above them, or above what is left, tells why:
the user's pause, the auto-pause or no position (navigating, the lost position is told in the turn's place).
The time and the distance left are always whole: on a narrow watch the flag before them gives way, and "To the start"
goes above.
The guidance, its taps, the off-route rules and the rerouting work as on the bright screen. Raising the wrist
shows the map at the position with the details; a tap only wakes the screen.

Rules:
- No map frames with the wrist down: a dimmed map lit many pixels and cost a frame each second for a glance
  that looks for the next turn (the user's call; as Garmin Edge's "Hide Map" keeps the turn prompts, and
  Google Maps on Wear OS shows the next maneuver large in ambient). `wearable::GetPowerPlan`: `m_drawsMap`
  only on a bright screen.
- watchOS draws the dimmed screen only on its timeline's dates (up to each second during a workout), not on
  each change of the data (seen in the simulator; Apple's forum 712064 reports the same on devices). The
  dates (our choice): each second while the next turn is within 200 m or the guidance tells a state, so that
  they show at once; every 10 s otherwise, as the distance changes little; recording, each minute. Each
  minute alone would show going off the route up to a minute late. A new interval takes effect with the next
  date.
- Minutes, no seconds; no animations, no controls; little lit (Apple's Always On guide: fewer lit pixels,
  dim secondary content, no subseconds).

Core: `power_policy.*` (`m_drawsMap`; the dimmed map's labels and frame interval are gone).

watchOS: `AlwaysOnScreen` (`NavigationAlwaysOn.swift`: `interval`, `step`, `summary`), shown by `MapScreen` over
everything when `isLuminanceReduced`, the map's layer and the bottom bar removed then; `MapModel.updatePower`.

Wear OS: `ui/AlwaysOnScreen.kt` in ambient mode (`AmbientLifecycleObserver`), over whatever screen was open: the time,
the turn's sign large with its distance and street, the minutes and the distance left; without a navigation the time,
and an arrival not seen yet. It is drawn with the positions of the foreground service, which wake the watch, not by
`onUpdateAmbient` (about once a minute, for the clock): at once for a state of the guidance, a new turn and within
200 m of it, else every 10 s (`GlanceContent.isDue`). Off the route but not for sure yet, the last turn stays. On
screens that need it the content moves a few pixels each minute.

Tests: `power_policy_tests.cpp` (no map with the wrist down, guidance positions kept); `GlanceTest.kt`.

Regression checks: navigate and lower the wrist (the simulator's lock button): the turn's distance changes
every 10 s far from it and each second within 200 m; leave the route: off the route, then the new route's
turn; raise the wrist: the map at the position, the buttons back. Record a track: minutes and distance
centered. On a device: the battery over the same walk with the wrist down, before and after.

References: research notes "Always On в навигаторах" (local); [WEARABLES_REFERENCES.md](WEARABLES_REFERENCES.md).

History: after the smooth movement; replaces the dimmed map without labels of the power plan.

## Countdown before the start

What the user sees: Go on a planned route, or a walk or a ride in "Record Track", first shows 3, 2, 1 over the whole
screen, a large number in a ring that shortens, with a light tap on the wrist for each; at zero a stronger one, and the
outing begins. The ring shortens evenly, and each number grows in out of its half in 0.3 s as the one before goes the
same way back. When the system reduces motion, the numbers fade without the growth on Apple Watch; on Wear OS, there with
the animations removed too, the numbers and the ring just change. A tap on the screen starts it at once; Back, the cross
or a swipe to the right leaves without starting, the planned route as it was. "Countdown before the start" in the
settings (Outing screen), on by default.

Rules: the core's, one for both watches.
- Three numbers of one second each, as the watches' own workout apps (our choice): the time to lower the arm.
- Only before an outing the user starts. Not before what goes on or starts by itself: a route taken during an outing, the
  way back, resuming after a pause, a recovered workout, a route handed over by the phone, a start that waited for GPS.
- The outing begins at zero: nothing is recorded, and a planned route is not left, before it.
- The time is of a clock that counts in the watch's sleep. A late timer misses a number rather than makes the countdown
  longer; an early one does not tap a number again.
- With the wrist down it goes on: the taps come, the outing begins. The dimmed screen of Wear OS shows no numbers.
- From its beginning the positions are asked for precisely, and the heart rate is looked for, to have both by zero.
  Without a position by then the start waits for one as without the countdown ("Waiting for GPS…").
- The access to the location is asked for before it; Health's as the outing begins.
- The watch's extra buttons and the Action button, pressed during it, start at once.
- A recording begun [from the watch face or a tile](#from-the-watch-face-and-a-tile) always has it, switched off in the
  settings too: a touch by accident is called off by it. The extra buttons go by the setting.

Core: `start_countdown.*` (`IsNeeded`, `GetStep`: the number, the ring's share, the tap, the time to the next step),
`SettingsRow::StartCountdown` (`screen_lists.*`). Bridges: `WatchCountdownStep`; `SessionNative.nativeIsCountdownNeeded`,
`nativeCountdownStep` (`SessionNative.Countdown`).

Wear OS: `StartCountdown.kt` (the timer, a wake lock while it runs), started by `Navigator.start` and `startWorkout`;
`AppSession.countdownChanged` turns on the positions, `NavigationService` and the sensors
(`WorkoutSensors.warmUp`: Health Services' `prepareExerciseAsync`, not while an exercise goes on);
`StartCountdownScreen.kt`; `TurnTaps.countdown` (40 and 400 ms), whatever the setting of the turns' taps;
`MapSettings.startCountdown`.

watchOS: `StartCountdown.swift` (the timer and the screen), over any screen by `RootScreen`; started by `Navigator.start`
and `AppModel.startRecording`, the Action button's too. With Health allowed `WorkoutSession.prepare` prepares the
workout session, which warms the sensors up; the start goes on with it. Taps `click` and `start`.
Kept as "WatchStartCountdown".

Tests: `start_countdown_tests.cpp`, `screen_lists_tests.cpp`.

Regression checks: a recording and a planned route: 3, 2, 1, then the panel, with the heart rate there; a tap at 3 starts;
Back or a swipe: the map or the plan again, no workout; the wrist lowered at 3: the outing runs when it is raised; the
setting off: at once; a killed workout's Continue: no countdown.

History: stage J.

## Ready to go

What the user sees:
- Where the maps on the watch end: zoomed out (below zoom 10) their area tinted blue with its outer edge;
  zoomed in, a thin blue dashed line where they end (beyond it only the coarse world map). The borders
  between two downloaded maps are not drawn.
- A route that needs maps not on the watch: instead of an error, "Maps needed" with the phone's text, each
  map with its size and progress, "Download All", and "The route is built once they are on the watch": it
  is built again by itself when the last one arrives. Closing the screen drops it; the one planned before stays.
- A track or a trail leaving the maps: in the route overview, "No maps on the watch for part of the way"
  with the same rows; when they arrive the route is built again (better along the roads there).
- Before each system request for access, a short note of the app: what it is for and that the watch asks
  next, "Continue" or "Not now": the location at the first start ("Your location": the place on the map,
  routes, guidance; it stays on the watch), Health when a workout first starts, "Motion and fitness" when a
  navigation first needs to tell rests (the precise GPS paused to spare the battery). "Not now" asks again
  at the next start; the app goes on without it.

Rules:
- The maps a route needs are the phone's: `routing::AbsentRegionsFinder` (the regions of the points, and
  those the world map's graph of roads across borders goes through), so a route by the A10 from Klagenfurt
  to Salzburg needs Carinthia and Salzburg, not Styria the straight line crosses. As the phone's
  `AsyncRouter`, missing maps override the router's failure (an end on a map not there is "not found").
- A track's maps are those under it, looked up every 200 m at least (our choice); a trail's from the route
  built along it.
- The edge is the regions' borders without those two of them share: neighbour maps' borders in
  packed_polygons.bin have the same points (Carinthia shares 78 edges with Salzburg, 37 with Styria-Graz),
  so a shared border is dropped exactly, whichever way the rings run.
- Zoomed in the edge is 1 point wide, dashed 4/3 points (our choice: not a road or the route).

Core: `GetRegionsOutline`, `UserLayer::SetRegions` and `Project` (`user_layer.*`);
`RouteBuilder::FindMissingMaps`, `FindMissingMapsAlong`, `Build` returning NeedMoreMaps (`route_builder.*`).

watchOS: `MapModel.setRegions` with the borders of the maps on the watch (`MapDownloader.borders`);
`WatchCanvas` fills an area without stroking it when it has no outline; `MWMWatchRouter.missingMaps(from:via:to:)`,
`missingMaps(alongLatLons:)`, `missingMapsAlongRoute`; `Navigator.missingMaps`, `retryBuild`,
`dismissMissingMaps`, `mapsDidChange`; `MissingMapsScreen`, `MissingMapsSection`, `MapDownloadRow`, the
overview's section; strings `watch_maps_needed`, `watch_route_after_download`, `watch_maps_missing_along`;
`AccessNote`
(`WorkoutSession.swift`) shown by `RootScreen` for Health, `MapModel.isAskingLocation`, `answerLocation`,
`isAskingMotion`, `answerMotion` (in `updateMotion`), strings `watch_location_access_*`, `watch_motion_access_*`.

Wear OS: the same user layer and route builder; the same screens.

Tests: `UserLayer_Regions`, `UserLayer_RegionsOutline` (a ring alone, neighbours either way round),
`UserLayer_RegionsOutlineRealBorders` (Carinthia and Salzburg from the catalog); `RouteBuilder_MissingMaps`
(by the roads, with the map of Carinthia a route into Salzburg is NeedMoreMaps), `RouteBuilder_MissingMapsAlong`
(the order along a line, dense points).

Regression checks: at the Italian border of Carinthia (46.5265, 13.6990), zoom 11: the dashed edge where the
detailed map ends; zoom 8: the area tinted, its edge solid, no border between two downloaded maps. With only
Carinthia, a pin in Slovenia (46.2385, 13.6770), route: "Maps needed" with Slovenia West and its size;
"Download All" downloads it and the route (113 km by Villach) is built by itself (checked in the simulator).
The location note on a
first start (checked with the note forced in code, "Not now"; the system's request itself on a fresh install);
the motion note on a device only (the simulator has no motion data).

History: step 3 of the plan.

## Hands-free shortcuts

What the user sees:
- Double Tap (thumb and index finger; Series 9, Ultra 2 and later, watchOS 11) does the screen's main action:

  | Screen | Main action |
  |---|---|
  | The map, nothing selected | back to the position (then the compass's turns, as the button) |
  | A place's card | its actions; there, route to it |
  | A trail's card | route to it |
  | An end of the route asked for (its card) | the search |
  | A route built (its card) | start |
  | The route's overview | start |
  | A way walked, the phone's route | start along it |
  | Navigating, recording | open the outing's cards |
  | 3, 2, 1 before the start | start at once |
  | Lists, the metrics, the summary | the system's: scroll |

- The Action button of Apple Watch Ultra (Settings → Action Button → Workout → Organic Maps, "Record Track"): a
  press starts a recording of the kind last chosen in the menu's "Record Track" (a walk before any), the map at the
  position; an Action button set to Walking or Cycling before keeps that kind (the system keeps an intent the user
  configured);
  during any workout of the app (a navigation or a recording) a press drops a mark, as the [Mark card](#cards). A press
  during the [countdown](#countdown-before-the-start) starts at once.

Rules:
- One main action at a time (Apple: one per scene): the map's buttons take it only with no screen over the
  map, the position button only when neither a card nor the bottom bar has one.
- The Action button's intents are in the watch app itself, not an extension (Apple's Action button article);
  the start opens the app (`openAppWhenRun`); the in-workout press is donated at each workout's start
  (`donate(result: .result(actionButtonIntent:))`), only the last one counts.
- Pausing a workout (Action and side buttons together) is not offered.

Core: none.

Wear OS: the same table by the double pinch (Wear OS 7) and by the press of the watch's first extra button, where it has
one, while the app is in front: `MainAction.kt` (`rememberMainAction`, `MainActions`), `MapActivity.onKeyDown`. Held,
that button starts a recording of the kind last chosen in "Record Track", a walk before any, as the Action button
(`workout_session::GetStartKind`), or, during a workout, marks the place; the second extra
button's press too (`AppSession.recordOrMark`). Test: `MainActionsTest`; by hand
`adb shell cmd IWearGestureService gesture DoublePinch`, `adb shell input keyevent [--longpress] KEYCODE_STEM_1`.

watchOS: `WatchIntents.swift` (`WatchWorkoutStyle`, `RecordWorkoutIntent: StartWorkoutIntent`,
`MarkPlaceIntent`, `View.mainAction`), `AppModel.shared`, `startRecording`, `markPlace`,
`Navigator.beginActivity` (the donation), the `.mainAction` of `MapScreen.locationButton`, `SpeedDial`,
`MapCard`, `RouteOverviewScreen`,
the bottom bar's metrics buttons; strings `watch_workout_walk`, `watch_mark_place`
(cycling: `button_layer_cycling`).

Tests: none in the core; the built app's `Metadata.appintents` lists `RecordWorkoutIntent` with the
StartWorkout system protocol and `MarkPlaceIntent`.

## From the watch face and a tile

What the user sees (the tile of Wear OS is on watchOS a card, in the Smart Stack and in a wide place of a face):
- The tile at rest: "Start", two green buttons, a walk and a ride, and a gray one of the map.
- The tile in an outing: the finish's name, a ring of the way done with a flag in it and the arrival; a recording: its
  sign. A tap opens the app.
- On the watch face "Map": the map's sign, on a route a ring with the flag and the arrival; where the face has a wide
  place, the finish's name above the arrival. A tap opens the app. In a corner of an Apple Watch the flag, with the
  way done and the arrival along the rim; in a line of text the arrival and the finish's name.
- On the watch face "Record Track": always the same sign; a tap begins a recording of the kind last chosen in the
  menu or on the tile.
- Whatever is begun there has the [countdown](#countdown-before-the-start).

Rules:
- At rest only: during an outing or a countdown any of them just opens the app. It never marks a place, skips the
  countdown or stops anything. So does one the killed app left, till its question is answered.
- Each tap acts once: not again after the screen is made anew, from the recent apps or after the system ended the
  process. A screen made anew in the countdown calls the start off, as before.
- Without the access to the location the usual questions come first; once given, the countdown begins.
- The summary of an ended workout stays when only the map is asked for.
- A walk or a ride chosen on the tile is kept as the kind last chosen, as in the menu's "Record Track": the same choice
  between the same two buttons. A tap on the face's "Record Track" chooses nothing.
- Any app may send this, so it does no more than the app's own buttons.
- What is told outside of the app has one source (`Outing.of`), the ongoing activity's too: nothing, a recording or a
  route.
- The watch face and the tile (`FaceContent`) tell the same: on a route, on foot and by bicycle alike, the finish's name
  and the arrival, not the way left nor the next turn. The system takes a new content for the face once in five minutes
  on average: the way left would be some hundreds of meters old on foot and a kilometer or two by bicycle, the arrival
  some minutes at most. For a tile in sight it asks once in 20 seconds, 100 m of a ride: too late for a turn.
- The time is in the watch's 12 or 24 hours without AM and PM. On another day "12:50+1" in a round place, seven
  characters at most, and the day of the week in a wide one and on the tile. A finish without a name of its own,
  the user's place or bare coordinates: the arrival alone.
- The user's pause is its sign and word in place of the flag and the arrival, which is not known then; the ring stays.
  An auto-pause, a lost position and being off the route change nothing: the ongoing activity tells of them. On a
  route rebuilt from the position the ring begins anew, as the app's own.
- On Wear OS a place on the face for a sign with a text gets a word under it ("Map", "Start") if it has six
  characters at most, else the sign alone. A recording has "REC" there, the same in all languages, a pause "Paused" or
  the shorter "Pause". On watchOS no place needs a word under the sign: the line of text has room for the whole word.
- A new content is sent at once for a start, an end, a pause of the user and another route; else for an arrival changed
  by two minutes or a twentieth of the route done, once in five minutes for the face and in 20 seconds for the tile. An
  arrival that moved on during a pause of any kind goes at once after it.
- A start and an end are always sent, the rest only once the system asked for the outing: nothing for a face and tiles
  without ours. No timer of its own: it goes with the workout's and the guidance's updates.
- An outing is shown for an hour without news and is sent again after 10 minutes: left by an app the system killed, it
  goes to the state at rest by itself, at the app's next launch at once. Not sooner: on a rest no position comes and the
  workout's timer stands while the watch sleeps, so a running outing would turn into "Start"; that is worse than an old
  time after a kill.
- Each launch asks the system once for all of them: after a force stop a tap on the face does nothing till then.
- The tile has one look, dark, whatever the map's. At rest neither the core nor a map or the location is touched.

On watchOS besides:
- The system takes some tens of new contents a day for each kind, so the card too is told once in five minutes; the
  starts, the ends and the pauses at once.
- The card is told once more 10 s after a start: the system puts it into the Smart Stack a moment after the outing is
  told, with the "Start" it kept from before.
- The start of an outing brings the card up in the Smart Stack by itself, as far as the system agrees. Above it stands
  the system's own card of the running workout: its time and a pause.
- The finish's name is hidden where the user hides private data on a locked watch; the arrival and the signs stay.
- Nothing is told by the color alone: a face may draw all in its own.
- Under watchOS 11 the card has no separate buttons: it looks alike, a tap opens the map.
- The Action button goes by the countdown's setting, as before.

Core: none.

watchOS: the extension `OMapsWatchWidgets` (`iphone/Watch/Widgets/`), with neither the core nor the bridge:
`WidgetState.swift` (in the app too: what is written, when it is due, the links `organicmaps-watch://walk`, `ride`,
`record`, `map`), `Widgets.swift`, `WidgetViews.swift`. The app: `WidgetUpdates.swift` (writes into the app group),
`AppModel.open`. The links are not registered with the system: no other app can send them. Its strings are copied from
the app's by `scripts/copy_widget_strings.sh`. Tests: `WidgetTests/WidgetStateTests.swift` by
`scripts/run_widget_tests.sh`, on the Mac: the project has no target for Swift tests.

Wear OS: `Entry.kt` (the extra `open`: `WALK`, `RIDE`, `RECORD`, `MAP`), `MapActivity.open`, `AppSession.open`,
`Outing.kt`, `FaceContent.kt`; `glance/`: `OutingTileService`, `MapComplicationService`, `RecordComplicationService`,
`FaceTexts` (the words of all of them), `GlanceUpdates` (when to send). A sign alone is `ICON` in the manifest: the
system does not know the library's `MONOCHROMATIC_IMAGE` there. Closed and opened again at once, the app has two screens
for a moment: only the newer one owns the session (`AppSession.isOf`). Tests: `EntryTest`, `OutingTest`,
`FaceContentTest`, `FaceTextsTest`, `GlanceUpdatesTest`, `GlanceServicesTest`; by hand
`adb shell am start -n app.organicmaps.debug/app.organicmaps.wear.MapActivity --es open WALK`, also right after Back.

History: step 7.4 of the plan.

Regression checks: the menu's "Record Track" still starts and stops a recording. On a device: Double Tap on
each screen of the table; on an Ultra, the Action button's settings list the app with its three kinds, a
press starts the recording, the next marks a heart at the position. The simulator has neither (not checked).

History: step 4 of the plan.

## Metric pages

What the user sees: a tap on the workout's panel at the bottom of the map (Wear OS) or a swipe over the side panel
(watchOS) opens its metrics in the look of its
summary, a screen at a time (a swipe or the crown), on watchOS after the [cards](#cards): pages of four tiles, two by two, each a rounded card with
its title and sign in its color (a long title runs in its line) over a large value; with the "Large font"
setting two tiles a page, one a row. Then the elevation chart on a page of its own (navigating, the route's
chart of the overview, its line colored by the grades for the way of travel as the phone's, without the totals
of the overview and the summary: a tap on it tells its point's height and kilometer and, ahead, the way and
the climbing to it from the position; recording, the heights done, green), and the heart rate chart in the zones' colors. Under
the first page "Hold a field to change it."; the button for the Health access is under the
cards while the system can still ask for it. Holding a tile lists what it may show instead
("Show here"), what the pages already show left out; the choice is kept for that kind of workout,
navigating or not.

| Kind | Recording: pages | Navigating: pages |
|---|---|---|
| Walk | time, distance, pace, heart rate · ascent, altitude, average pace, zone · steps, energy | time, distance left, arrival, pace · distance, heart rate, time left, average pace · ascent, altitude, until sunset, zone · steps, energy |
| Ride | time, distance, speed, heart rate · average speed, ascent, zone, energy | time, distance left, arrival, speed · distance, heart rate, time left, ascent · average speed, zone, energy, until sunset |

Rules:
- Two kinds, a walk and a ride (the owner, 2026-12-21: a walk is a hike too, and the walk has what the hike had).
  The kind is the way of travel, kept with the workout (its journal): on foot a walk, by bicycle a ride, also along a
  trail or a track; the map's style has no say (C0-7). "Record Track" offers both; the Action button and Wear OS's
  button start the one last chosen there. The core decides it: `workout_session::GetKind`, and one definition of the
  pages serves both watches (`workout_metrics::GetDefaultPages`). Number 1 was the hike: retired, an old journal's
  hike recovers as a walk, and an old hike in the history was kept as on foot, so it opens as a walk with its
  numbers. The presets are our choice after the Workout app (time, distance, pace, heart rate first) and
  the hiking watches (ascent, altitude, the time to the sunset); navigating, the way ahead first, as the navigation apps' bottom bar
  (time on the way, distance left, arrival, how fast), then the way done and the heart.
- Pace on foot, speed by bicycle; steps on foot; the route's fields only while navigating.
- The current pace and speed are over the last 30 s of the samples (our choice, as the sports watches smooth
  the GPS); none before.
- The climbing is the heights' changes beyond 5 m (workout_analysis::kClimbThreshold, as the phone counts it),
  from the GPS heights when good, else the route's elevation at the position; the summary uses the same.
- The heart rate zone is 1–5 by the share of the maximum heart rate (Edwards' zones, as the summary's).
- The pages update each second, each minute with the wrist down.

Core: `workout_metrics.*` (`Metric`, `WorkoutKind`, `GetDefaultPages`, `IsAvailable`, `GetChoices`,
`ToLargeType`, `ToString`, `FromString`, `GetCurrentSpeed`, `GetZone`, `GetClimbs`).

watchOS: `MWMWatchMetrics`, `MWMWatchClimbs` (`MWMWatchRouter`); `NavigationStatsScreen`, `MetricTiles`,
`ChartCard`, `MetricChoices`, `WatchMetric.title` (`NavigationPages.swift`, `NavigationTiles.swift`); `WorkoutHeartRateChart`,
`WorkoutAltitudeChart`, `WorkoutCharts` shared with the summary (`WorkoutSummary.swift`), drawn anew only when a
sample comes; `Navigator.workoutKind`, `currentSpeed`,
`currentAltitude`, `climbs` (updated with each sample); `WorkoutSummary.climbs` by the core; strings
`watch_pace`, `watch_heart_rate_zone`, `watch_distance_left`, `watch_time_left`, `watch_arrival`,
`watch_time_now`, `watch_show_here`, `watch_metrics_hint`.

Wear OS: the same catalog and presets through JNI (`MetricsNative`, `MetricPages`), in one list instead of pages
(`MetricTiles` on `NavigationScreen`): the cards, the four fields of the first page, then what lies ahead and the other
fields, the settings last. The zones count from the Max heart rate of the settings, as the watch does not
tell the age; the calories are with those at rest (`Workout`, `WorkoutSensors`, `WorkoutTest.kt`).

Tests: `workout_metrics_tests.cpp` (the presets of every kind, the choices, large type, the kept pages and
broken ones, the current speed over the window, the zones, the climbing over noise).

Regression checks: record a walk (`simctl location start --speed=1.4`), open the metrics: time, distance,
pace near 12 min/km, heart rate; the second page; hold a field, pick another, it stays.
Large font: two fields a page (not checked in the simulator).

History: step 5 of the plan.

## Ahead

What the user sees: navigating, after the route's numbers, a page "Ahead ›" with what matters most on the way,
each as a row: its icon of the map (a sign for a stop, the finish and a mark of the user), its name (or kind; a name of a number alone, as a shelter's "1",
with its kind), and the way to it: distance, time by the route, climbing (not where the row is too narrow for all
three). The page never scrolls (the pages
turn by swiping): as many rows as fit on the watch, in this order of importance: the next water, toilets and
two sights (a viewpoint, a peak, a hut, a shelter, a mark of the user), else the next stop or the finish;
shown in their order along the route. The title opens the whole list, to the finish, with the way back. A tap
on a row shows the place on the map. When
one comes within 100 m: a gentle tap (`.notification`, not a turn's) and its name with its icon's glyph for 6 s over
the map, on a plate in its kind's color, not shortly before a turn.

The tap and the name come together, and only when the name can be seen (`screen::MayTellPassing`, the sunset's warning
by the same rule and before a place): no other tap at this position, no other notice on the screen, on the route, the
next turn not emphasised by the panel and farther than that by the 6 s of the card at a brisk pace: 75 m on foot
(60 + 15), 180 m by bicycle (150 + 30). Until then the place waits; passed meanwhile, it is left out. Once told, it
stays until the turn is emphasised (`GetNotice`): "in 250 m…" told meanwhile takes its place. Counted on eight routes in
Carinthia: on foot 13 of 22 places are told, by bicycle 8 of 22; the others are seen on the map and in the list.

Rules:
- The map's places within 80 m of the route (our choice: a spring a short walk off the path counts, a hut across
  the valley does not), each once, where the route first passes it: drinking water, water points and springs;
  toilets; shelters (not those of a bus stop or a platform), huts (basic huts, wilderness and alpine huts);
  viewpoints; peaks. The marks shown on the map within the same 80 m; the stops; the finish.
- The same kind closer than 50 m along the route is one place (a spring and its trough).
- The time to each is the route's own time at its distance minus the route's time done; the climbing is the
  profile's rises between the position and it.
- Found once per route kept (built, rebuilt), on the router's queue: the route is read in stretches of 1 km,
  the map queried in rects around them.
- Each place is told once; one passed by more than 20 m (a rebuild, a jump of the position) is not. Two near at once
  are told one after the other (`GetNearPlace`).

Core: `route_ahead.*` (`AheadKind`, `AheadPoint`, `AheadMark`, `route_ahead::FindAhead`, `GetTimeAt`,
`GetAscentBetween`, `GetNearPlace`, `kCorridorMeters`, `kSamePlaceMeters`). The icons:
[The map's icons in lists](#the-maps-icons-in-lists).

watchOS: `MWMWatchAheadPoint`, `MWMWatchRouter.ahead(markLatLons:markNames:stops:)`,
`ascent(distances:altitudes:from:to:)`; `Navigator.ahead`, `nearAhead`, `findAhead`, `tellNearAhead`,
`way(to:)`, `aheadMarks` (the visible collections' bookmarks, set by `AppModel`), `upcomingAhead`,
`aheadHighlights(count:)`, `stopName(of:)`; `AheadRow` (fixed height, so a page knows how many fit),
`AheadScreen`, `Screen.ahead`, the page in `NavigationStatsScreen`; the banner in `MapScreen`; strings
`watch_ahead`, `watch_finish`, `watch_stop`, the kinds by the map's type names (`LocalizableTypes`).

Wear OS: `route/Ahead.kt` (`AheadKind`, `AheadPoint`, `Ahead`: what is near, upcoming and most important),
`WearRouter::FindAhead`, `Guide.ahead`, `wayTo`; the highlights are rows of `NavigationScreen` under "Ahead ›", which
opens `AheadScreen`; the place near is a `GuidanceStep.Near`, also on the dimmed screen. Tests: `AheadTest.kt`.

Tests: `route_ahead_tests.cpp` (marks beside the route and beyond the corridor, the stops and the finish in
their order; the climbing between two distances; on the real map a walk over the Kreuzbergl: the map's places
in order within the corridor, not the bus stop's shelter, the time at the end the route's).

Regression checks: a route from Klagenfurt to Villach (the search's history): the page shows the next water,
toilets and the mark, on the 46 mm and the Ultra without scrolling; "Ahead ›" opens all and back; walk the route
(`simctl location start`): the tap and the banner at the water.

History: step 6 of the plan.

## Personal time on the route

What the user sees: the time of a route on foot or by bicycle (the preview, the time left, the arrival, the
times in Ahead, Always On's minutes) is at first the router's and then the user's own: learned while following
a route, better as the walk or ride goes on, kept for the next routes. No new screen.

Rules:
- The router's time on each stretch already follows the grade (on foot Tobler's hiking function, by bicycle its
  climbing penalty, `routing/edge_estimator.cpp`); the user's time is it times the user's factor for the
  stretch's grade band (steep down below -15%, down to -8%, gently down to -3%, flat to 3%, gently up to 8%, up
  to 15%, steep up), as Garmin's ClimbPro keeps a speed-by-grade table for a climb, here for the whole route.
  People differ more than the formulas do: one trail was walked in 1.9 to 5.6 h, and generic estimates were up
  to 26% too long (Medicina 2025); Garmin's Up Ahead times by the average speed so far, without grades.
- The grades are the route's terrain heights (its elevation profile of up to 1000 points, straight over bridges
  and through tunnels), over 100 m around each stretch; never the heights of an imported GPX.
- Learned only from the way along the route while moving: not standing (below 0.3 m/s), not off the route,
  going the wrong way, on the approach or with the workout paused; not over a gap of more than 60 s, a jump
  faster than 30 m/s or a time a quarter or four times the router's (a lost signal, a bus).
- Our choices: the factor is drawn to 1 until 10 min of the router's time are walked or ridden, a band's to the
  whole factor until 5 min; at most 4 h are kept, scaled down so that the recent way counts as much; factors
  stay within 0.4 to 3. Kept apart on foot and by bicycle.
- The rests: the time left stays moving time; the arrival is now + the time left * (1 + rho), with the approach
  while on it (`Navigator.arrivalSeconds` on both watches: the route overview's arrival, the Arrival field, Ahead's
  times and the sunset check; the time left and Always On's minutes stay moving time). rho = (rho0 * T0 + rests) / (T0 +
  moving) of the outing so far, rho0 = 0.10 and T0 = 1 h (the V-31 spec, `wearables_review/11_opus_specs.md`; an
  estimate of ours, not a measurement): a steady walker goes from 0.10 to 0.05 after an hour, a walker resting
  10 min an hour comes to 0.2. The rests are the workout's pauses, auto and by hand, each counted up to 15 min (our
  choice: a lunch is a one-off; whole, an hour's lunch after an hour's walk would add half of the way left); a pause
  the GPS's silence began while the motion says moving counts only once settled, and not if withdrawn. They come from
  the workout's journaled state, so a recovery gives the same arrival.
- rho is at most 1 (our choice: resting as long as moving; a third of the time, 0.5, is a real slow hike, more is a
  recording left on). While the workout is paused both watches refresh the arrival each second with the pause as it
  grows (1 + L / (T0 + T_moving) s a second for the first 15 min of a pause), so it goes on with no jump when the user
  moves off. An arrival on a later day shows "+1" after its time; on the phone's route the Arrival field shows the
  phone's own (now + its time left), else nothing.
- rho0 is drawn to the outings before, kept on foot and by bicycle beside the pace (our choices: an outing under
  30 min moving, or resting longer than it moved, teaches nothing; at most 10 h kept, scaled down; a kept text no
  outings give reads as a first outing). The last outing is kept by its start: saved each
  minute or recovered, it never counts twice. Only outings that follow a route teach, as the pace.

Core: `personal_pace.*` (`PersonalPace`: `SetRoute`, `Update`, `GetSeconds`, `GetFactor`, `ToString`,
`FromString`; `RestRatio`: `GetOuting`, `GetRestSeconds`, `SetOuting`, `GetPrior`, `Get`, `WithRests`, `ToString`,
`FromString`; `ToKeptText`, `FromKeptText`: the pace's text, then "|" and the rests'); `Guidance::SetPace`,
`GetSeconds`, `SetRestRatio`, `GetSecondsWithRests`, the time to the end at the user's pace in its state and
`m_arrivalSeconds` with the rests; `WorkoutSession::GetPauses`.

watchOS: `MWMWatchRouter.setPace(_:bicycle:)`, `pace(bicycle:)`, `personalSeconds(from:to:)`, `routeTimeSeconds`
at the user's pace, the pace made with each kept route under a lock (read from the main thread);
`Navigator.savePace` (each minute and at the end, UserDefaults `WatchPace.foot`, `WatchPace.bicycle`), `way(to:)`.
The rests: `MWMWatchWorkout.outing` (`MWMWatchOuting`), `MWMWatchRouter.setOuting(_:)` before each position,
`secondsWithRests(_:)`, `personalSecondsWithRests(from:to:)`, `MWMWatchNavigationState.arrivalSeconds`;
`Navigator.arrivalSeconds` (the screens' arrival).

Wear OS: the same core through JNI; the pace kept in the app's preferences. The rests: `SessionNative.nativeOuting`,
`RouterNative.nativeSetOuting` (in `Guide.update`), `nativeWithRests`, `nativeSecondsWithRests`,
`NavigationState.arrivalSeconds`, `RouteData.arrivalSeconds`, `Navigator.arrivalSeconds`.

Tests: `personal_pace_tests.cpp` (the bands, the router's time without a history, a slower walker, slower only
uphill, stops, gaps and jumps not counted, kept and faded, and on the real map the router's time along the
route and through `Guidance`); `rest_ratio_tests.cpp` (a steady walker, regular rests converging: the arrival's error
-26, -2.4 and +2.8 min after 30, 60 and 120 min against -40, -30 and -20 by the moving time alone; a long lunch, the
GPS lost, a recovery, kept between outings and across a relaunch, a ride, the kept text, the guidance's arrival);
`WearBridge_RestsAreTheCore`; the parity fixture `walk_rests`.

Regression checks: a route of 770 m in Klagenfurt (10 min by the router); walked at 0.7 m/s
(`simctl location start --speed=0.7`) the time left grows past the router's after some minutes; a new route
starts from the pace kept.

History: step 7 of the plan, after the study of Garmin's published features.

## Voice instructions

What the user sees (hears): while navigating, the turns spoken in the phone's words and language, with the taps
on the wrist: "In two hundred meters Turn right." some hundreds of meters before a turn, "Turn right. Then Turn
left." at it, "Make a u-turn." going the wrong way, "You have left the track." off a followed track,
"Recalculating the route" when the route is rebuilt, "You have arrived." at the finish. Through headphones, or
the watch's speaker without them; music ducked, a podcast paused meanwhile. On or off with Voice Instructions in
the settings only (the user's choice, 2026-12-16: a Voice and a Repeat button under the navigation were unclear,
gone on both watches). On by default.

Rules:
- The moments are the watch's notices (see Turn notices), so that voice and taps come together; the words are
  the phone's (data/sound-strings, routing::turns::sound::GetTtsText), in the app's language (its script or
  region when the phone's voice has one: zh-Hant, pt-BR, es-MX), English when there is none.
- The distance said is the nearest the voice can say (50, 100, 200, 250, 300… meters, or feet with imperial
  units; our choice: nearest, the phone rounds up as it speaks ahead of its point).
- Off a route nothing is said until its rebuild says "Recalculating"; off a track, which is followed and not
  rebuilt, "You have left the track".
- A newer instruction replaces one still being said. Street names are not said (the phone's default, and the
  watch shows them).

Core: `voice_notices.*` (`VoiceNotices`: `SetLocale`, `SetUnits`, `GetText`, `GetRecalculatingText`,
`GetArrivedText`, `GetSpokenDistance`).

watchOS: `MWMWatchNavigationState.voiceText`, `MWMWatchRouter.setVoiceLocale`, `followsTrack`,
`recalculatingVoiceText`, `arrivedVoiceText`; `VoiceGuide` (`AVSpeechSynthesizer`, `AVAudioSession` playback
with voice prompts, ducking others, let go after each instruction; `WatchVoice` in UserDefaults; logged under the
"voice" category); `audio` in `UIBackgroundModes`, which Apple asks for sounds and taps during a workout session;
`Navigator.voice`; `SettingsScreen`; data/sound-strings bundled; strings `watch_voice`,
`watch_voice_repeat`, `pref_tts_enable_title`.

Wear OS: `route/VoiceGuide.kt` (`TextToSpeech`, warmed up at the start, audio focus that ducks others; English when the
watch has no voice for the language; logged with the tag `VoiceGuide`), `WearRouter::Update`'s text,
`RouterThread.arrivedText`, `recalculatingText`; only the setting turns it on and off, with no controls on
`NavigationScreen`: the user found Voice and Repeat there unclear and needless.

Tests: `voice_notices_tests.cpp` (the distances said in meters and feet, English texts of each notice and of the
turn after it, on foot in feet, other languages and an unknown one in English).

Regression checks: route Klagenfurt to 46.6302, 14.2958 and ride it (`simctl location start --speed=4`): the
log of the "voice" category shows "In … meters Turn right." then "Turn right." at Henselstraße and "You have
arrived."; Voice off: the log says off, nothing spoken.

History: step 8 of the plan.

## Finish after sunset

What the user sees: on the route overview the arrival in orange or red and, under the buttons, "Arrival close to sunset
• sunset 16:17" or "Arrival after sunset • sunset 16:17" in orange, or "Arrival after dark • sunset 16:17" in red when
the finish at the user's pace comes within the margin before the sunset, after it or after dusk; navigating, the same
over the map for 8 s with a tap at the start, and again only when it gets worse (after the sunset, then in the dark),
not shortly before a turn, as a place ahead ([Ahead](#ahead)). A metric field "Until sunset" (by default on the walk's
and ride's third page while navigating, and a choice of every kind).

Rules:
- The arrival is the route's time left at the user's own pace with the rests (see Personal time on the route), with
  the approach, also while on it; the evening is the finish's: the next sunset after now and the end of civil dusk
  (the sun 6 degrees below the horizon, `base/sunrise_sunset` `GetCivilDuskTime`).
- Close to the sunset when the arrival is later than the sunset less max(20 min, 0.1 * the time left) (the V-31
  spec: the estimate's error grows with the way left), after the sunset when the arrival itself is, after dark when
  it is after the dusk (our choice: a long way's margin would call an arrival before the sunset dark).
- No warning when the way begins at night (the user knows it is dark), in the polar day (no sunset) or the polar
  night; an arrival on the next day is after dark.
- The sunsets are of UTC days: the next one after now is taken from yesterday's, today's and tomorrow's, so that
  a morning in Tokyo, still the day before in UTC, gets the local day's.
- Checked when a route is kept and each minute on the way. Garmin's "Til Sunset" warns at a set time before the
  sunset whatever is left of the way; this one weighs the way left (our choice).

Core: `daylight.*` (`daylight::GetEvening`, `GetSecondsToSunset`, `GetArrivalLight`, `GetMargin`); `base/sunrise_sunset`
`GetCivilDuskTime`; `workout_metrics` `Metric::TimeToSunset`.

watchOS: `MWMWatchDaylight` (`secondsToSunset(at:now:)`, `sunset(at:now:)`, `arrivalLight(at:arrival:now:)`),
`WatchMetric.timeToSunset`; `Navigator.checkDaylight`, `daylightWarning`, `daylightNotice`, `Navigator.now`;
`DaylightWarning`; the overview's row, the banner in `MapScreen`; strings `watch_time_to_sunset`,
`watch_arrival_near_sunset`, `watch_arrival_after_sunset`, `watch_arrival_after_dark`, `watch_sunset`.

Wear OS: the same core through JNI.

Tests: `daylight_tests.cpp` (a December evening in Klagenfurt, arrivals before the sunset, in the dusk, after
dark and on the next day, a start at night, the polar day and night, a Tokyo morning of the day before in UTC; the
margin for a short and a long way, in Cape Town, Tromsø in August and Tokyo);
`base_tests` `SunriseSunsetAlgorithm_CivilDusk` (Moscow, Tromsø's polar night and white night, Longyearbyen);
`workout_metrics_tests` (the field on the walk's and ride's pages).

Regression checks: with `Navigator.now` moved to the early afternoon (only for the check), a walk Klagenfurt to
Villach shows "Arrival after dark • sunset 16:17" in red on the overview and over the map at the start, a ride
"Arrival after sunset" in orange; the field "Until sunset" counts down.

History: step 9 of the plan.

## Route chevrons

What the user sees: from street zooms (15) on, small white chevrons inside the route's blue line pointing the
way, so that at a junction the line shows which way it goes; they stay on their places as the map moves and
turns. The banners over the map (the next turn, off the route, rerouting, a place ahead, the sunset) never take
a touch: it goes to the map under them.

Rules:
- One chevron each 36 points of the screen along the line from the route's start, the first half a spacing
  in; 3 points long, 4.5 wide, a 1.2 point white stroke at 90% (our choices, as the navigation apps' arrows
  along the route, sized to sit inside the 4 point line). Only those on the screen are drawn.
- Not below zoom 15, where the line is short between turns and chevrons would crowd it.
- The route point hint (choosing a start or a finish) keeps its buttons: it is not a banner.

Core: `UserLayer::AddRouteChevrons` (`user_layer.cpp`, the constants `kChevron*`), drawn by `cpu_render` with the
route's lines.

watchOS: `StatusPanel` keeps its touches, not to drop a pin under it.

Wear OS: the same core frame.

Tests: `user_layer_tests.cpp` `UserLayer_RouteChevrons` (none zoomed out, the spacing from the start along two
legs, each pointing its leg's way, none off the screen).

Regression checks: a short route in Klagenfurt: chevrons along the line toward the finish in the preview and
navigating; a tap on the turn's banner drops a pin on the map under it.

History: step 10 of the plan.

## Auto-pause, laps, short workouts

What the user sees: walking or riding, the workout pauses while the user stands (a tap, "⏸ Paused" in place of
the time in a recording's line, a pause sign in the navigation's line) and resumes on moving off (a tap); the
time, the pace and the splits are the moving ones. With Laps on in the settings (off by default: a hiking
tool, most walks need none), each kilometer (or mile) ends a lap by itself and one is marked by hand with
its card ("Lap"): "Lap 3 • 5:12" over the map for 6 s with a tap; the laps by hand are listed in the summary. A workout under 400 m is
offered to be deleted: on its summary, on the Apple Watch on a screen of its own before it. A recording without a
route that comes back to its start asks "Back at the start. End the workout?". Auto-pause in the settings, on
by default.

Rules:
- Auto-pause (our choices, as Apple's and Garmin's): on foot slower than 0.5 m/s for 8 s, by bicycle slower than
  1.5 m/s for 4 s (a traffic light); moving again faster than twice that for 2 positions, or 15 m (1.5 times the
  accuracy, up to 50 m) from where it stopped, so that the drift standing does not resume it. The watch's GPS
  gives no position while standing (a 5 m distance filter, then 20 m): no position for 15 s on foot, 10 s by
  bicycle, is a stop too (checked each 2 s). A walk and a ride follow the setting alike, along a trail or a track
  too. The Health workout is paused with it, from the state it is in (watchOS: never resumed while running).
- The time shown never runs backwards (C0-8): a stop told late is dated back to its start, which takes seconds off
  the moving time; the shown time holds until the moving time catches up (`Snapshot::m_shownMovingSeconds`). The one
  exception: when a vehicle is told, the time goes back in one step with the distance. While running, the journal gets an anchor each 5 s, also standing with the GPS silent, so that a kill loses no more than
  that of the moving time; the ticker of both watches waits at most that long (`WorkoutSession::GetTickDelay`).
- Laps: of the splits' unit (a kilometer, a mile with imperial units), the next counted from a lap by hand;
  times are moving times; the part beyond the unit goes to the next lap.
- Short: under 400 m (the plan's "about 400 m", a lap of a track; our choice).
- Back at the start (our choices): only a recording without a route; after being 300 m away and 5 min, within
  30 m of the start again; once, and again only after going away once more.

Core: `workout_events.*` (`AutoPause` with `Update` and `Tick`, `Laps`, `BackAtStart`, `kShortWorkoutMeters`).

watchOS: `MWMWatchAutoPause`, `MWMWatchLaps`, `MWMWatchLap`, `MWMWatchBackAtStart`; `Navigator.isPaused`,
`startTime` moved on by the pauses, `elapsedSeconds(at:)`, `setUpWorkoutEvents`, `handleWorkoutEvents`, the pause
ticker, `markLap`, `lapNotice`, `isOfferingEndAtStart`; `WorkoutSession.pause`, `resume`; `WorkoutSummary.
pausedSeconds`, `laps`, `duration` the moving time; samples in moving time; the summary's laps and short
workout; `OutingCards` (Lap); the banners and the dialog in `MapScreen`; `SettingsScreen`; strings
`watch_auto_pause`, `watch_paused`, `watch_lap`, `watch_laps` (also the setting), `watch_short_workout`,
`watch_back_at_start`; `Navigator.lapsKey`, `countsLaps`.

Wear OS: the same core through JNI (`EventsNative`, `WorkoutEvents`, `WorkoutClock`), not Health Services' own
auto-pause, so that both watches pause alike; a stop found late, as the watch slept, counts from some 15 s after the
last position. `WorkoutSummary`, `WorkoutHistory`, `SummaryScreens.kt`; `WorkoutClockTest.kt`, `WorkoutHistoryTest.kt`.

Tests: `workout_events_tests.cpp` (a stop with the GPS drifting and a walk off, a slow walk and a short wait not
paused, a traffic light by bicycle, no speed from the GPS, the GPS silent while standing then coarse positions,
laps by distance and by hand, back at the start of a loop and not too soon).

Regression checks: record a walk (`simctl location start --speed=1.4`), then `simctl location set` to stand:
"Paused" after some 15 s, the time stands; walk on: resumed; the Lap card: "Lap 1 • 1:50" over the
map (with Laps on); stop under 400 m: the summary offers to delete it and lists the lap. Back at the start: a
recording walked 350 m east and back at 2 m/s (some 6 min) asks to end there.

History: step 11 of the plan.

## Height and climb

What the user sees: the Height, Ascent and descent fields of a walk or a ride, a recording without a route and a
navigation alike, and the summary's climb. With a barometer the height is right within a few meters and holds
through the weather, the climb is counted to the meter and standing adds none; without one (some watches, the
simulators and emulators) the heights are the GPS's, else the route's chart, as before. The climb left on a route
is always the route's profile ([Metric pages](#metric-pages), D1).

Rules (`wearable::Barometer`; docs/wearables_review/11_opus_specs.md, "Altitude and ascent"):
- The change of the height: 29.27 · T · ln(p1 / p2) step by step (the hypsometric equation, R_d / g0) over a median
  of 5 pressures, at most one a second (both watches give that). T is the measured air's when a watch gives one,
  none does today; else the ICAO standard atmosphere's at the height (15 °C at the sea, 6.5 K/km less): 0.35% of
  every change per kelvin the air differs (a summer day 15 K warmer reads a 1000 m climb as 950 m).
- The climb and the descent: a 2 m dead band, counted only while the user moves (running and not stopped, the stop
  as auto-pause's); standing or paused the change is no climb, so a front does not climb a user who waits.
- The offset to the height above the sea: the median of the first 30 s of references, then a correction with a time
  constant of 30 min (the long end of the spec's 20-30): the terrain's error, on every walk, averages over 2.5 km
  and adds no climb on the flat; a usual day's weather (3 m/h) is followed within 1.5 m, a front's 2 hPa an hour
  within 8.5 m. The references: the terrain under the user (the maps' DEM, σ 5 m with 1/4 of the position's
  horizontal accuracy, none beyond 30 m), else the GPS's height (vertical accuracy within 20 m, none for 2 min after
  a terrain's), each weighted by 25 / σ²; without either the height is unknown, the climb still right.
- The sensor stops (no pressure for 60 s): the GPS's or the map's heights count with their 5 m dead band from the
  last pressure, the barometer's again when it is back, never both over the same stretch.
- The pressure comes by itself, a position may come later than it, alone or in a [batch](#workout-route): it has the
  height of its own time (`GetClimbHeight` at a time; the heights of the last 10 min are kept), so a slope walked in
  batches is a slope in the track and no stairs.
- An outing ended while paused ends at the height of the pause's start, kept with it (`m_pauseAltitude`), however long
  ago that was, also recovered at another place; what came since is no climb.

Core: `barometer.*` (`Barometer`); `WorkoutSession::OnPressure`, `WantsTerrain`; the journal's `Pressure` record
(4 bytes, 2 more for a temperature, which older readers skip).

watchOS: `CMAltimeter` relative altitude updates in `Navigator.updateAltimeter` while the core records, with the
motion access the app already asks for (`NSMotionUsageDescription`); `MWMWatchWorkout addPressure:`, `wantsTerrain`;
the terrain under the last position read on the router's queue (`MWMWatchRouter elevationAt:`), passed with the next.

Wear OS: `Sensor.TYPE_PRESSURE` at 1 s in `WorkoutSensors` (no permission); `SessionNative.nativePressure`,
`nativeWantsTerrain`; the terrain by `MapRenderer.elevation` (`Workout.readTerrain`).

Tests: `barometer_tests.cpp` (a flat walk with noise, a climb and descent of 600 m, a front standing and walking, a
cable car, the temperature, relative only, the GPS's heights, the sensor stopping, the height at a time, a recording
and a navigation alike, a replay and a recovery in the middle); `activity_journal_tests.cpp`
(`PressureWithTemperature`); the parity fixture `baro_walk` through both bridges; `*Bridge_WantsTerrainIsTheCore`.

Regression checks: only a real watch has the sensor. Record a walk up and down a hill: the height against a
summit's marked height, the climb against the route's profile; stand 10 min: no climb.

History: D-C (2026-12-21).

## Recovery after a kill

What the user sees: a workout or a navigation the app lost to a kill comes back paused at the next launch, with
Continue, Save and Delete; Continue goes on from where the user is.

Rules:
- The question can tell a navigation from a free recording (C0-3): the journal's header knows which it was
  (`WatchWorkout.isFree`, `SessionNative.nativeIsFree`; `RecoveredWorkout.isNavigation`, `Recovered.isNavigation`).
  The wording itself comes with the screens (wave 3).
- This question is the first of all, before the location's and any other. What the phone sent waits for the answer and
  is taken in after it ([The phone's route](#the-phones-route)).
- After Continue the map follows the position at once, at the journal's last position until the first fix comes,
  not at a spot saved earlier (C0-4).
- A navigation's line is entered again at the first point ahead of the journaled progress within 25 m of the user
  (else the nearest in the window): a short loop or an out-and-back killed near its turn goes on along the right leg
  (`GetResumeIndex`). The followed route stays on the disk through a rebuild, so a second kill does not lose it; it
  waits for the map's router after the launch.
- Killed on the approach to the route's start, it is led by the approach again: along a track, a trail or the phone's
  route by the whole line, by the roads through the start. So it is with "Approach in the workout" on and off: on, the
  workout goes on with what it measured and waits for nothing. Whether the start is reached yet is kept with the
  followed route (`isOnApproach`), written again as the start is reached or the line joined on the way: after that there
  is no way back to it. A file without it tells no more than the journal: only a workout that waits for the start is on
  the approach. That the phone was on the way along the route is kept too (`isUnderWay`): "Off the route" stays so.
- An [other way](#other-ways) chosen is built again as that way: the roads known when it was found are in the file of the
  followed route (`knownRoads`: for each map the time it was built, its name and the parts of its features). Those of a
  map gone or replaced since are left out, and an older file has none: then the usual way comes.
- Saved as it was, a recovered workout ends where it was left, not at the relaunch; any workout ended while paused
  ends where the pause began. Its laps are counted as it began (the journal's header), not as set now. Positions
  delivered late keep their own times on both watches (watchOS took at most 5 s of a position's age).
- The summary's road types and their lengths are of the way done: a jump of the position the workout did not
  count (a step over 500 m) is not matched to the roads (C0-5, `map_matching::MatchTrack`).

Core: `WorkoutSession::Recover`, `GetResumeCourse`, `GetResumeLine`, `map_matching::MatchTrack`.

watchOS: `Navigator.checkRecovery`, `continueRecovered` (`resumedAt`), `FollowedRoute`, `MapModel.follow(from:)`.

Wear OS: `RouteRecovery.kt` (`check`, `resume`), `FollowedRoute.kt`, `MapModel.followFrom`.

Tests: `workout_session_tests.cpp` (`CutAndRecover`, `KillLosesLittleTime`, `ResumedOnTheApproach`),
`WorkoutRoute_ResumeCourse`, `MapMatching_JumpIsNoPiece`, the recoveries in `guidance_simulation_tests.cpp`,
`OtherWays_ChosenHolds`, `FollowedRouteTest.kt`, `NavigatorLocationTest.kt`.

## Other ways

What the user sees: one route is built, as always. Once it is there, the first button of its overview is "Other ways", a
fork, in the place of Cancel. A tap opens the map with the whole route and looks for others: "Finding other ways…" on
the card, whose green button starts meanwhile. Each one found, two at most, comes at once as a pale line under the route
with a small dark label on a part of its own: "+9 min", "−4 min". A tap on the line or the label makes it the route: the
card, the overview, the start and the ends are its own, the old one is pale, the labels are counted anew. With none,
"No other ways" stands on the card for 4 s. Of a round trip the button leads to the loops found with it.

Rules:
- Nothing is looked for, kept or drawn before the button: the route comes as soon as it did (the owner's choice of
  2026-12-30). A search takes about as long as the route itself: on a simulator, the core optimised, a walk of 3.3 km in
  95 ms with this and without it, each search 77–108 ms.
- The search is the route's, through the same points, stops too; only the segments of the ways known, in both
  directions, cost 1.5 times more. In the weight, never in the time told. Found on 163 routes of Carinthia: 1.25 finds
  fewer, 2 longer ones.
- A way is shown when 30 % of its length is not of the ways known, its longest own part is at least 15 % of the length
  of the route and its time at most 1.35 of the route's. The first which is not good ends the search.
- The difference is between the times as they are told, at the user's [own pace](#personal-time-on-the-route).
- The label is on the longest stretch of its own part that is seen, clear of the controls, the marks and the other
  label, and off the lines where it can be. Only among places where the watch shows it: whole on the screen, below the
  clock and off the user, as a name. Two are half a label's height apart, closer only where there is no room for that.
  Without room for a label there is none, the line stays.
- A tap means a way by its label or by a part of its own within a fingertip, unless the route is as near. Elsewhere it
  does what it always does.
- Chosen during the search, it is the route at once and the search goes on after it. Nothing found is searched again.
  Start pressed while a way is being taken waits for it.
- The start, other points, another way of travel or its options, and the cross end the search and drop the ways.
- The way chosen holds for the whole outing: the segments known when it was found cost the same 1.5 times more in each
  build from the user on: off the route, ahead of time, with a stop skipped or taken out, after a kill. So the rest of
  it is again the best. The usual route has none, chosen back too; another route planned, the ruler, a trail, a track, a
  way back and the approach to the start know nothing of them.
- With all found already, the button only opens the map. The map is fitted to the ways too, unless the user moved it.
- Along a trail, a track, the phone's route or a way back there are none, and a round trip found alone has none: Cancel
  stays.
- The line is of the route's hue, paler and thinner, calm on a dark map; the label has a thin rim, or its dark plate is
  lost there.
- The screen readers have an action of the map for each: "Other way, 9 min longer".

Core: `other_ways.*`: `other_ways::kKnownFactor`, `kMinOwnShare`, `kMinLongestOwnShare`, `kMaxTimeShare`, `kMaxCount`,
`GetOwnParts`, `IsGood`; `OtherWays`: `SetRoute`, `Find`, `Choose`, `GetShown`; `GetKnownRoads` of `Guidance`,
`other_ways::ToText`, `FromText`; `RouteBuilder::GetRoads`, `Build` (`knownRoads`);
`EdgeEstimator::SetKnownSegments` of `libs/routing`; `UserLayer::SetOtherWays`; `PlaceOtherWayLabels` (`map_labels.*`);
`WearableFramework::SetOtherWaysScreen`, `GetOtherWayAt`; `Look::m_otherWay`, `m_otherWayOutline`.

watchOS: `OtherWays.swift`, `Navigator.findOtherWays`, `MWMWatchRouter`, `Spoken.swift` (the actions).

Wear OS: `route/OtherWays.kt` (the search and the choice), `ui/OtherWays.kt` (the words, the actions),
`map/OtherWaysOnMap.kt`, `OtherWaysNative`.

Strings: `watch_other_ways`, `watch_other_ways_search`, `watch_other_ways_none`, `watch_other_way_longer`,
`watch_other_way_shorter`, `watch_other_way_same`.

Tests: `OtherWays_*`, `EdgeEstimator_KnownSegments`, `MapLabels_OtherWay*`, `UserLayer_OtherWays`,
`WearableFramework_OtherWays`, `Look_OtherWay`; both bridges by one table, `other_ways_cases.hpp`; `OtherWaysTest`,
`FollowedRouteTest.keepsTheKnownRoads` (Wear OS).

Regression checks: from 46.6322,14.2890 to 46.6470,14.2620 on foot two ways come, the labels off the buttons and the
card, in all the looks; the swap by the label and by the line; the start on the second way and off it: guided on; the
way of travel changed: they go; a finish 150 m away: "No other ways"; a round trip: the button opens its loops. To
46.64257,14.26555 on SE 40, "+6 min" chosen: both others have labels; the start on it, some 60 m off it to the right after
150 m: guided back to it, not to the usual way in the north; the app killed, "Continue": the same way, the same length.
To 46.63892,14.26950 on xl, the outer one chosen: a gap between the labels.

History: 2026-12-30.

## Round trip variants

What the user sees: Menu → Start → Round trip: on foot or by bicycle, the length by a wheel, and one row of four round
buttons: the surface, the climb, the direction and Find, all without a scroll on 40 mm and on 192 dp. A button shows the
sign of what is chosen, blue; gray while it is "any". It opens a short list, a tap there chooses and leads back:

| Button | Choices |
| --- | --- |
| Surface | any, more trails, more asphalt |
| Climb | any, flatter, with climbs |
| Direction | any, the eight sides, towards a point on the map |

Under the row the same choices as rows with their words, and the start: my location, a point on the map, the search, the
bookmarks. While it searches, the progress and Cancel take the place of the buttons. Find gives up to 3 loops from the
start back to it, each a row with its shape north up in the color of its grade and the start as a white dot, its real
length and climbing. A tap opens the overview, as any route's; the way back from it, its "Other ways" (Cancel, where it
is the only one) and the cross of its card on the map lead to the loops again, the one looked at marked.

Rules:
- The surface and the climb only rank the loops found; the router is the same, and none off the length by more than
  a quarter is offered. So with nothing flatter around, the nearest is shown, without a word (the owner's choice of
  2026-12-30, as is no share of trails on the screen).
- A trail is a track or a path without pavement (a forest track for walking too). Footways of a park and streets of
  gravel are neither trails nor paved. The shares are counted from the route as built, not by building it again.
- `GetPenalty`, lower is better: 2 × the error of the length, 1.5 × the repeated share; asked a climb, ± 30 × the
  ascent per meter; asked a surface, − 1.5 × its share. Tried on Carinthia's map (Klagenfurt, a flat place, the hills).
- Directions tried: any direction, every 60°; one asked, it and 40° to each side (a general direction, as
  Garmin's round-trip courses take one; GraphHopper's round trip takes a heading likewise). Each direction is
  built up to twice, the radius corrected by the length found. Twelve instead of six took twice the time.
- Towards a point: the bearing from the start to it. A side chosen drops the point and the other way round.
- The surface, the climb, the side, the way of travel and the length are stored; the start and the point are kept until
  the app ends. An old stored difficulty is not read.
- The start chosen is the start and the finish of the planned loop; the way there is the approach, found later too, when
  the position comes after the plan. Loops found from another start or towards another point are dropped.
- Without a position and with "my location" as the start Find asks, as a route by points does: "Choose on map" or
  "Wait for GPS", which searches by itself once the position is known.
- The loop's direction is the real one: from the start to the middle of its way (the points weighted by the
  length around them, not by their number, so a curvy stretch does not pull it).
- Variants are other ways: a loop with over half of its shape within 75 m of a better one's way is dropped
  (our choices; neighbouring directions often meet on the same roads, or on a street or path alongside, which
  exact shared segments missed). So fewer than 3 may be offered. Two loops of the same length and climbing
  may still be offered on flat ground: their radius is fitted to the length; their ways differ.
- The shape: 40 points evenly along the way.
- The loops found are kept until another search or the start. The planned route is one of them until its points or its
  way of travel change: then it is a route of its own, and the cross leads to the map.
- The lengths offered: 1–60 by 1 on foot, 5–200 by 5 by bicycle, in kilometers or miles; a kept one is brought to the
  nearest offered. The maximum heart rate of the settings, a wheel too on Wear OS: by the age, then 120–220 by 5.
- A wheel among the rows of a list turns after a tap, framed; on Wear OS scrolling the list lets it go. There a value
  is kept as the wheel turns and shown at its rest: a list composed anew takes the swipe over from the wheel.
- On Wear OS the screen begins right under the clock (`ListForm.TIGHT`).
- A screen reader hears of a button its row's name and value: "Surface, more trails".

Core: `screen_lists.*`: `GetLoopLengths`, `GetLoopLength`, `GetMaxHeartRates`; `route_ends.*`: `RouteEnd::LoopStart`,
`LoopTowards`, `IsOfLoop`: the points are chosen as the ends of [a route by points](#a-route-by-points), by the same
`wantedEnd`; `route_composition.*`: `IsTrail`, `GetTrailShare`, `GetPavedShare`; `route_generator.*`: `LoopClimb`,
`LoopSurface`, `LoopRequest`, `LoopRoute::m_bearing`, `m_outline`, `m_trailShare`, `m_pavedShare`;
`LoopGenerator::GetPenalty`, `GetWantedBearing`, `GetBearings`, `GetBearing`, `GetNearShare`, `GetOutline`.

watchOS: `WatchLoopRequest`, `MWMWatchLoop.bearing`, `outline`; `loops(_:progress:)` of `Navigator`; `LoopScreen` (the
wheel's length on one line, as "10 km" broke into letters on 40 mm), `LoopOutline`.

Wear OS: `LoopScreen.kt`, `LoopSearch.kt` (the search and the question), `LoopWishes.kt` (the choices and their lists),
`ButtonRows.kt` (the row, one with the overview's), `WheelChoice.kt` (the wheel), `LoopSettings.kt`,
`WearRouter::FindLoops`; the shape is `Outline` of `TrailScreens.kt`.

Strings: `watch_loop_surface*`, `watch_loop_climb*`, `watch_loop_towards`, `watch_loop_direction`,
`watch_direction_any`, `watch_direction_n` … `watch_direction_nw`.

Tests: `route_generator_tests.cpp`: `LoopGenerator_NearShare` (a street alongside is the same way, 200 m off
another), `LoopGenerator_Bearing` (a square's direction, a curvy side not pulling it, north is 0 not 2π),
`LoopGenerator_Bearings`, `LoopGenerator_WantedBearing`, `LoopGenerator_Penalty`, `LoopGenerator_Outline`;
`LoopGenerator_RealMap` with `OMIM_LOOP_MAP` (Carinthia): lengths within 25%, no two variants with over 60%
of the shape within 100 m of each other, the side asked kept, "flatter" not steeper than "any" nor "with climbs"
flatter, the shares likewise; `RouteComposition_Shares`, `RouteEnds_RowsOfARoundTrip`; both bridges by one table,
`loop_cases.hpp`; on Wear OS `LoopSettingsTest`, `NavigatorLoopTest`, `LoopSearchTest`, `LoopWishesTest`.

Regression checks, on 40 and 49 mm, 192 and 240 dp: the first screen whole, "200 km" too; at 46.6257,14.2900, 10 km
walking to the South: up to 3 loops, each shape below its white start dot; East: to the right of the dot; a start chosen
on the map leads back to this screen, its overview has "To start"; without a position the question, then the search
by itself; a row opens the route, the cross of the map leads back to it, marked.

History: step 12 of the plan; the screen with four buttons on 2026-12-30.

## A route by points

What the user sees: "By points" of a place's dial makes the place the point A, with the way there from where the user
is, and each tap on the map puts the next one, with a red pin and its letter; the leg to it is dashed until the blue
check accepts it, then B is a letter as a route's stops have. So on to Z, and the green button makes one route of them
all. The map stays where the user has it.

| Step | Words | Button |
|---|---|---|
| A alone | "Point B"; "tap the map" | blue: the search, what is found is put and shown |
| A point put, not accepted | the length of the whole way to it, large; "C • +490 m" | blue check: accepts it |
| All accepted, two or more | the length, large; "From me • A–D", from A "A–D" | green: the route, its overview opens |
| The same, the position not known yet | the length from A; "A–D" | green: asks where to start |
| "Wait for GPS" answered | the same length; "Finding GPS • A–D", the points as they are | blue "Route from": starts at A after all |
| The same, no way or no map from the user to A | the length; "no way" or the map's name | blue "Route from": starts at A |
| A tap on an accepted point: it is larger, with a ring | "Point B"; "tap the map" | red bin: takes it out, the letters close up |
| The same with A | "Point A"; "tap the map" | a dial: "Route from" or "From me", with two points or more "Back here" ("Замкнуть", 9 letters or so in every language), the bin |

Where it starts:
- At the user, however far A is (the user's choice): the way to A is the first leg, looked for, drawn and counted as any
  other. The route is made as "Route to" with stops, from the position as it is then. A position not known yet brings
  the leg when it comes.
- Without a position yet the green button and "Back here" ask, under "Location not determined" (the
  owner's choice): "From point A" makes the route from A at once, for this route only, the points still start at the
  user; "Wait for GPS" keeps the points on the map; the cross changes nothing. The way from the user to A comes with the
  position then, as an [approach](#approach-to-the-start).
- While the position is waited for, all is as before it: a tap puts the next point or chooses one, a long tap picks. Any
  of them ends the wait, and so do the cross (only the wait, the points stay), no way between the points and a location
  turned off. With the position the route is made, a round one round; its overview opens, but over no other screen, as
  for a "Route to" that waited.
- At A without the location access or with the location off, and by the user's own choice in A's dial, for the whole
  draft: "Route from" starts at A, "From me" at the user again. The way there is then the approach of a route from a
  chosen start, not counted.
- No way or no map from the user to A, with all the rest found, is no dead end: the card's button starts at A. With
  another map missing too the route is made, its overview offers them all.
- The user's way is looked for again once they are more than 60 m from where it began, as an approach is, and not before
  the one looked for is found.
- The first point marked is A after the route is made too, on the map, in the overview, on the card of a stop passed by.
  So it is for every route with stops: from the user they are A, B, C, from a chosen start B, C, D. A chosen start keeps
  them so on the way, when its own mark is gone, and over a killed app.

Rules:
- A tap elsewhere moves the point not accepted; the accepted one that was tapped too: it is then not accepted, under the
  same letter, both its legs are dashed. A tap within 12 points of an accepted one is on it, as of a
  [picked point](#picking-a-point), whatever else the map has there; else on a place's icon the point is the place, with
  its name.
- A long tap brings the mark of a picked point, its check puts and accepts the point at once. At Z a tap puts nothing.
- "Back here" makes the route at once, with A as its finish too, wherever it starts. To end at the user a tap on the
  position puts a point there: its dot takes no tap.
- The cross goes one step back: the point not accepted goes, or returns to where it was; a tapped one is let go; else
  the points go. With two accepted or more that is asked first.
- The check becomes the green button under the finger: no button acts for 0.5 s after it, nor after the bin (our
  choice). Double Tap accepts and makes the route, it never removes.
- A leg not found yet counts by its straight length, the number has "≈", every button works. No way to a point is told
  under the length and its check is off; a tap elsewhere goes on. A map that is missing is told by its name, the check
  works, the overview offers the maps.
- The map moves only for a point too near to the screen's edge, the cross or the card, and only as far as it needs;
  after the route's Cancel it is where it was before the route was shown whole, with a new point all of them are shown.
- The points stay while the route is planned: its Cancel, its cross on the map and a route that could not be made lead
  back to them, as they are in the route then: turned round, from another start, without one removed by its bin, with
  one [added](#the-ends-of-a-planned-route) or a stop, its finish the last of them, my location too. The legs known stay
  known. A route back to A by "Back here", not changed, leaves the points as they were. "Route to" and "Route from" on
  another place make another route: the points go. They stay over a dimmed screen, another screen and a free recording,
  which only hides them, not over a killed app. The start of the navigation and a route, a trail or a direction taken
  from elsewhere drop them.
- The legs go by the kept way of travel and its roads to avoid, straight for the ruler; when those or the maps change
  they are found again. One is looked for at a time, that of the pin first; it is stopped when its point moves on.
- A stretch gone twice is drawn once, solid before dashed; a straight piece off any way is dashed, as in a route.
- Not offered while a route is planned, during an outing and while the phone guides. The menu's button is away
  meanwhile.

Core: `route_draft.*`: `RouteDraft` (every rule but the search of a leg: `SetUser`, `SetCanLocate`, `SetStartsAtUser`,
`Tap`, `Put`, `Accept`, `Remove`, `Back`, `AsksForStart`, `WaitForUser`, `TakeAwaited`, `MakeRoute`, `SetRoute`,
`GetCard`, `GetMarks`, `GetLines`, `GetLegToFind`, `SetLeg`),
`FindDraftLeg`;
`UserLayer::SetDraft`, `UserMark::m_isChosen`; `GetStopLetter` (`pick_point.hpp`); `screen::GetLeastMoveClear`
(`navigation_screen.hpp`); `PlaceAction::ByPoints`, `PlaceState::m_canGoByPoints`.

watchOS: `RouteDraft.swift` (the legs one after another, the button's 0.5 s, `DraftStartDial`, `AppModel.startDraft`,
`makeDraftRoute`, `buildDraft`, `buildAwaitedDraft`, `reopenDraft`), `MapCardKind.draft`, `MapPin`, `MapModel.setDraft`, `Navigator.draftLeg`; the bridge
`MWMWatchRouteDraft.h`, `MWMWatchRouter.draftLeg(from:to:type:)`, `MWMWatchMap.setDraft`.

Wear OS: `RouteDraft` (the legs one after another on the `RouterThread`, the button's 0.5 s), `DraftState`,
`RoutePoints`; `DraftCard.kt` (`AppState.startDraft`, `actOnDraft`, `makeDraftRoute`, `buildDraft`, `buildAwaitedDraft`,
`reopenDraft`, `DraftStartDial`, `DraftDialogs`), `OpenCard.Draft`, `MapPin`, `MapFit.setFocus` (`movesLeast`),
`Navigator.takePointsLeft`; the bridge `DraftNative` (`WearDraftJni.cpp`), `RouterNative.nativeFindDraftLeg`,
`WearMapNative.nativeSetDraft`. The card is the one along the lower arc with its button at the rim; with A chosen it is
a place's, over the dial in the middle, as the arc leaves no room for a dial (our choice). The question without a
position is the system's dialog with "Wait for GPS" as its main answer; Go of the overview waits for the position then,
and for the way to A.

Tests: `route_draft_tests.cpp`, `route_draft_cases.cpp` with `WatchBridge_RouteDraftIsTheCore` and
`WearBridge_RouteDraftIsTheCore`, `RouteDraftTest`, `RoutePointsTest`, `OpenCardTest`, `PickPoint_StopLetter`,
`NavigatorPlannedTest.aRouteClosedLeavesItsPoints`, `aRouteLeavesThePlacesAskedFor`,
`NavigatorPlannedTest.goingFromAMarkedStart`, `FollowedRouteTest.keepsWhetherTheStartWasMarked`,
`ScreenLists_PlaceActions`, `NavigationScreen_LeastMoveClear`, the draft's lines and marks in `user_layer_tests.cpp`.

Regression checks, on 40 and 49 mm, 192 dp and xl, at 46.6335,14.2860, zoom 14.6: four points by taps, the map still;
two quick taps on the check open no overview; B tapped, moved, the cross: it is back; a point beside the cross and one at the edge: the
map moves a little; the route, Cancel: the points and the map as before; A tapped, "Back here": a longer route, A its
finish; the cross with two points asks; a point in Graz without its map: "No maps", the overview offers Styria. With the
position at 46.6320,14.2890 the way begins there and the overview's list has A and B; A's dial, "Route from": shorter by
the way to A, the overview's stop is B. Without a position the green button asks; "Wait for GPS", then a tap: the point D,
the button is green again; "Wait for GPS", then the position: the overview from the user; "From point A", then the
position: the arrival is later, "To the start" is in the overview, the green dashed way on the map.

## The ends of a planned route

What the user sees: in the overview the start, the finish and "Add destination" are rows to tap. Each opens one short
list: my location, the point at the route's other end, the map, the search, the marks. So a planned route is made one
from the user or from any point, to any point, there and back or a round one.

| Row | What it does | Not there |
|---|---|---|
| My location, first; checked while it is the start or the finish | The place at that moment | Of an added destination when the finish is there already; without the location access; without a position yet, but for the start in use |
| The point at the other end, with its letter | For the start the first stop, which is a stop no more; for the finish and an added destination the chosen start | No stop; no start chosen; the end is there already |
| On the map | The map, its card asks to tap it; the cross there leads back to the route | |
| Search, Marks | Their screens; what is taken there goes to this end | |

Rules:
- A place from the map, the search or the marks replaces the end that was opened, the stops stay. One place is taken,
  the next one tapped is a place as any other.
- My location and the point at the other end drop no point (the owner's choice): the old start is the first stop then,
  the old finish the last one, as it is of an added destination. From A to B, the start set to my location: from the
  user by A to B, and "A" in the same list brings the start back to A. By A to B, the finish set to my location: back
  from B to the user. "Delete" of the start is what drops it. A start without a finish yet becomes the finish.
- Two chosen points within 30 m (our choice, about the error of a position between houses) are never one after another:
  the new end takes the stop's place. A stop at the user's own place stays, the start goes with them.
- Never a route without a length: when both ends would be at one place without a stop between them, the place that was
  at the end just changed becomes the stop.
- A row that is in use already only closes the list.
- My location is the start as the user goes, the finish is the place where they were when it was chosen. Once the
  navigation starts it is not "Your location" any more: a finish where the route began is "Start", another one
  "Finish", a stop its coordinates. Without a position yet the route waits for it on the map.
- A trail tapped is the end by its point nearest to the way; the route's way of travel stays.
- A point is removed by "Delete", the last row of its end's list, or by the bin its row shows when swiped to the left;
  only of the plan, it is [not asked about](#bookmark-lists). Without a finish its row is there too.
- A tap on a stop offers Earlier, Later and Delete, the first without Earlier and the last without Later. On the Apple
  Watch a swipe to the right moves it too. No small buttons in the rows: a slip there cost a stop or the route.
- Reverse: from a chosen start the ends change places and the stops turn round. From the user the start stays, me > A >
  B > C becomes me > C > B > A; a finish at the user's place stays too. Not there when it would change nothing: from
  the user without stops, or there and back by one.
- Not along a track or a trail, not while navigating, not of the phone's route. A [round trip](#round-trip-variants)
  found by the watch is a route by its points there: changed, it is an ordinary route.

Core: `route_ends.*`: `GetEndRows`, `SetRouteEnd`, `GetReversed`, `IsSamePlace`; `PlaceState::m_wantedEnd`
(`screen_lists.hpp`).

watchOS: `RouteEndScreen`, `AppModel.choose`, `takeWantedEnd`, `wantedAction` (`NavigationRoute.swift`),
`Navigator.wantedEnd`, `rows(of:canLocate:)`, `setEnd`, `nameMyPlaces`; the bridge `MWMWatchRouteEnds.h`.

Wear OS: `RouteEndScreen`, `AppState.choose`, `takeWantedEnd`, `Navigator.wantedAction`; `RouteEnds.kt`
(`Navigator.wantedEnd`, `endRows`, `setEnd`, `nameMyPlaces`, `wayFrom`, `hasPoint`, `removePoint`),
`canMoveStop`; the bridge `RouteEndsNative`.

Tests: `route_ends_tests.cpp`, `WatchBridge_RouteEndsAreTheCore`, `WearBridge_RouteEndsAreTheCore`, `RoutePointsTest`,
`NavigatorPlannedTest` (`theCrossOfAnEndWantedKeepsTheRoute`, `aStartWithoutAFinishWaitsForAnother`,
`aRouteOfPointsIsTurnedByTheCore`), `ScreenLists_PlaceActions`,
`GuidanceSimulation_RoundRouteRealMap` (a round route is not over at its start and is over at its end).

Regression checks, on 40 and 49 mm, 192 dp and xl, at 46.6320,14.2890: a route to 46.6345,14.2800, the finish set to my
location: the way there and back, the place is the stop A; the finish's list has the check at my location. By points from the user to
A and B, the finish set to my location: A and B are both stops. Then the start set to A and to my location again: A and
B are both there. The start on the map: the card asks for it, the cross leaves the route; a place's dial has "Route
from" in blue, it is A then and the old A is B. By points A, B, C from the user, "Add destination", the search, a water:
the cross over the map shows A to D whole; Reverse in the overview, the cross: D is the first. Start, the finish is
called "Start" for a route from the user. Back from the search with nothing taken: a place tapped is a place as any
other. Leave the overview while its lines run and come back: the lines are at their start.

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

Wear OS: `UserPainter.kt` draws the frame's marks on the platform canvas the same way, `PinPainter.kt` the
dropped pin; the hearts are My places of `library/Library.kt`.

Tests: `user_layer_tests.cpp`: `UserLayer_MarkShapes`, `UserLayer_Bookmarks`, `UserLayer_RoutePoints`.

History: d89e94a, 90ab2c8, fd5f02b.

## The map's look

What the user sees: a new watch shows the outdoors style with contour lines and hill shading, where the terrain of the
map is there (it comes with every map).

Rules:
- "Outdoors" and "Terrain" are on until the user turns them off (the owner's rule, 2026-12-28); the trails are off.
- What the user chose stays. Updated from a version with both off, a watch where they were never set gets them on. watchOS
  keeps each setting by itself, "Outdoors" with the appearance too; Wear OS keeps all of them at any change of one, so
  there whoever changed any setting before keeps the plain map: no and never chosen are not told apart.
- Paths and tracks are drawn from zoom 13 on. Farther their dashes run together into noise; the
  [trails](#tracks-and-trails) turned on stay from zoom 12 on, so do cycleways: farther only scraps of them are left in
  a town (`kNoCyclewaysMaxZoom`, the owner's choice, 2026-12-28). Streets stay.
- A trail is a pale band under its road or path, whose own dashes stay seen on it: 3.6 points wide at least and 2.2
  wider than the road, opacity 0.62 (the owner's choice of three looks, 2026-12-28). Thinner from afar, so that the
  loops of a serpentine do not run together: 3.2 and 1.8 at zoom 13, 2.6 and 1.4 at zoom 12 (`GetTrailSize`).
- The mark's color is softened (`SoftenTrailColor`), but not where the map around is of the same one: the yellow
  everywhere and the blue in Neon Blue stay stronger, the red in Roadster is lighter than its red streets.
- Two or three trails along one path take turns in the band, 15 points each, 13 at zoom 13 and 11 at zoom 12: shorter
  ones flicker. More than three are not told apart.
- A cycleway with a trail is drawn over the band as a footway, a path for bicycles by its own dashes alone: their blue or
  violet line fights with the band. Without a trail they stay as they are. The phone's styles are not touched.
- A trail without a color in the map is orange on foot and violet by bicycle, in its card and lists too.
- The dashes of a path on a trail's band are translucent in Neon Blue: at full strength they hide the band.
- Every fourth or fifth contour line is bolder and has its height, the rest are thin, pale and without one: brown in the
  light look, sand in the dark one, the hue of the map in the other two; sea depths are blue (`kContourSteps`).

  | Zoom | A line each, m | Bold each, m | A line each, ft | Bold each, ft |
  |---|---|---|---|---|
  | 12 | 200 | 1000 | 500 | 2500 |
  | 13 | 100 | 500 | 200 | 1000 |
  | 14 | 50 | 200 | 100 | 500 |
  | 15 | 20 | 100 | 50 | 250 |
  | 16 and closer | 10 | 50 | 20 | 100 |

  At zoom 14 bold is each 200 m, not 250, for round heights: 500, 1500 and 2500 m turn pale there, but 250 and 750 would
  be gone at zoom 15.
- At zoom 11, the farthest with contour lines, almost none are left (the owner's rule, 2026-12-28): one each 500 m or
  2000 feet, thin, pale and without heights. The shading shows the mountains there. Points of a line nearer
  than 3 points of the screen are dropped (`kFarContourPointStep`): its small turns are not seen, but slow the drawing.
- All icons are one family, drawn for the watches (`data/styles/map_icons`): a white glyph in a circle with a color by
  meaning, in Neon Blue and Roadster a dark circle with a colored rim and glyph (the owner's choice, 2026-12-29).

  | Color | What |
  |---|---|
  | cyan | drinking water, springs, waterfalls, swimming |
  | green | nature, sport and leisure |
  | violet | huts, shelters, camp sites, hotels |
  | orange | food and food shops |
  | blue | transport, parking, fuel |
  | brown | sights, culture, religion |
  | grey | shops and services; water not for drinking, crossed out |
  | red | health and emergency |

- From afar an icon is the same glyph without its circle, small and in the same color; a peak is a triangle. Gates,
  barriers, masts and the like never have a circle and are a bit translucent. Metro logos are the cities' own.
- Water, huts, shelters, camp sites, peaks, passes and viewpoints are 11 % bigger than the rest: 20 points, not 18.
- A tap is told from a spring and ruins from a castle. With "Outdoors" off, in the phone's style, they are not: both waters
  are a drop, both others a tower.
- Numbers of houses are shown from zoom 18 on, not from 16: on a small screen they are noise before.
- The name of a road or a river lies along a gentle bend where no straight piece is long enough for it. It follows one
  smooth curve, not each jag of the line: at most 12 degrees between neighbour letters and 70 in all, both turns of an S
  counted, read from either end, and the line no farther from the letters' middle than 0.35 of their size. Otherwise
  there is no name.
- Such names come after all the other labels and never push one out. The road chooses the place, not what is free just
  now: there is no name nearer than 2.5 of its widths to another place for the same one, straight or better bent, also
  where that one is hidden or out of the screen. Else the name would jump between the two as the map is turned.
- A name along a bend is one piece: it moves, turns and is zoomed whole, and reads from left to right as a straight one.
  Not on a tilted map or an outing, and not where letters join or run from the right (Arabic, Hebrew, Devanagari).
- Light and dark have colors of the watches' own: calmer greens, bluer water, an outline around every name, in the dark
  one weaker shading (`kDarkShadeStrength`). With "Outdoors" off the map and its contour lines are the phone's.
- The automatic appearance is dark while the sun is down at the user's place, right from the first frame: asked as the
  app starts, comes back and as the screen lights up. The place is the position, else the last one of the time before,
  else the saved middle of the map; without any of them light. It is asked again once, at the next sunrise, sunset or
  end of the UTC day (`GetCurrentView`), so it changes also while no positions come. An appearance chosen by the user
  never changes by itself. On watchOS the system's own picture of the app, as it was left, may be seen for the first
  moments of its coming back.

Core: `libs/wearable/look.*` (`GetCurrentView`), `daylight.*` (`IsNight`, `GetNextNightCheck`);
`libs/cpu_render/tile_renderer.cpp` (`kNoPathsMaxZoom`, `MakeTrailBand`, `LineCutter`, `GetTrailColor`),
`bent_text.*` (`FindGentlePart` for a tile, `BendText` for a frame), `outdoor_places.*` (`IsPath`),
`LineLayerPrimitive`; `WearableFramework::ReadSymbolsFile`, `GetSymbolsFolder`;
`data/styles/outdoors/include/watch_icons.mapcss`.

watchOS: `MapModel.swift` (`outdoorsKey`, `terrainKey`, `updateView`), `LayersScreen`; `WatchCanvas.mm`
(`DrawLineLayer`, `LabelImages::CreateBent`).

Wear OS: `MapSettings.kt`, `CurrentView.kt`, `LayersScreen` (`ListScreens.kt`); `TileRasterizer.kt` (`drawLineLayer`);
`LabelPainter.kt` (`drawText`).

Tests: `Look_CurrentView`, `Daylight_NextNightCheck`, `Daylight_NightBySeconds`, `CurrentViewTest`,
`TileRenderer_NoPathsFromAfar`, `TileRenderer_NoCyclewaysFromAfar`, `OutdoorPlaces_Paths`, `TileRenderer_Trails`,
`TileRenderer_TrailBand`, `TileRenderer_TrailColor`, `TileRenderer_SoftenTrailColor`, `TileRenderer_DashesAcrossTiles`,
`TileRenderer_CyclewaysOfTrails`, `TileRenderer_PathsOnTrails`, `TileRenderer_LineChains`, `Contours_*`,
`Terrain_WatchStyles`, `WatchStyles_*`, `WearableFramework_SymbolsOfEveryView`; `WatchBridge_LineLayer`;
`BentText_*`, `WearableFramework_NamesAlongBends`, `WearBridge_NamesAlongBends`; `MapSettingsTest.kt`,
`TileRasterizerTest.kt`. By hand on watchOS, which has no Swift tests: a fresh app, and one with each turned off. The trails: two on one path at 46.6111,
14.1450 (zoom 14), a cycle route in a town at 46.6160, 13.8480 (zoom 15), a red one in red streets at 46.6600, 14.6280
(zoom 14), a blue one at 46.6120, 14.5900 (zoom 13).

## The map of an outing

What the user sees: during a navigation or a recording the map names settlements, peaks and volcanoes in capsules,
shows water, huts, shelters and toilets by their icons with the circle, at zooms where the map has them small too, and
the user's marks as round badges, and keeps mountain passes and saddles; streets, house numbers and the rest are not
named.
Under the position is the name of the way being followed. The map leans back all the while.

Rules:
- On the route (within 30 m; left at 60 m, so that one stray position changes nothing) only the next places ahead are
  shown; off it all of them. A place selected keeps its icon.
- A place's name is shown whole or not at all: beside the panel, inside the rim, under the clock, with the same gap as
  the way's name, and off the position's mark, which is lost on a white capsule. It is looked at where the name is now,
  as the map moves.
- A pass or a saddle stays as the map draws it, its icon and its name (the owner's rule, 2026-12-24), without its
  height: a capsule with both is too wide for a small round screen. It is not among the places ahead on the route.
- A saved place is its mark alone, without its name, but within 30 m of the route's destination or a stop.
- Where the way along a trail or a track has no name, the name of the trail or the track is told, only on it. Roads,
  the phone's route and a recovered line have none.
- The map leans back during the whole outing: turned along the way or north up, standing without a direction yet, moved
  away from the position too (the owner's rule, 2026-12-24). The nearer, the more: 25° on foot and 30° by bicycle from
  zoom 16 on, where walks and rides go, then evenly less with each level out (19°/22.5° at 15, 12.5°/15° at 14, 6°/7.5° at
  13, the double tap's overview), none from 12 out, where 5 km and more are on the screen (our choice). The tilt goes on
  with the zoom, by no jump. Without an outing the map is flat.
- It costs at most 12 tiles a frame at the whole zoom levels of a walk and a ride and 17 between them, as before; the flat
  map turned takes up to 16 and 25.
- While followed the position is low when the map is turned along the way: the arrow looks up, more of what is ahead is
  seen. North up it is in the middle of what the panel leaves, seen as far to every side, in a navigation and in a
  recording alike (the owner's rule, 2026-12-24); so also before the first direction. The compass button's tap glides
  between the two.
- Moved by the user, or a place selected on it, the map stays turned as it was, as the phone's (north up until
  2026-12-24: it turned in one frame, the arrow with it); what is in the screen's middle stays there, and what is under
  the finger stays under it. An area shown (a route, a track) and a place shown from a list are north up. When the
  outing or its panel ends, the position glides to its other place.
- Whatever the user zooms by (the crown, a +/- button, a double tap), the auto zoom leaves that zoom for 10 s, then goes on
  with the next position (`screen::GetAutoZoom`). It goes there by the buttons' glide of 0.3 s (`animateZoom`), at once
  only off a bright screen.
- A place selected slides over its card in one move, on the leaned and turned map too, the map's center coming from the
  followed position's place to the screen's middle by the same move: a card that comes while the map slides turns
  the slide, no second one follows it (`MapModel.keepFocusClear`, `MapFit` on Wear OS).
- An area shown on an outing (a route, a track) is as much smaller as it needs to be whole on the leaned map.

Core: `libs/wearable/map_labels.*` (`GetLabelForm`, `GetPlaceIcon`, `PlacesAhead`, `FollowedWay`), `screen::IsNameWhole`,
`screen::GetFollowedAnchor`, `screen::IsPositionLow`, `screen::FitOnScreen`, `WearableFramework::SetOuting`, `GetFrame`, `IsSeen`, `UserLayer::SetOuting`, `IsMapTurned`,
`tilt.*`; `libs/cpu_render/outdoor_places.*` (`IsPass`).

watchOS: `MapModel.swift` (`updateOuting`, `stopFollowing`, `leftView`, `glideInPlace`, `frameCamera`),
`MapLabelsView.swift`.

Wear OS: `MapModel.kt`, `MapRenderer.kt`, `FrameShape.kt`, `LabelPainter.kt`.

Tests: `map_labels_tests.cpp`, `tilt_tests.cpp`, `user_layer_tests.cpp` (`UserLayer_BookmarksOnAnOuting`),
`navigation_screen_tests.cpp` (`NavigationScreen_NameIsWholeOrHidden`), `wearable_framework_tests.cpp`
(`WearableFramework_Outing`, `_SelectedPlaceStays`, `_LeaveFollowing`, `_TilesOnWholePixels`), `MapCameraTest.kt`.

## Zoom button

What the user sees: the setting "Zoom buttons" (off by default) puts one round button next to "my position", with a plus
and a minus on it. A tap opens the + and the - out of it, by the motion of the [place's dial](#what-to-do-with-a-place). They stay
open while the map is zoomed and moved by the finger; the button, a cross then, folds them. The owner's choice
(2026-12-25): the + and the - alone stood too far apart along the rim.

Rules:
- The button is there only while there is room for it, the + and the - among the other controls (a card, a route's
  buttons, an outing's notice): else it is not shown, and folds if it is open. Beside the side panel what is drawn keeps
  off the user's own mark, low or in the middle.
- They follow "my position" down the edge, each target touching the one before. A - that does not fit there (a low
  square screen, a button at the bottom) is beside the +, else beside the button.
- They fold too when a card or the place's dial opens, a route is planned or begins, a point is picked, another screen
  opens over the map, the screen dims and the app is left. A tap on the map does what it always does.
- The map beside them is not dimmed, and they have no words nor a gesture of a main action.

Core: `screen::GetZoomDial` (`navigation_screen.*`).

Apple Watch: `MapScreen.zoomDial`, `SpeedDial` with a `StayingDial`, `MapCircleStyle` (`SpeedDial.swift`),
`MapModel.zoomDial`, `isZoomDialOpen`; `MWMWatchMap.zoomDial`. The three are in a column at the right edge, the first
right under the bar of "my position".

Wear OS: `ZoomDial.kt`, a dial that stays open (`DialLook.staysOpen` in `SpeedDial.kt`), `MapFit.setZoomDial`,
`WearMapNative.nativeZoomDial`. The menu and "my position" lie along the round rim (`TopPlaces.kt`), 45 degrees from
12 o'clock or nearer to it where the watch is small, so that three more targets of 48 dp fit after the position; in the
corners of a square watch. The system's back folds the zoom button first.

Tests: `navigation_screen_tests.cpp` (`NavigationScreen_ZoomDial*`: every size, the targets whole and apart, the arrow
free beside the panel, a notice, a card), `TopPlacesTest.kt`.

## Ring of scale

What the user sees: while the zoom is changed by hand (the crown or the bezel, a +/- button, a double tap), a thin ring
around the position, or around the middle of the seen map once it is moved. It is always as large; the distance to it,
written on it, runs with the zoom: "85 m", "340 m", "1.2 km", "12 km". It is gone soon after the last change. Done on
both watches.

Rules:
- The ring is 52 % of the room around its center wide (our choice: clear of the buttons on the smallest watches, the
  open + and - too). It is the number that changes, with each picture, also while the next frame of the map is not
  ready.
- The number is the distance on the ground to the ring by two digits, so it is at most 5 % off. Meters, from 1000 m
  kilometers; feet, from half a mile on miles: "900 ft", "0.75 mi", "1.2 mi".
- The scale is the flat map's at the latitude of the ring's center; the poles' is that of the map's edge.
- Whole at once with a change, for 1.5 s after the last one, then it fades in 0.4 s (our choice, to be checked on real
  watches). A change while it fades shows it whole again.
- The text is the core's own; the unit's word and the space before it are the same as in the other distances.
- It lies on the ground: a circle of the flat map, leaned back with it.
- The room is what is seen of the map around the ring's center: twice the way to the nearest edge, the screen's, the rim
  of a round one or the panel's, so that the ring is whole around a low position too. Once the map is moved the center is
  the middle of the map beside the panel. At least 30 % of the smaller side, for a position gliding back from the edge.
  One rule for both watches.
- The text is on the line right of and below the center, and the line is interrupted under it. When it is not whole
  there (4 points from the sides or the rim, 14 from the top and the bottom) or not clear of what lies over the map (the
  panel, the buttons, the bars, the clock on Wear OS, the name of the way under the position, the position itself on a
  moved map) by 4 points, it goes to the nearest point of the line where it is. With no such point it lies over a
  control, and with none on the screen right below. A small ring's text goes out of the ring, off the position's mark.
- Only by hand: the auto zoom, the way back to the position and a route shown whole do not show it; a double tap back to
  a shown route does. Gone at once when the screen is dimmed, the map is hidden or a place's card opens; not shown under
  that card, and it does not come back after them.
- Over the map and its labels, under the name of the way and the position's mark.
- Drawn on demand: no frames while it holds, those of the fade, then none (Wear OS).

Core: `libs/wearable/scale_ring.*`: `GetMetersPerPixel`, `GetScaleRing` (the radius and the text), `GetScaleRingRoom`,
`GetScaleRingShape` (the line and the text's place on the screen), `ScaleRingFader` (`Aim` with each change by hand,
`Step`, `IsSettled`, `Get`; an infinite step: gone at once).

watchOS: `ScaleRingView.swift` (`ScaleRing` the state, `ScaleRingView` in `MapLabelsView`), `MapModel.userZooms`,
`updateScaleRing`; the bridge: `MWMWatchMap.metersPerPx(latitude:zoom:)`, `WatchScaleRing`, `WatchScaleRingShape`,
`WatchScaleRingRoom`, `WatchScaleRingFader` (`MWMWatchMap.h`).

Wear OS: `ScaleRingPainter` draws it in `MapRenderer.drawScene`, between the labels and the position.
`MapModel.zoomedByHand` starts it, `MapScene.zoomedByHandAt` carries it to the render thread. The bridge:
`WearMapNative.nativeMetersPerPx`, `nativeScaleRing`, `nativeScaleRingRoom`, `nativeScaleRingShape`, `nativeRingFader*`.

Tests: `scale_ring_tests.cpp`: the scale against the map's own projection, one size at every zoom
(`ScaleRing_OneSize`), the texts and how far off they are (`ScaleRing_Texts`, `ScaleRing_Error`), the line, flat and
leaned (`ScaleRing_Shape*`), the text's place (`ScaleRing_Text*`), the room on a round and a square screen, beside the
panel, around a low position (`ScaleRing_Room*`), the fader's times.

Regression checks: turn the crown while a track is recorded, north up and with the map turned (the position low), with
the map moved, without an outing, in both units, on the light and the dark map: the ring is whole around the position
(the middle of the seen map once moved), its text whole, off the way's name and the zoom button with its + and -. Zoom, then
dim the screen or open a place's card: no ring, and none after; turn under the card: no ring. Wear OS, standing with the compass off: `dumpsys
SurfaceFlinger --latency` of the map's surface tells no new frames after the fade.

## Picking a point

What the user sees: a long press under the finger is not exact. "Map Point" in the menu of an outing, or
without one moving the map after a long press puts a mark in the middle of the seen map: it stands, the map moves
under it by the finger, the crown zooms around it with its [ring of scale](#ring-of-scale). The
[card](#the-one-card-over-the-map) tells what is under the mark (an object, a summit, a junction, else "Map Point") and
how far it is from the user. The blue check, or a tap on the words, opens the usual card of a place: the route there,
the heart, the rest. The cross at the top leaves. On both watches.

Rules:
- The mark is drawn to what is within 12 points of it on the screen (our choice), whatever the zoom: zoomed in, a point
  beside it is chosen. While the map moves the card and the mark's color tell the target already, asked every 0.15 s at
  most; once the map stands for 0.2 s it slides so that the mark is right on it, with a tap on the wrist.
- Once on a target the mark stays on it while the zoom changes, until the map is moved by more than a pixel.
- A place is what a long press would find there, the same search. It is called the same on the card, its card and its
  page, as a stop too: by its name; a house without one by its address, "Main Street, 7", not by the number on the map;
  else by its type.
- A junction is a point from which the drawn ways lead in three directions or more: a way's bend and the border of two
  maps, where one road ends and goes on, are none, nor is a bridge over a road. From zoom 14 on: farther out the small
  ways are not drawn. Told by the names of its ways, two at most, or "Junction".
- A place wins over a junction unless the junction is nearer by more than 4 points: a guidepost stands at the trails' meeting.
- A stop of the route goes before the rest within the 12 points, its letter is drawn over them: the card tells its name,
  the card has the bin to take it out, navigating too ([Stops while navigating](#stops-while-navigating)). One passed
  meanwhile is not told any more. Not along a track or a trail.
- The point the direction to which is shown goes the same way: its name, or "Direction" for one without, and the bin on
  the card ([Direction to a point](#direction-to-a-point)).
- The card's second line is the distance from the user, going on while they walk; the coordinates while the position is
  not known.
- A long press on an empty place gives its point, without an outing only; a drag then goes on from it: the point slides
  under the mark. The finger still down goes on as well, past 24 points, so that its tremble does not. Of a route's
  point and of a trail a drag only moves the map, as before. A tap in the mode brings what is under the finger under the mark.
- The map does not come back to the position by itself while a point is picked, navigating either; the panel is its mark
  meanwhile, the notices stay. The mode ends with a dimmed screen, another screen, a route being built and the arrival.
  Opened from the followed position it goes back there; navigating the map comes back in any case.
- The mark is a thin ring with a dot, the owner's choice of four looks (a pin that rises while the map moves, the corners
  of a square and a crosshair were the others). Of `Look`'s colors with an edge of the map's opposite, so it is seen on
  any map; the accent color on a target.

Core: `libs/wearable/pick_point.*`: `GetNearestJunction`, `FindJunction`, `GetNearestStop`, `GetPickDetail`,
`GetPickMark` (the mark as shapes, drawn as they are by both watches), the constants; `WearableFramework::Pick` what is
under the mark; `GetPlaceTitle` (`place_info.hpp`) what a place is called;
`screen::MenuEntry::PickPoint`.

watchOS: `PickPointView.swift` (`PickMarkView`, `pickedTitle`), `AppModel.startPicking`, `takePicked`,
`MapModel.startPicking`, `pickMoved`, `pickStops`, `cancelPicking`; the bridge
`MWMWatchMap.pick(at:zoom:position:stops:direction:)`, `resetPick`, `WatchPicked`, `WatchPickMarkPart`
(`MWMWatchMap.h`).

Wear OS: `map/PointPicking.kt` (when what is under the mark is asked, when the map slides to it), `map/PickPoint.kt`
(`PickedPoint`, `MapRenderer.pickPoint`), `map/MarkPartsPainter.kt`, `MapModel.startPicking`, `cancelPicking`,
`finishPicking`, `AppState.startPicking`, `takePicked`, `pickedTitle` in `ui/PickPointView.kt`; the bridge
`WearMapNative.nativePick`, `nativeResetPick`, `nativePickMark`, `nativePickStepSeconds`.

Wear OS differs in this:
- The mark is drawn by the map's renderer, with the map's frame, not by a view over it.
- The cross stands in the position button's place. The menu's button is away while a point is picked, so is the hint of
  a route's point at the bottom; the core finds no room for the zoom button between the cross and the card. Back leaves
  the mode too, and a swipe up from the bottom moves the map.
- The mark and the ring of scale have one center, the middle of the seen map (`nativeScaleRingRoom`): the mark is the small
  ring inside, the ring of scale the wide one with its text, for a moment after a zoom.

Tests: `pick_point_tests.cpp` (`PickPoint_*`), `wear_bridge_tests.cpp` (`WearBridge_Pick*`: each target stays once the
mark is on it), the menus in `screen_lists_tests.cpp`; Wear OS: `PointPickingTest`, the slides in `MapCameraTest`.

Regression checks: at a trail's fork in Klagenfurt (46.63838, 14.28765), zoom 15.5: a long press beside it, a drag: the mark
settles on the fork, "Junction"; the crown keeps it there; a tap on the words opens the place's card there. The summit
Predigtstuhl (46.595, 14.35): its name, its height on the card. Record a track: the same from the workout's menu, the
distance goes on while walking; navigating, the map stays under the mark for longer than 10 s; dim the screen: the map
is back at the position.

## Direction to a point

What the user sees: "Direction" (an arrow) on the card of a place, beside the route there: no route, only which way
the point is and how far in a straight line. The point has its mark on the map, a ring with a dot. While it is out of
the seen map a small triangle at the edge points to it, the distance beside it. It works with a recording and without
one, until "Clear the direction" in the menu, in the workout's menu or on the point's card. A tap or a long press on the
mark opens that card: the name or the coordinates, the distance and the red bin. At the point the watch taps once and
tells "You are at the point"; the direction stays.

Rules:
- Never together with guidance: a started route clears the direction, and so does the phone's route once shown. While
  a route is planned the marks are hidden, and are back if it is not started. The card has no "Direction" then.
- A route the phone sends while a direction is set does not come up by itself: it is asked about, as during an outing.
- One target: another place's "Direction" replaces it. It is kept through a restart, with whether it is reached.
- The mark at the edge is on the line from the position to the point, or from the middle of the seen map when the
  position is not on it, is not known or has no room for the mark on that way (it is near the edge or before a button).
  The seen map is the round or the rectangular screen less the side panel; the marks keep off the buttons, the minimal
  panel, a card and the position. A point under a button counts as out of the seen map.
- The mark is taken before what is under it, within a fingertip (22 points, as a point of the route). So is the one at
  the edge: the map does not go to the point then, it may be far away.
- During an outing a tap on the map opens no card: the way there is "Map Point" in the menu, the mark beside the
  point settles on it.
- The card has no pin: the point has its mark. Cleared from the menu meanwhile, it is the card of a usual place.
- The distance goes around its mark to the first place clear of the buttons, the position and the way's name; where a
  narrow map has no such place it may come nearer to the position.
- The way's name gives way to the marks and the distance: it goes to the other side of the position, and is not shown
  where it is not whole there. It comes back once its place is free with room to spare, not to jump.
- The distance is as elsewhere: rounded, in the user's units. Without a position the marks have none.
- Reached is within 30 m (our choice), told once for a target. The tap does not depend on the setting of the turns'
  taps.
- Nothing of it on a dimmed screen, as of the route's line there.
- The marks are worked out when the camera or the position moves, never by a timer.

Core: `libs/wearable/point_direction.*`: `PointDirection` (the target, reached, saved as a line of text),
`GetDirectionMarks` (where the marks and the distance are), `IsOnDirectionMark` (a tap), `GetDirectionTargetMark`,
`GetDirectionEdgeMark` (shapes, drawn as they are by both watches, in the colors of the mark of [Picking a
point](#picking-a-point)); `WearableFramework::GetDirectionMarks`, `Pick` with the direction;
`screen::MenuEntry::ClearDirection`, `screen::PlaceAction::ClearDirection`, `Notice::PointReached`.

watchOS: `PointDirectionView.swift` (`PointDirection`, `PointDirectionView`), `AppModel.showDirection`,
`selectDirection`, `clearDirection`, `MapModel.setDirection`, `hideDirection`, `isOnDirectionMark`, `placeWayName` (the
name gives way); the bridge `WatchPointDirection` (`MWMWatchPosition.h`), `MWMWatchMap.directionMarks`,
`isTap(_:on:radius:)`, `WatchPickMarkPart.directionTarget`, `directionEdge` (`MWMWatchMap.h`).

Wear OS: `ui/DirectionState.kt` (set, cleared, hidden, reached; held by `AppState`: `showDirection`, `offersDirection`,
`selectDirection`), `map/PointDirection.kt` (the core's target, kept in the preferences), `map/DirectionPainter.kt` (the
marks, placed as the renderer draws the map: a frame is asked for only when the target or the distance as text changes),
`LabelPainter.placeWayName` (the name gives way), `OutingNotice` for `POINT_REACHED`; the bridge
`WearMapNative.nativeDirection*`. The clock counts as a control.

Tests: `point_direction_tests.cpp` (`PointDirection_*`), `wear_bridge_tests.cpp` (`WearBridge_DirectionIsTheCore`),
`watch_bridge_tests.mm` (`WatchBridge_PointDirection`), the menus in `screen_lists_tests.cpp`; Wear OS:
`DirectionStateTest`, the phone's route in `PhoneRouteMemoryTest`.

Regression checks: stand at 46.6237, 14.3073, open Lindwurm's card, "Direction": the map is back at the position, the
mark or the triangle with the distance shows. Record a walk with a point out of the map: the triangle keeps beside the
panel, turns with the map, and the distance is not over the arrow. Come within 30 m: one tap, one notice. Restart the
app: the direction is there. Tap the mark, then the triangle, with and without a name: the card with the bin, the map
stays for the triangle; the bin clears it. Record a walk: a tap opens nothing, "Pick a point" beside the mark gives the
same card. A tap 30 points from the mark finds the place there, as ever. Plan a route: no marks; cancel: they are back;
start it: they are gone for good.

## Bookmark lists

What the user sees: Menu > Bookmarks and Tracks lists the lists on the watch, My places first, each shown on the
map or hidden by its eye, "Hide all" or "Show all" above them, "Import Bookmarks and Tracks" below. Import lists the
phone's lists with how many bookmarks and tracks each has: a tap brings one, marked with a check once it is on the
watch; with the phone away, a hint and Retry. A list shows its bookmarks (a dot in its color) and tracks (their
shape and length); a bookmark is shown on the map, added as a stop or routed to; a track is followed on foot or by
bicycle from its nearer end. The phone's list menu has "Send to watch". The names of the bookmarks go
under them, to their right or nowhere, as the phone's setting. Sharing the position (Menu) or a place (its details)
opens the phone's share sheet with the phone's link.

Deleting, the same on both watches:
- What is saved asks once before it goes, wherever it is deleted from: a workout with its Health data, a downloaded map,
  a list, a track, a mark (its name, color and place do not come back). The question tells the whole name, in as many
  lines as it takes. The heart of a place takes it from My places at once: a second tap brings the same back.
- What is only in the plan, a point of a route, goes at once.
- A swipe of the row to the left shows a red bin; there is no undo. A full swipe never deletes by itself: on Wear OS it
  asks about what is saved and opens what a tap on a route's point opens, on the Apple Watch the bin stays open.
- The same is on the page or by a tap too, but for a map: its row has only the swipe, on Wear OS the long press too.
- Not by a swipe: a list on Wear OS, the catalog, the searches, the trails, the settings.
- One row is open at a time, till the list scrolls or the bin has done its work: cancelled, the row is as it was. The
  bin shrinks toward a round rim with its row. The swipe back of Wear OS begins at the left edge, over a row too.
- watchOS: `deletedBySwipe`, `DeleteSwipeButton`, `DeleteRow` (`QuestionScreen.swift`), `StopRow`. Wear OS: `RowBin`,
  `ListRows.row(bin)` over the system's `SwipeToReveal`, "Delete" is an action of the row for TalkBack; `RowBinTest`.

Leaving and cancelling: leaving a screen or the app asks nothing, as what goes on is not lost by it; a button named Cancel
does what it says. A tap on the row of a map being downloaded drops all that has come, and the row does not say so:
asked first, over any screen (`CancelDownloadDialog` on both watches), with the answers in words, Continue the first or
main one. A download over by itself under the question closes it.
- A download goes on without its screen and without the app; it is in Maps.
- Wherever a map to download is shown (Maps, the catalog, the maps a route needs, the card on the map) its second line
  tells the same in the same words: its size; its progress with the size of its file, "38 % • 120 MB"; that it waits for
  a network or for Wi-Fi; why it failed (no space with how much to free, no network, not on the server, interrupted). In
  a row a tap retries, told in the line; on the card the button beside the line does. A file the servers do not have is
  not offered again (`map_download::GetDownloadTap`, `GetFailureKey`).
- "Maps over mobile data" (Settings, System) is on every watch and on by default; nothing is found out about LTE or a
  SIM. Off, no map and no terrain comes over mobile data, the watch's own or the phone's: Wi-Fi and the copy from the
  phone go on. A download then waits, "Waiting for Wi-Fi…" in place of "Waiting for the network…" (`GetWaitingKey`), and
  goes on by itself. Changed while downloads go on or wait, it holds for them at once, and what has come is kept: on the
  Apple Watch they move to the `URLSession` of the other choice, on Wear OS the same work gets the new constraint, and
  one that runs over mobile data stops itself (it goes on 10 s after that stop at the earliest, WorkManager's least).
- The Apple Watch tells the waiting by the download: no byte for 10 s (`IsSilent`), and the next byte ends it. A path
  monitor finds no network on a real watch outside audio streaming and calls (Apple's TN3135), and a background session
  does not tell that it waits. Wear OS knows its networks and tells at once.
- A route being built, and a planned one, waits for the return after the crown on both watches: on Wear OS the build goes
  on there, on the Apple Watch once the app is back. Back from the map on Wear OS is the cross's step
  ([The way to a route](#the-way-to-a-route)).
- A search of round trips ends as its screen is left: the router does one work at a time, others would wait for it. Its
  settings are kept. Stopped, it tells nothing, not "No round trip of this length here".

Rules: a list sent again replaces the one of its name, which the phone keeps unique, and keeps its place and
visibility (`WatchLibrary` matches by name too); the watch's own list, My places, has a fixed id
(0x4F4D_5741_5443_4800, as watchOS) and is named in the language of the day. Tracks come simplified to 1 m (the
phone's `SimplifyDP` for the Apple Watch); bookmark colors as the phone draws them (`ColorFromPredefinedColor`, a
custom one kept). A free recording is saved from its summary as a track of My places named by its start, orange
(0xFF9800) as the phone's recordings; a planned route from its overview too
([The way to a route](#the-way-to-a-route)); new hearts red (0xE51B23). The phone's answers wait 15 s at most: a phone
the watch wakes starts the app's core and loads its bookmarks first.

Core: `libs/kml` (`DeserializerKml`), `ge0::GenerateHttpShowMapUrl`, `libs/wearable/user_layer.*`
(`SetTracksAndBookmarks`, `NamePlacement`).

watchOS: `WatchLibrary.swift`, `PhoneLink.swift`, `ListScreens.swift`; the iPhone's `WatchService.swift` and
`MWMWatchDataSource.mm`.

Wear OS: the watch's `library/` (`Collection`, `Library`, `PhoneLists`), `PhoneLink.kt`, `ui/BookmarkScreens.kt`,
`WearLibraryJni.cpp` (`nativeReadKml`, `nativeShareUrl`); the protocol `WearBookmarks` with `WearBookmarksCodec`:
requests `/organicmaps/bookmarks/lists` and `/send` by `MessageClient.sendRequest`, the list as an item
`/organicmaps/bookmarks/item/<id>` with its KML as an asset, imported and deleted by the watch. On the phone
`WatchRequestService`, `WatchBookmarks` and `ShareActivity` (`organicmaps-wear://share?text=`) in `sdk/wear/gms`,
the lists read by the app's `WatchBookmarksSource` through `WearBridge`.

Tests: `LibraryTest.kt`, `PhoneListsCodecTest.kt`.

Regression checks: with the phone and the watch paired and the phone app closed, open Import: the phone's lists
come; take one: a check, the list in Bookmarks and Tracks, its track and bookmarks on the map. Send it again from
the phone's list menu: still one list. Hide it by its eye: its marks leave the map. On a watch without its phone:
the hint and Retry after 15 s. Share My Location: the phone's share sheet with "I am here on Organic Maps" and
the link.

History: W5.1.

## The phone's route

What the user sees: the phone's settings have "Show on watch" ("On foot and by bicycle", off by default) in the group
"Navigation", there only with a watch that has the app. On, a navigation on foot or by bicycle started on the phone is
on the watch without a question; on Wear OS our map opens there by itself, on Apple Watch a tile with the next turn
comes to the Smart Stack and a touch on it opens our map. Without the switch nothing comes to the watch by itself. The
user plans a route on the phone and taps the watch button of the route preview ("Send to watch", next to Save on Android
and to Save as track on the iPhone; shown when a watch with the app is there and the route is on foot or by bicycle).
Then the watch's menu has "Route from phone": its route on the watch's map and the [card](#the-one-card-over-the-map)
whose green button follows it with the watch's own guidance. While the phone navigates what it sent, the panel has its
next turn and what is left, and nothing else is over the map: a tap on the panel opens the menu, "Go on with the watch"
and "Stop" at its top; while the watch records they are on the outing's pages. Maps > From phone lists the maps
downloaded on the phone with their sizes: a tap brings one, marked on its way, then on the watch. A track or a bookmark
list opened on the phone goes over with the list's "Send to watch" (Bookmark lists).

Rules (the owner's decision B3, changed 2026-12-20: nothing automatic; 2027-01-01: but with the phone's switch):
- The phone publishes its route and navigation only after the send, until the route is closed on the phone: its
  planning, other points, the navigation, reroutes and a lost route keep the send; the next route needs a new one.
  Unsent, the phone tells the watch there is nothing (also clearing what a killed session left). The send's time
  names it (`navigationId`); a route an older phone app publishes without it counts as nothing on the watch.
- Any built route on foot or by bicycle can be sent, also one that starts elsewhere than at the user. While none is
  built, or it is built again, the button is off: a tap is never without an answer (`WatchDataSource.hasRoute` on the
  iPhone, `isBuilt` on Android).
- With "Show on watch" the start of a navigation is a send too, each start a new one, also of a route sent by hand
  before. Planning sends nothing, and a reroute, edited points or the same state again are no start. Following a track
  is a navigation. Turned on during a navigation it sends that one at once; turned off, what is shown stays till its
  end. Such a send ends with its navigation, and its state says who made it (`KEY_AUTOMATIC`, `isAutomatic`): an older
  watch app asks about it as about any send, an older phone app never makes one. "Send to watch" is the same with and
  without the switch.
- The switch is there with a watch app that is new enough: on Android by the capability `organic_maps_watch_app` of a
  paired watch, also out of reach now, on the iPhone by `isWatchAppInstalled`. Variants without the link have none.
- The watch takes a send of the switch without a question. Idle on the map, it shows it; with a screen over the map, it
  is there when the user is back on the map. With an outing of its own, a planned route, a direction or points being
  put nothing changes: the phone's route is in the menu only, with an outing or a planned route of the watch once that
  has ended (their menus have Stop instead). Hidden on the watch, the navigation stays hidden; the next one comes again.
- On Wear OS the phone opens the map at such a start (`WatchApp.openMap`, a link `om-watch://<application id>/map`
  that carries nothing else), by an urgent broadcast to the watch's companion app: a plain one waits for up to two
  minutes while that app sleeps. It makes no second map and ends nothing: an outing goes on, an open menu stays open.
  Over the watch face or another app our map comes up; a dark screen lights up with it.
- Shown on the watch, it stays so until the send ends, the user hides it or something replaces it (a direction). While
  the phone plans it again it has no line: nothing is drawn, and it is back with the line, guided if the phone started
  meanwhile. A route lost on the way leaves the panel and the icon as they are; going on with the watch waits for its
  line.
- A route the user sent arrives once (a drop of the phone's state or a relaunch is not a new send; PhoneRouteMemory and
  `WatchPhoneRouteSeen`), and only with the app in front: one sent while the app is behind arrives as it comes up.
  The watch idle on the map shows it at once. Guiding its own route, recording a workout (also a free one) or with a
  screen over the map, the watch asks with a tap on the wrist: "Route from phone", Accept or Later. Accept ends the
  watch's own as its Stop does (the summary saved and shown), then shows the phone's; Later keeps it in the menu.
- A send, of the user or of the switch, waits while the watch asks about the workout a killed app left or counts down to
  one of its own, and is taken in after that by the same rules: shown, asked about, or in the menu only. It counts as
  new until then, also over one more kill (`holdsPhoneRoute`). On watchOS it waits for every other question over the map
  and for the summary too, and they wait for its own: the system's alert closes the sheet under it unanswered.
- A launch before the phone's state is read does not count as the phone ending its route (watchOS, `phoneRouteInView`):
  the send taken in or hidden before a kill stays so.
- A sent route is the phone's state only while the phone says so: it writes the time on it with every change and at
  least every 10 min (`KEY_SEEN_AT`, `seenAt`; the send's own time from an older phone), and its packets count too.
  Silent for an hour (the app killed or replaced, the phone dead or its app asleep), the route is not shown by
  itself, only the menu's row; one already on the map stays there. After 12 h it is gone. A phone app that starts
  again clears what it left at once.
- Followed from the watch, or gone on with when the phone is lost, it goes on from the user's point on it, started at
  once. More than 60 m from that point the way there is an [approach](#approach-to-the-start), by the same rules as to
  a track (the green dashes, joined anywhere, "Approach in the workout"): a route the phone did not navigate is taken
  whole, to its start, whatever point of it is the nearest; one under way goes on from its point nearest to the user
  ahead of the phone's progress, on the first of the ways about as near (50 m), so that an out-and-back keeps its
  turn. Back to one under way the watch says "Off the route" instead of "To the start", and no "Route start": that was
  long ago. The progress is the phone's last word, kept also when the phone is lost (`PhoneRoute.metersLeft` on Wear
  OS). Without the maps or a way the line goes straight (`GetHandOverLine`).
- Before the start the cross hides the route on the watch. Stop, while the phone navigates, asks "Hide on watch" or
  "Stop on phone"; the stop names the
  send, so the phone ends only that navigation, and tells nothing when the phone has ended it already. A route the
  user hid or put off is not shown again by itself until the phone ends it, also after a relaunch of the watch app.
- Apple Watch tells the iPhone what the user hides ("Hide on watch", the cross, a stop the iPhone did not hear) and what
  the watch goes on with by itself (`hideNavigation`, `navigation.hide`, with the send's name): the iPhone navigates on.
  Out of reach, it hears it later; an older iPhone app ignores it. "Later" and a send of the switch that finds the watch
  busy are not told: the route is only put off.
- While the iPhone navigates what was sent, by the switch or by hand, it has a Live Activity (iOS 18 and watchOS 11;
  before them all is as without it): an iPhone app cannot open its watch app, and the watch brings the iPhone's Live
  Activity to its Smart Stack by itself. `WatchNavigationActivityRule` drives it by the state of `WatchService`. It
  starts with the navigation, as the app is in front then, and ends at once with it, with the send and when the watch
  hides it. What a killed run left is ended as the app starts. Dismissed by the user, or refused by the system (switched
  off in the settings: a line in the log), it is not back in that navigation.
- It shows what the watch's panel does, from the same details (`WatchNavigationTile`): the turn's sign (`TurnGlyph`, one
  drawing for the watch and the iPhone's extension, never mirrored), the distance to it, what is left and the arrival;
  on the lock screen and in the expanded Dynamic Island the street too. Before the first position, off the route and
  while it is planned again the iPhone tells no turn: the finish's flag with what is left as the large number. Never the
  destination's name: others see the lock screen.
- It is updated with the positions and the heartbeat, with no timer of its own, when a shown text changes: at once for
  another turn, else every 5 s at most. Unchanged, it is renewed every 30 s. After 45 s of silence it is stale: a dash
  for the distance, the rest dimmed. iOS 27.3 marks it only two minutes after the last update, whatever the date.
- Once for each turn it alerts, which taps the wrist and brings the tile up: at the moment of the turn's own notice
  (Turn notices; `WatchTurnNotice` mirrors the core's constants), only with the iPhone's app behind and ours not in
  front on the watch. A turn whose moment passes otherwise is not told later; an approaching one and the finish are not told.
  The words are those of the voice (`GetTtsText`).
- On the iPhone a touch on it opens the app at the map, from any of its screens, by `WatchProtocol.navigationLink`; the
  activity without a link only brings the app up as it was left.
- A touch on the iPhone's Live Activity in the Smart Stack opens our app on the watch with the same link (watchOS 11.1;
  `WKSupportsLiveActivityLaunchAttributeTypes` names that one only, not the track recording's) and shows the phone's
  route, also one put off before, as the touch is the user's own wish. With an outing of the watch's own, a planned
  route, a direction or points being put the app comes up as it is.
- While the phone navigates the map follows the position, whether its route came so or was shown whole before the
  start.
- On Wear OS the watch stays with the map while the phone guides what it shows, as in an outing of its own: after the
  wrist was down it is back at the map, not at the watch face (without it the face comes after about a minute), and
  from the face its icon leads back. An Ongoing Activity from Wear OS 5 on, with no service and no location of its own;
  before, the icon only. It is there while the phone guides and the watch has no outing of its own, never beside that
  one's. Hidden, stopped, taken over by the watch or ended on the phone, it goes at once, also with the app behind the
  face or not running: the system starts `PhoneStateService` for the phone's state alone. It lasts an hour from the
  phone's last word (`SEND_CURRENT_MS`), each word of it (at least every 10 min) makes it last again, so a phone that
  is switched off ends it. It tells no turn: behind the face the phone's guidance is not listened to. The access to
  notifications is asked as for an outing, once; refused, the face comes back.
- With the wrist down the screen tells the time only, so on Wear OS the phone is asked for no guidance then, and its
  silence is not a lost phone. Raised, the panel has a dash until the phone's next word, never an old distance.
- The phone's route goes when the phone closes it; a route of the watch's own is drawn instead, the phone's back
  when it ends. The line is simplified to 1 m (MWMWatchDataSource). A turn is close as the watch's own (60 m on
  foot, 150 m by bicycle). The phone's guidance is old after 5 s without news.
- Only routes on foot and by bicycle reach the watch (C10, the owner, 2026-12-20). The phones offer the send only
  for them, and a sent route whose way of travel is changed on the phone to another ends the send, as closing it
  does: neither that route nor its guidance goes out, and the next route needs a new send (`WearBridge.publishRoute`,
  `WatchService.updateRoute`). From walking to cycling the send stays: the iPhone closes the route for that change, but
  its points are still there. A route by car, public transport or the ruler that an older phone app still sends counts
  as nothing sent on the watch (`PhoneRoute.type`,
  `PhoneLink.apply`). The rule is the core's, for both watches (`wearable::phone_route::GetWatchVehicle`); the phones,
  which do not link the core, keep a one-line mirror pinned by a test to the same numbers (`WearRouter.isForWatch`,
  `WatchRouterType.isForWatch`). The phone's ruler is not sent, by the owner's decision. A map from the phone replaces the watch's; its world maps and terrain come from the servers.

Core: `phone_route.*` (`GetWatchVehicle`, `GetHandOverLine`); the phone's routing (`RoutingManager`), the watch's
`wearable::UserLayer` route line.

watchOS: `PhoneLink.swift` (routeState, details, listMaps, sendMaps, stopNavigation, tellHidden),
`OrganicMapsWatchApp.swift` (`showPhoneRoute`, `followPhoneRoute`, `phoneRouteChanged`, `acceptPhoneRoute`,
`automaticPhoneRouteArrived`, `hidePhoneRoute`, `openPhoneRoute`),
`StopPhoneButton`, the question in `RootScreen`, `PhoneMapsScreen`; the iPhone's `WatchService.swift` (`sendRoute`,
`WatchNavigationSwitch`), its Live Activity (`WatchNavigationActivity.swift`, the extension's
`WatchNavigationLiveActivity*.swift`), the route preview's watch button (`NavigationDashboardViewController`) and the settings' row
(`RootSettingsInteractor`).

Wear OS: `PhoneTask.kt` (the Ongoing Activity), `PhoneStateService.kt`, `PhoneRoute.kt` (`isDimmed`,
`automaticArrival`), `MapActivity`'s link and `res/values/wear.xml` (the capability),
`PhoneRouteMemory.kt`, `ui/PhoneRouteBars.kt` (the stop question, the arrival
question), `maps/PhoneMaps.kt`, `PhoneMapsScreen`; the protocol's `WearRoute`, `KEY_NAVIGATION_ID` and
`PATH_STOP_NAVIGATION`, the details' `turn` and meters, `WearMaps` with `WearMapsCodec`. On the phone the SDK's
`RoutingController.RouteListener`, `WearBridge` (the send and its gating), the app's `WatchRoute`, the route
preview's watch button (`RoutingBottomMenuController`), the settings' row (`SettingsPrefsFragment`) and `WatchApp` (is
the watch app there, open its map), `WatchMapsSource`, `WatchMaps` and `WatchRequestService` in `sdk/wear/gms`.

Tests: `phone_route_tests.cpp` (the line taken over: on it, far from it, an out-and-back),
`RouteBuilder_PhoneRouteApproachRealMap`, `NavigatorPlannedTest` (`thePhonesRouteIsTakenOverWithItsApproach`),
`PhoneTaskTest.kt`, `PhoneRouteStateTest.kt`, `PhoneRouteOrderTest.kt` (a send after a kill of the watch app),
`PhoneRouteTest.kt`, `PhoneRouteMemoryTest.kt`,
`PhoneListsCodecTest.kt`, `WatchRouteTest.kt`,
`WearNavigationDataMapCodecTest.kt`, `WearNavigationDetailsDataMapCodecTest.kt`, `WearBridgeTest.kt` (no send,
nothing; a send, published until the route closes; the switch's sends), `WatchAppTest.kt`,
`GmsWearNavigationPublisherRobolectricTest.kt`, `WatchRequestServiceTest.kt`. On the iPhone `WatchNavigationSwitchTests`
(the switch's sends, the state's mark), `WatchNavigationActivityTests.swift` (when the Live Activity is there, what goes
out to it, one alert for a turn, its texts). No Swift tests of the watch (no watch test target).

Regression checks: plan a route on the paired phone and start it without sending: nothing on the watch, no menu
entry. Send it from the route preview: the watch idle on the map shows it; start the navigation on the phone and move
it: the turn's sign and what is left come on the watch. Send while the watch records a walk: the question; Later
keeps the walk and the menu entry; Accept ends the walk with its summary and shows the phone's route. Hide it, kill
and reopen the watch app: still hidden. The cross while the phone navigates: Stop on phone ends it there. The green
button follows it on the watch. Remove a map on the watch, then Maps > From phone: it comes and is checked.
On Wear OS, guided by the phone, lower the wrist for two minutes: the map is there again; go to the face: our icon, a
touch leads to the map; end it on the phone: the icon goes.
Turn "Show on watch" on and start a walk on the phone: on the watch at once, without a question, on Wear OS also from
the face. Plan only, or start by car: nothing. Start it while the watch records a walk: the walk goes on, and after it
the menu has the route. Hide it on the watch and let the phone reroute: still hidden. Send a walk by hand and change it
to cycling on the phone: gone for a moment, then there again.
Plan a walk from another place than yours and send it: "Sent", and the watch shows it. Start it on the phone, "OK" to
planning it from your location: the watch has the new line without another send.
Send a walk that begins 400 m from you and tap the green button: the green dashes along the streets to its start, "To
the start", the whole walk after them. Let the phone navigate, go 85 m off its line and go on with the watch: the dashes
lead back to the line beside you, no "Route start" there.
Record a walk, kill the watch app, send a route from the phone and open the watch app: "Continue" first. After Continue
the phone's route is asked about, after Delete it is on the map; with "Show on watch" there is no question, after
Continue it is in the menu.
Go towards the start of a sent walk with "Approach in the workout" on, kill the watch app before it and tap Continue:
the dashes to the start again, the way and the time go on. The same by the roads from a marked start. Killed after the
start: along the route, no way back.
Follow a sent route on the Apple Watch, kill the watch app and tap Continue: the same send is not asked about again.
Start a sent walk on the iPhone and lock it: the tile on the lock screen and, with a real watch, in the Smart Stack; one
tap before each turn; a touch opens our map. "Hide on watch", then end it on the iPhone: gone each time. By car: none.

History: W5.2.

## Workout route

What the user sees: with Health allowed every workout (a navigation or a recording) is saved there with its way, so
Fitness, Health and the apps reading Health (Strava) show it on a map; the distance done is counted
along the same positions.

Without the access, on the Apple Watch:
- No session of HealthKit is begun: it would measure for nothing and end the workout of another app. The background
  location alone keeps the app running, and navigation, the recording, pauses, laps, the summary and "Continue" are the
  same; no heart rate, steps and calories ("–").
- Allowed in the middle of an outing, the session begins there and then, the workout from the outing's start.
- In the background the system plays only the three taps of a navigation then: left and right stay themselves, every
  other tap becomes the maneuver's. With the app on the screen all are as asked for. Whether they reach the wrist with
  the screen off only a real watch tells ([the check](wearables_research/navigation_without_health.md)).
- Health is asked only for what is shown: heart rate, steps, calories and the age for the zones; the distance too, or
  the workout would be saved without its length.

Rules:
- A position is kept when its accuracy is 30 m or better (our choice: less accurate ones add their
  jitter to the distance and zigzags to the way; Apple's workout route sample keeps up to 50 m), when it
  is later than the last kept one, and when it is not a jump faster than the way of travel allows: on foot
  12 m/s, by bike 30 m/s (our choice: above a sprinter, a descent). Positions
  closer than 1 s count as 1 s apart.
- A jump that 3 positions in a row confirm (each reachable from the one before) is where the user is:
  the way goes on from there, the jump not counted (a wrong first fix, a long tunnel).
- The distance is along the kept positions; the route saved has the same positions.
- Several positions that waited together (PWR-19) all go to the recording, by their own times: the newest the usual
  way, the earlier ones before it and for the way only. The guidance, the taps, the arrow, the zoom and the rest know
  the newest alone, and the screen is updated once. On the Apple Watch one of an invalid accuracy is dropped alone.
  Earlier ones from before the start, a relaunch or the end of the last pause are not taken; of a batch that comes on a
  rest, or ends it, nothing is recorded, as of a single position.
- A pause the GPS's silence began is journaled when told, and withdrawn, with no tap, by a position from before the
  silence was long enough for it: that one only waited. So the way of a batch is whole also when batches come further
  apart than the silence allows (15 s on foot, 10 s by bicycle); the pause shows, with its tap, until the batch comes.
- The journal of an outing counts the batches and their positions (`activity_journal::Batch`), no coordinates in it; it
  goes with the summary saved, so on Wear OS the end of the outing also writes them to logcat (`OMWearCore`).
- The workout's activity: on foot walking, by bike cycling; outdoor.
- The route is saved only when Health allows sharing workout routes (asked with the workouts, after the
  app's note); without it the workout is still kept by the app.
- With an approach to the route's start, the workout is measured from the route's start unless the user
  takes the approach in (see [Approach to the start](#approach-to-the-start)).

Core: `libs/wearable/workout_route.*`: `WorkoutRouteFilter::Add`, `GetDistanceMeters`,
`GetLastAddedMeters`; `WorkoutSession::OnFix` (`isEarlier`).

watchOS: `WorkoutRules.swift` (when a session begins, which tap is played; `WorkoutRulesTests.swift`);
`MWMWatchWorkoutRoute` (`MWMWatchRouter.h`); `Navigator.update` (the distance, the positions passed on),
`WorkoutSession` (`HKWorkoutRouteBuilder.insertRouteData`, `finishRoute(with:)` after `finishWorkout`,
`HKSeriesType.workoutRoute()` in the shared types).

Wear OS: the same filter through JNI (`WayDone`); saved to Health Connect by the phone when the user turns it on in
the watch's settings (`HealthLink`, `WearWorkout`; on the phone `sdk/wear/gms`: `WatchWorkoutService`,
`HealthRecords`). Walking and biking. Tests:
`WearWorkoutDataMapCodecTest`, `HealthRecordsTest`, `WorkoutClockTest`.

No drives and no public transport (the owner's decisions B6 and C10, 2026-12-20): the watches route and record on
foot and by bicycle only. The ways of travel are kept by their codes, 0 on foot, 1 by bicycle, 4 the ruler
(2 was the car, 3 public transport), so the settings, a followed route and a journal keep their meaning:
`WatchRouteType(kept:)`, `RouteType.of`. What an older version saved:
- The history: a drive or a ride on public transport still opens, of no kind (`WorkoutSummary.type` nil or null):
  the history's icon, gray, "Workout" as its title, its speed (not a pace); its way is followed on foot.
- A drive killed on the way is not recovered (its journal's kind is gone); one on public transport is recovered as a
  walk, its followed route dropped (the watches follow neither).
- An Action button set to the car no longer starts anything; it is set again in the watch's settings.

Tests: `WorkoutHistoryTest.anOldDriveOrTransitOpensOfNoKind`, `WorkoutTest`, `RouteDataTest`.

Tests: `workout_route_tests.cpp`: `WorkoutRoute_SteadyWalk`, `WorkoutRoute_InaccurateAndLatePositions`,
`WorkoutRoute_OutlierDropped`, `WorkoutRoute_ConfirmedJump`, `WorkoutRoute_SpeedByWayOfTravel`,
`WorkoutRoute_Dropout`, `WorkoutRoute_SimulatedWalk` (1 km with drift and dropouts within 3%);
`workout_session_tests.cpp`: `WorkoutSession_BatchIsTheSameWay`, `WorkoutSession_BatchAfterSilentStop`,
`WorkoutSession_BatchFromBefore`, `WorkoutSession_BatchOnASlope`; `LocationBatchTest.kt`, `WorkoutBatchTest.kt`.

Regression checks: record a walk of about 140 m (`simctl location start`): the distance about 130–140 m;
with Health allowed, the workout in the Fitness app of the paired iPhone with its route on the map.

History: step 1 of the plan.

## Long lines

What the user sees: in the menus, the settings, the search, the route's screens and the lists a row's title and value,
and the title of a screen or a question, stand in one line. One that does not fit runs along, still for 2 s at its
start, once round to its start again, and stays there with its end faded.

Rules:
- One running line, not two lines: the owner's choice of 2026-12-25, the same on both watches.
- One round, the owner's choice of 2026-12-30: a line running on and on cost 3 s of the processor a minute on the Apple
  Watch and 6 on Wear OS. It runs again when it is back in view, with other words, and once the screen is bright again.
  Numbers are no other words: a distance or a percent counting on does not run its line each second.
- Wrapped are only sentences: a hint under a row (`RowHint` on Wear OS), a note in a list, the notes before the
  permissions, the notices beside the [side panel](#the-side-panel), the row of the version; and what is read whole on a
  place's page, in two lines: its coordinates and whether it is open (`WrappingText`).
- On a place's card over the map the title is one running line too, the coordinates of an unnamed point included: in two
  lines they made the card too high (the owner's choice of 2026-12-25). So is the line under it, the height and the
  distance, in its full size.
- A found place's distance and "Closed" have a line of their own that does not run.
- On Wear OS a running line fades out over 6 dp at its ends, and at the rim of a round screen where the rim comes first,
  rather than being cut there. A line that fits is not faded.
- On Wear OS the icons of a list have one width, and its captions begin on one line (`IconSlot` in `ListRows.kt`).
- The flag, the bin and the heart have one color by what they tell on every screen, as on watchOS: the flag that leads
  to a place is of the action, the flag of the finish is of the text (green among the places ahead, and warm in the side panel's line), a removal is red, a saved place's heart is filled and red, the outline
  is of the text. On Wear OS they are named in `LocalPalette.kt`.

Wear OS: `Marquee` in `ListRows.kt`, `MarqueeRun.kt`, `MarqueeFade.kt`; `FittingMarquee` for tiles and half-width
buttons: smaller first, then running. Tests: `MarqueeRunTest`, `MarqueeFadeTest`.

watchOS: `Marquee`, `MarqueeRun` (`Marquee.swift`), `ScreenTitle.swift`.

## Languages from right to left

What the user sees: in Arabic, Hebrew and Persian the menus, the lists, the settings, the dialogs and the pages begin
at the right, with their icons there and the switches at the left. The map and what lies over it stand where they do
in every language.

Rules:
- Not turned: the map, its buttons, the side panel and the small one, the ring of scale, the compass, the turns, play.
  Turned: the signs of "onward" and "back". The words of a card or a notice over the map are in the language's
  direction.
- The charts are not turned on Wear OS; the system's on the Apple Watch run from the right with their axis.
- On Wear OS the place's dial and the round button of a card over the map are at their places too; on the Apple Watch,
  without a panel, they are at the left.
- A line is read by its own first letter: a Latin name in an Arabic list begins with its first letter and runs to the
  left, an Arabic one begins at the right and runs to the right. Coordinates are read from the left. On the Apple Watch
  so is a line that does not fit, one that fits is the system's.
- The sign stays at its number, "-48" and not "48-": of a height, of the other ways ("+4"), of an arrival on the next
  day ("+1").
- On Wear OS the way back is a swipe to the right and the bin of a row is under a swipe to the left in every language:
  so the system and its library have them, and they do not meet.

Core: `KeepSign` (`side_panel.hpp`). Tests: `SidePanel_KeepSign`.

Wear OS: `supportsRtl` in the manifest, `Directions.kt`; a sign that turns has `autoMirrored`. Tests:
`DirectionsTest`.

watchOS: `layoutDirection` in `MapScreen.swift`, `MapCard.swift`; `MarqueeRun.direction` (`Marquee.swift`).

## Units

The units are the short ones of `data/strings/strings.txt`, the same on both watches: `m`, `km`, `ft`, `mi`,
`kilometers_per_hour`, `miles_per_hour`. Distances and heights are the core's texts (`platform::Distance`). Not the
system's formatter: it writes "km/hour" in English, and "мл", a milliliter, for a mile in Ukrainian.

watchOS: `Measurement.speedUnit`, `paceUnit`, `speed`, `altitude` (`NavigationTiles.swift`). Wear OS: `WorkoutTexts`,
`PlaceTexts`.

## The map's icons in lists

What the user sees: the categories of the search and the places ahead on the route have the map's own icons: the same
glyph in the same circle, in Neon Blue and Roadster a dark circle with a colored rim, as on the map shown.

Rules:
- On a colored plate of a notice is the glyph alone, in the color of its text: the plate is the circle.
- On the dimmed screen of Wear OS it is the rim and the glyph in a light color, without a filled circle.
- The finish, the stops and the user's marks are not places of the map and keep their signs.
- The icons are not read out, the name in the row is.

Core: `libs/wearable/list_icons.*` (`GetListIcon`, `GetIconColors`): which icon a kind or a category has and the colors
of the groups, those of `data/styles/map_icons/colors.csv`. The glyphs, white, are in `data/symbols_watch/lists`, made of
the same drawings as the map's.

watchOS: `MapIconView.swift` (`MapIconView`, `MapGlyphView`), `MWMWatchMapIcon`. Wear OS: `MapIconView.kt`, `MapIcon.kt`.

Tests: `list_icons_tests.cpp` (the icons and the colors are the map's), `WatchBridge_MapIcons`, `MapLabels_PlaceIcons`,
`OverlayPlacer_IconBadge`.

## Language of a query

What the user sees: a word typed or dictated in another script than the interface's is understood in its language:
"Кафе" with the interface in English finds the cafes around, "Филлах" the town of Villach. A word in the interface's
script is searched in the interface's language and in English, as before.

How it works: the search knows the words of the categories and the names in two languages, the app's and the query's.
The phone passes its keyboard's language as the query's; the watches' systems do not tell it, so both passed the app's
and a word of another language was matched with names alike all over the World map. Now the script of the first letter
that is not of the app's language tells it: of the script's languages the first with such a category, the most spoken
one first, else the most spoken one (Russian for Cyrillic). A Latin word is never guessed: "Lahti" and "Cuenca" are
towns, and a bay and a basin in Finnish and in Spanish.

Not covered: a name in a less spoken language of the script ("Відень" with the interface in English), a word of another
language in the same script ("Eau" with the interface in English).

Core: `wearable::GetInputLocale`, called by `PlaceSearch::Search` for the queries that are not of the category list.
Tests: `PlaceSearch_InputLocale`, `PlaceSearch_TypedInAnotherScript`.

## A category's name typed

What the user sees: a query that is exactly the name of a category of the list ("Wasser", "shelter") gives what a tap on
that category gives: the places of the category, the nearest first, without the bus stops' covers for "Shelter". Before,
"Wasser" gave the town of Wasserburg 224 km away first.

Rules:
- The name as in the list, in the interface's language or the one of the query's script (see
  [Language of a query](#language-of-a-query)); the case and the spaces around do not matter.
- The other words of a category ("Food", "bike", "Velo") and a longer query ("Wasserburg") are searched as usual: some of
  the words belong to two categories, or are names of places.

How it works: the category is told by the name the list shows (`strings.txt`) or by the first of its names in
`data/categories.txt`; in Korean the name of the shopping is also a word for the groceries there, and only they were
listed. How it is searched then: [Categories in every language](#categories-in-every-language).

Core: `PlaceSearch::Search`. Test: `PlaceSearch_TypedCategoryName`.

## Categories in every language

What the user sees: a tap on a category of the list finds the same places in every language of the watches. Before,
"Vatn" in Icelandic and "廁所" in Traditional Chinese found nothing: 220 of the 1425 pairs of a language and a category
on the test map.

How it works: the search knows a category by its words in `data/categories.txt`, and 8 of the watches' languages have
none there, others miss some. So the category named by the list is searched by its English word and in English only,
which the search always knows; the list and the found places stay in the interface's language. In English only, as the
word may be of another category in the interface's language: a "bank" is a bench in Swedish and in Turkish.

The language is passed to the search as a whole tag ("zh-Hant-TW"), as on the phone: its script or region tells the
Traditional Chinese from the Simplified one, whose words were searched for both. On Wear OS the names of the maps to
download follow it too.

Not covered: in the languages without names in `data/categories.txt` the other words of a category are not known, only
the name of the list.

Core: `PlaceSearch::Search`. Tests: `PlaceSearch_CategoriesInAllLanguages`, `PlaceSearch_ChineseScript`.

## Reduced motion

What the user sees: with the system's "Reduce animations" (Wear OS) or "Reduce Motion" (watchOS) nothing of the app moves
by itself. The setting is followed at once, without a restart.

| What moves | Wear OS, with the setting | watchOS, with the setting |
| --- | --- | --- |
| Running lines | one still line, cut with an ellipsis | the same; the screen's title gets smaller first |
| The name on a place's page | in as many lines as it takes, to be read whole | the same |
| Rings of waiting | an hourglass: the system's ring stands still as an empty track | the system's own |
| The ring of the position button, before the first position | still, of dashes | the same |
| The map's flights: the zoom, back to the position, to a place, the tilt, the turn by the position button | at once | at once |
| The position, and the map's turns along the way | glide on: it is the user who moves | glide on |
| The place's dial, the zoom button | open and fold at once | fade in their places in 0.15 s |
| The card over the map, as another thing or step takes it | its words and button change at once | the same |
| The card over the map, as it comes and goes | at once | at once |
| The countdown | the number and the ring change each second | the numbers fade without the growth, the ring shortens |
| The ring of a long tap | whole at once | fills: it tells how long to hold |
| The details of a place, the found round trips, the first page of the metrics | the system's own: at once | at once |
| Pages, lists, dialogs | the system's own: at once, the rows do not shrink toward the rim | the system's own: they fade |

Rules:
- The systems' own lists wrap a long title in both settings; ours do not, not to grow (see [Long lines](#long-lines)).
- Under the dimmed screen the running lines stand still too, on Wear OS the rings of waiting as well: they were drawn on
  under it, 60 frames a second.

Wear OS: `LocalMovesOn` and `Waiting` (`Motion.kt`), provided by `WearApp`; `Modifier.marquee`; `Flights`
(`MapCamera.kt`), `MapModel.fliesCamera`. The system's setting also sets all durations of Compose to zero, but neither
our running lines nor the map's own steps heed it. Tests: `MapCameraTest`.

watchOS: `Marquee.stillLines`, `withMotion` (`Marquee.swift`), `MapModel.fliesCamera`, `flightStart`; `SpeedDial`,
`StartCountdownScreen`, `ScreenTitle`.

## Touch targets

What the user sees: nothing; what is drawn small is pressed around it too, 44 points on watchOS, 48 dp on Wear OS.

Rules:
- Only the target is larger, never what is drawn. Between two buttons each takes half of the gap.
- watchOS: `.buttonStyle(.touchTarget(...))` (`TouchTarget.swift`) with the margins there is room for: the
  search and the cross over the map, the cards. The margins are a part of the button: of a
  `contentShape` past its frame only some 10 points are pressed (measured on 40 mm).
- Narrower than 44 points for want of room: the eye of a list (39 wide), the title and the rows of "Ahead" (28 and 39
  high), the system's bars of buttons (30: they cut the margins).
- A miss over the map was a tap on the map, which drops a pin.
- Wear OS: `TouchTargets.kt`, the rules are in [What to do with a place](#what-to-do-with-a-place).

## Screen reader

What the user hears: VoiceOver and TalkBack say the same words on both watches, from the strings of the screens.

| What | What is said |
| --- | --- |
| A button with an icon only | what it does: "Menu", "Zoom", "Close"; the cross of a route being planned "Cancel", of the phone's "Hide on watch" |
| A choice of icons (walking, cycling, ruler) | its name and that it is selected |
| A button of the round trip's row | its row's name and value: "Surface, more trails" |
| A field of an outing or of a summary | its title, value and unit as one: "Heart rate, 95 beats per minute" |
| A sign before a number | the word for it: "4.2 km, Ascent 202 m" for "4.2 km • ↗ 202 m" |
| The arrow of a turn | the voice's words: "Turn left." |
| A row of laps, zones or splits | one text, with the units of its header |
| A chart | its name, its least and its most with their units: "Elevation, Minimum 526 m, Maximum 610 m"; the average heart rate too |
| A download | "Downloading… 38 %"; in the list of maps the name, the share and "Cancel" |
| The map | "Map", with the way to the direction's point; its actions: zoom in, zoom out, pick a point |

Rules:
- A number is told with what it is and its unit, unless the unit says it: "1.2 km, 14 min".
- What only decorates is hidden: the chevrons, the icons beside their words.
- Nothing of it is seen: the screens are the same with and without it.
- On watchOS the marks of a chart are hidden: the system tells each by the names of the axes in the code, in English.
- On watchOS an element is framed as it is seen (`told`): a running line is wider than the screen, and took the frame of
  its button out of it.

Wear OS: `Spoken.kt` (`told`, `said`, `signsInWords`, `chartInWords`), `View.addSpokenActions` (`MapScreen.kt`). Tests: `SpokenTest`.

watchOS: `Spoken.swift` (`told`, `signsInWords`, `Spoken.chart`, `SpokenMap`), `WatchTurn.words` (`TurnGlyph.swift`).

## GPS simulator

What it is: a development tool, not part of the app: fixes along a route or a line every 20 m (the
saving GPS) at the route's speed, with seeded drifting noise (a sine of 80–140 m period), dropouts and
detours to the side, to test guidance over whole routes.

Core: `libs/wearable/wearable_tests/gps_simulator.*` (`Simulate`, `GpsSimulation`, `Detour`).

Tests: `guidance_simulation_tests.cpp`; the real map walk with `OMIM_ROUTE_MAP=<path to an .mwm>`.

On the watch simulator, the same drift through `wearable_gps_simulator` (built with the tests): it prints
the waypoints for `simctl`, e.g. in zsh

```
P=$(build/wearable_gps_simulator --noise 15 --seed 3 --step 5 46.62150,14.28780 46.62148,14.28840)
xcrun simctl location <device> start --speed=1.4 --interval=1 ${=P}
```

(`--detour FROM,LENGTH,OFFSET` adds a detour; dropouts do not apply: simctl moves between the points).

On the Wear OS emulators, `android/wear/scripts/simulate_walk.sh` walks the same points through the test GPS
provider, with the app opened on the platform's GPS (debug builds, `--ez platformGps true`):

```
P=$(build/wearable_gps_simulator --noise 15 --seed 3 --step 20 42.5063,1.5218 42.5068,1.5250)
android/wear/scripts/simulate_walk.sh emulator-5556 1.4 ${=P}
```

The emulators' own `geo fix` gives every position a course of 0 and `geo nmea` gives none; the test provider's
positions come without a course, so the app takes it from the last positions.

History: ceba0be.
