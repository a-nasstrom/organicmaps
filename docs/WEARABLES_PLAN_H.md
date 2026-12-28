# Wearables: stage H, a new look for the outing

The owner's brief of 2026-12-22, written down so nothing of it is lost. It is the next stage after the fixes of the
full run are merged into `wearables` (the owner's order: H, then the way between GPS fixes (I), then the rest).
It is not yet a plan by waves and lanes: that is written before any coder starts, as for section C
([WEARABLES_PLAN_C.md](WEARABLES_PLAN_C.md)), from this brief and the study
[wearables_research/neon_side.md](wearables_research/neon_side.md) with its screenshots
(`wearables_research/screens/popka_neon_blue.png`, `popka_roadster.png`, `popka_side.png`).

The aim: restyle the screens of an outing so that they look good and read at a glance. The app is for walking and
cycling off the roads; what a car navigator shows is mostly noise here.

## 1. The side panel instead of the banner

- **No large turn banner, no street names.** On forest paths and tracks the name of the way to turn into means
  nothing and takes too much of the screen. A turn is a symbol with a colour. The voice prompts stay.
- **What lies ahead** (drinking water and the like) stays as small icons, as now, not as a banner.
- **A panel on the left** holds what the banner and the bars show today, in a minimal form: the next turn's symbol
  and distance, and the few numbers of the outing. The position is shifted into the map on the right (the "Side"
  layout of the study). Since the panel is roomier than the banner it may hold a little more, but it must stay
  light: easy to take in, useful and informative, never crowded.
- **Progress along the route:** on round watches it is the arc at the bottom today. With the panel it could be a
  straight line that fills, at the panel's edge or on the right. To be designed.
- **The menu button:** with the panel there is no obvious place for it. The whole side panel may serve as the
  button (a tap on it opens the menu), or a zone of it. To be designed.

## 2. The workout's controls as small cards

Today a tap on the outing's bar opens a large Pause, then all the metrics, and Stop is far below: stopping takes
too many moves.

- Small square or rectangular cards, like the metric tiles (time, distance, arrival, speed): **Pause**, **Stop**,
  and more beside them, all reachable at once.
- **Add a mark:** one press drops a small marker (a pin or a dot) at the current position: "I was here", or
  "something happened here". Also assignable to a hardware button as a quick action.
- **Back to the start:** among the same cards. On a free outing it builds or reuses the way back; when marks were
  dropped, it can lead back to the last one.
- The point of it all: quick dealings with the app while moving — a mark, a pause, the way back — in one or two
  presses.

## 3. The map while guided

- **Looking at the map or planning a route:** from above, the dot with its small arrow, as now: best for reading
  the map.
- **Once an outing runs** (a free recording or a route): the view changes as in Google Maps — closer, and tilted
  if the renderer can do it.
- **A simpler map while guided:** not every mark the map draws, only what the way needs: the route, the path or
  street being followed, and the key places along it. This also saves rendering. For hiking the touristic features
  may stay, but better as key points along the route than as the map's full clutter. To be thought through.
- Look in the references at how they draw the terrain, the titles and the navigation along streets.

## 4. Two views to try: Neon Blue and Roadster

- Offered in **Appearance** beside Light and Dark, as a test: the blue view and the red view of the screenshots.
- Later they may become the defaults: for instance red for the dark theme at night, blue for guiding by day, and
  another look for browsing the map. To be decided after trying them.
- From the study and stage H of [WEARABLES_PLAN.md](WEARABLES_PLAN.md): Neon Blue with the side panel, a green
  route over blue streets, the current way's name under the rider when known; Roadster with a dark map, red
  streets, a pale route with a red outline, the rider centred and facing up, no permanent panel. Switching views
  must keep guidance, progress and the recording. Round Wear OS watches first, then the Apple Watch.

## 5. A wheel for numbers

On the Apple Watch the round trip's length is set with − and + buttons. The Hevy app sets a weight with a native
control: the value changes by a swipe or scroll up and down. Use the platform's control of that kind where a number
is chosen (the round trip's length and the like), on watchOS and on Wear OS if it has one.

## 6. Walking and cycling look different

The panel and the pages differ by kind. A ride shows what a bicycle computer shows (speed, average speed, distance,
climb, time); cadence is not available now and may come later. A walk keeps its own set.

## Decided by the owner (2026-12-22)

1. **One layout.** The side panel replaces today's look (the turn banner and the bottom bar) everywhere, on both
   platforms; no setting to choose between the old and the new.
2. **What the panel holds:** surely the turn with its distance, and the heart rate. For the rest: look at the
   metrics on the owner's blue and red screenshots, then think which matter most to a hiker and, separately, to a
   rider. About two or three main metrics plus the turn's indicator and something like the climb. Try several
   variants and show which reads best; do not ask for a fixed list.
3. **Progress along the route:** a straight line at the panel's edge, the same on round and rectangular watches.
4. **The menu:** a tap on the panel opens it; no separate menu button.
   **Changed on 2026-12-23:** during an outing a tap on the panel opens the cards (Pause, Mark, Back, Stop), on
   both watches. While an outing runs one is inside the workout: the general menu is reached after it ends. The
   cards' screen ends with one row, Settings.
5. **Back to the start:** by default along the walked track, backwards. A setting in the navigation settings:
   back along the track, by the shortest route, or ask each time. Marks the user drops during the outing (a camp,
   "I was here") are different from the route's own points: a dropped mark is a small pin where the way changed,
   and the way back goes by them — "back" can mean back to the last mark (the camp) rather than to the start. Keep
   it simple to use: one press, then at most one choice.
6. **The simplified map while guided:** everything a hiker reads stays — the terrain and contour lines when the
   map has them on, water, shelters and toilets, the paths and their forks, the names of places and peaks, the
   trails' layers when they are on. What goes: the ordinary names of objects and the names of streets other than
   the one being followed (perhaps the nearest too; on paths there is usually only the trail's name). Draw what
   stays as on the screenshots: few things, each clearly.
   The badges of water, shelters and toilets: while the user is on the route only the next three along it; off the
   route (farther than 60 m), or without one, all of them, each found by a tap. The place the user selected stays.
7. **Always On / the wrist down:** nothing of this stage. Show only what the system itself provides there; the
   map is not shown. The Always On and the Smart Stack screens are a later task of their own (step 13).
8. **The tilt:** research first. The verifier finds out from the renderer's code whether a tilted map is possible
   and what it costs in frames and battery; the owner decides on the numbers. The closer zoom and the position
   shifted down are built either way.

## Still open before the plan is written

1. The panel's width on a round screen against a rectangular one, and its content on the smallest watch (from the
   variants of point 2).
2. Which cards the controls hold and in which order.
3. How the two views map to Light, Dark and the kinds of outing, after trying them.
4. The tilt (point 8).

The rules that hold for it as for everything: the same behaviour on both watches from one description, the
decisions about what shows in the core, labels that run rather than wrap, and a check on the smallest and the
largest watch of each platform.

## What the code says (studied 2026-12-23, read only, nothing measured)

1. **The watches do not use drape.** Both draw with `libs/cpu_render`: north-up tiles on the CPU, composed by
   CoreGraphics on watchOS (no Metal or GL for apps there) and by a hardware canvas on Wear OS. At most 15 composed
   frames a second while moving; labels are placed apart from the tiles, at most every 0.15 s.
2. **The tilt is not there and is dear.** It needs: the tile layer tilted by the compositor, labels and marks taken
   out of the frame's image (or they squash), perspective in the screen projections, taps and label placement, and
   more tiles. By the phones' geometry the map's area grows 2.3 times at 20° and 4 times at 30°; tiles in a guided
   frame from about 9 to 17 and 25, with a cache of 24 (12 on a hot Apple Watch). On watchOS all of it is CPU work
   each frame. No numbers from a real watch exist.
3. **The camera has only a vertical offset** (15 % of the height while guided). A side panel needs a horizontal one
   in the core, both bridges, both renderers and the taps. Small work.
4. **Labels are not in the tiles**, so a filter of label classes at placement costs no re-rendering. The list of
   what a hiker needs already exists for "what lies ahead" (`route_ahead.cpp`). Nothing hides labels today.
5. **Two more views are colour variants, not styles.** A style family's file holds one structure and a palette per
   variant; variants that differ only in colours pack together, about 1–2 KB each. The route's and the position's
   colours are constants in `user_layer.cpp` and in the platforms, not in the styles. The phones share
   `drules_outdoors.bin`, and every variant in a file is loaded at start (about 16 MB for today's four).
6. **Appearance repaints only the map** today; the rest of the interface is always dark, with colours scattered
   over 19 files on Wear OS and a few on watchOS.
7. **A mark and the way back exist without their buttons.** A mark is dropped only by a hardware button, with no
   visible notice, saved to My Places, never sent to the phone. Back to the start works by a dialog (same way or
   shortest), the platform reversing the track itself: gaps become straight lines, and the entry may cut in.
8. **On watchOS the banner, the bar, the pages and the controls are one file** of 2343 lines
   (`NavigationViews.swift`). It is split before anyone works on it.
9. **The two watches differ today:** vertical pages on watchOS against one list on Wear OS; a lap notice over a
   close turn; the chart without the route's heights; a mark dropped twice at one spot.

## The verifier's proposals (the owner decides)

1. **The tilt is built** (the owner, 2026-12-23), on its own branch, and corrected as it goes. The frame already
   keeps a margin beyond the screen for turning; a tilt at a close zoom shows more of the way ahead. The cheap way
   first: the compositor tilts the frame of tiles and route (20–25°), the far tiles may be coarser, and the labels,
   the marks and the position are drawn over it upright at their projected places. It starts on Wear OS, then the
   Apple Watch; frames and heat are measured on both before it joins the rest.
   From the references ([wearables_research/map_tilt.md](wearables_research/map_tilt.md)) we take the principle
   and the camera's numbers, written by ourselves; IceNav's code (GPL-3.0) is not copied. The tilt is one 3×3
   matrix over the ready frame: a perspective matrix on the canvas on Wear OS, `projectionEffect` on watchOS; a
   row-by-row warp of our own is the fallback. To start: 25° on foot and 30° by bicycle, the position at 75 % of
   the height, zoom 18 on foot and 17 by bicycle; the tiles' margin by the trapezoid, not the square. The first
   thing measured is how watchOS draws such a frame.
2. **The panel is the one of the screenshots** (`popka_neon_blue.png`, `popka_side.png`), not a column of equal
   rows. A near-black panel with a thin bright line at its edge; from the top:
   - the heart rate, small, in the narrow top of the circle;
   - the turn: a large arrow with a thick rounded stroke in the route's colour, its distance under it in bold;
   - **one large number**, the largest text of the screen, with its unit small under it in the secondary colour;
   - one accent line under it with its own symbol, in the warm accent colour.

   | | Large number | Accent line |
   |---|---|---|
   | Walk on a route | distance left | climb left (↑) |
   | Ride on a route | speed | distance left (flag) |
   | Walk, free | distance done | climb gained (↑) |
   | Ride, free | speed | distance done |

   The edge line is the progress: it fills from the bottom in the route's colour. Rounded, heavy digits as on the
   screenshots; nothing else in the panel. Variants to photograph are now only two: with the accent line and
   without it on the smallest watch.
3. **Labels on the map, as on the screenshots.** No text straight on the map while guided:
   - **a capsule** (a rounded pill in the view's light colour with dark text) for the name of the way or trail
     being followed, under the position, hidden when there is no name; the same capsule for the names of places
     and peaks (a peak with its height);
   - **a round badge** with a symbol for what a hiker needs: water, shelter, toilets, and the marks dropped;
   - contour heights stay as thin text along the line; everything else has no label.
   Capsules and badges take their colours from the view. **Roadster keeps the panel**: decision 1 says one layout;
   the two views are colours only.
4. **The cards**, a grid of two by two reachable by one tap or swipe: Pause (becomes Continue) · Mark · Back · Stop.
   Stop asks once, as now. Below them, only when on: Lap. The auto-pause status leaves the page.
5. **A mark** shows a short notice ("Mark 3") and a small pin on the map at once; the same spot twice is one mark on
   both watches. Sending marks to the phone is not in this stage (it belongs with the link's work, step W6).
6. **Back** is built by the core from the journal: the walked line reversed, with its gaps handled, by way of the
   dropped marks. One press; if marks exist, one choice: "to the last mark" or "to the start". The setting (track,
   shortest, ask) is in the navigation settings.
7. **The views:** Neon Blue and Roadster are two more entries of Appearance. A view is one palette from the core
   for the map's variant, the route, the position and the interface alike. How they map to day and night is decided
   after they are seen.

## The plan by waves and lanes

Roles as in section C: Fable plans and verifies, Opus 5.6 high codes and reviews, Opus 5.6 medium tests on devices.
A coder does one check on the smallest watch of what it changed; the full run is one session at the end. Coders
commit only `data/strings/strings.txt` for strings; the planner regenerates once after each merge. Branches
`wearables-h-<lane>` off `wearables`, merged into `wearables-integration-5`; into `wearables` on the owner's word.

| Wave | Lane | What | Its files |
|---|---|---|---|
| 0 | SPLIT | `NavigationViews.swift` into files by part (turn, bar, pages, ahead, controls, notices, wrist-down). A move only, no change of behaviour. | `iphone/Watch/WatchApp/Navigation*.swift` |
| 0 | LOOK | `libs/wearable/look.*`: one palette per view (interface, route, position), through both bridges; Wear OS reads its colours from it. watchOS after SPLIT is merged. | core `look.*`, `user_layer.cpp`, Wear `ui/*` colours, then watchOS colours |
| 1 | CAMERA | The horizontal offset in the core, bridges, renderers and taps; the guided view closer; the anchor comes from the panel's width. | `wearable_framework.*`, `MapCamera.kt`, `MapRenderer.kt`, `WearMap.cpp`, `MWMWatchMap.mm`, camera part of both `MapModel` |
| 1 | PANEL-CORE | `side_panel.*`: the panel's rows by kind, route, variant and screen; the progress; its width. The cards' list in `screen_lists`. Fixtures for the parity harness. | core `side_panel.*`, `screen_lists.*`, `workout_metrics.*`, the lists' part of both bridges |
| 1 | STYLE | The neon and roadster palette variants of the outdoors family; `MapStyle`; loaded lazily, so the phones' memory and bundle do not grow. | `data/styles/outdoors/*`, `tools/unix/generate_drules.sh`, `libs/indexer/map_style*`, `classificator_loader.cpp` |
| 1 | BACK-CORE | The way back from the journal with gaps and marks; marks in the journal; the same-spot rule. | core `workout_route.*`, `route_builder.*`, journal |
| 2 | PANEL-WEAR | The panel instead of the turn panel, the bars and the arc; a tap opens the menu; the straight progress line; notices beside it. | `ui/NavigationBars.kt`, `WorkoutScreens.kt`, `BottomLens.kt`, `MapScreen.kt` |
| 2 | PANEL-WATCH | The same on watchOS. | the split turn and bar files, `MapScreen.swift` |
| 2 | CAMERA (2nd task) | Label classes, the filter while guided, capsules and badges instead of text; the style by its id through the bridges; Appearance's two entries. | `display_list.hpp`, `tile_renderer.cpp`, `wearable_framework.cpp`, bridges, both settings screens |
| 3 | CARDS | The cards on both watches, the mark's notice and pin, Back's one choice, the setting. | `NavigationScreen.kt`, the split controls file, navigation settings |
| 3 | WHEEL | The platform's picker for numbers (the round trip's length and difficulty, the heart rate's maximum). | `LoopScreen.*`, the choice screens |
| 4 | REVIEW | Opus high, read only: both watches against the core's description; then the verifier. | — |
| 4 | RUN | Two sizes a platform: the panel's two variants photographed for the owner, the views, the cards, the way back, the filter. A smoke test "starts and opens the menu" on each platform joins the run. | `reports/h-run/` |
| 2–4 | TILT | Its own branch off CAMERA's: the frame tilted by the compositor, labels and marks upright over it, projections and taps; Wear OS first, then watchOS; measured before it joins. | both renderers, `wearable_framework.*` projections (after CAMERA) |

Lanes of one wave touch no file of another. CAMERA and the filter are one coder in two waves because both live in
`wearable_framework.cpp`. LOOK and PANEL-CORE both add to the bridges: LOOK lands first, PANEL-CORE merges it.

**Gate of the stage:** the core's tests and the parity fixtures of the panel, the cards and the way back pass on
both bridges; all builds and checks; the run's report without a failure of the first two grades; the owner has
chosen the panel's variant and the mapping of the views.

## Next after wave 4: the minimal panel (the owner's idea, 2026-12-23)

The side panel takes much of a small watch. A second form of it, chosen in the settings:

- **A small pill or circle at the left**, with a half-transparent ground, instead of the whole panel. Its rim fills
  as the route is covered (the progress). Inside it: the average or current speed, or, when a turn is near, a small
  arrow (left, right, turn around) with the metres to it; its colour changes with a problem (off the route, the
  position lost). Nothing else on the map but the compass.
- **Navigation is never hidden altogether:** the panel is either the usual one or the minimal one.
- **A settings section for the outing's screen:** the panel (usual, minimal); show the compass or not; show the zoom
  buttons or not; the appearance (Light, Dark, by the system, Neon Blue, Roadster).
- A tap on it opens the cards, as a tap on the panel does. The position's anchor moves back toward the middle, since
  the map gets its width back; the core decides both from the panel's form.

To be planned by lanes when wave 4 is done: the core's description first (`side_panel` gets the form), then both
watches, then a look on the two sizes of each platform.

**Not in this stage, not to be lost:** Always On and the Smart Stack (step 13); marks to the phone (W6); cadence
for a ride.

## Where it stands (2026-12-25, night)

Stage H is merged: `wearables` is at `182716e5` (the integration tip `fcd3a090`), nothing is pushed.
`wearables-integration-5` goes on from there; its tip `6757e12c` also has the 3-2-1 countdown, the two route
lessons from WristTopo and the choice of a point by the ring (core and Apple Watch).

**In work, each in its own branch from `6757e12c`**

- `wearables-h-fix-wear-4`: labels outside the map on Wear OS in two lines, not running; being merged with the tip.
- `wearables-j-turned-back`: the old turn stays on the panel about 25 s after a turn-around (core).
- `wearables-j-pick-point-wear`: the choice of a point on Wear OS.
- `wearables-j-point-direction`: direction to a point, core and Apple Watch; the Wear OS screen follows.

**Fixed since wave 4, each checked on one platform only (the final run re-checks all on both)**

| What | Checked on |
|---|---|
| The arrow flips standing on GPS noise | tests, small Wear |
| Return to the compass 24-57 s after a stop; now 8-11 s | small Wear |
| A turned map snaps to north on a long press | tests |
| Auto zoom jerks on the Ultra | tests |
| The way back to a mark ended the outing | tests |
| Wander of the GPS shown as off the route (340 of 720 model walks, now 4) | tests, small Wear |
| A route starts on the neighbouring way when the GPS is 8 m off | tests on the Carinthia map |
| A rebuilt route pulls back to the old trail | tests |
| Labels cut or running outside the map on Wear OS | small Wear, ru and en |

**Not looked at on a screen yet (for the final run)**

- Apple Watch: the map fixes of `wearables-h-fix-map-9`, Layers and Share, passes and saddles, route lessons.
- The scale ring on xl and the Ultra, dark views, feet, the +/- buttons, a moved map, with the panel.
- The minimal panel: all states and views on both watches; peaks' capsules on the small round screen.
- The map turning with the Compass setting off during guidance; the bicycle on a screen.
- The countdown: the automatic way back without one (read from the code only).
- The phone's share sheet.

**Only a real watch can tell**

GPS in a forest or a canyon, battery (on Wear OS the map redraws about 20 times a second while the compass is
on, even behind a dialog), the taps of the countdown and of turns, how smooth the tilt is, the link between
Apple Watch and iPhone.

**Known and left**

- Long labels on Apple Watch still shrink and run; on Wear OS they stand in two lines.
- A change of the watch's language while the app runs keeps the map's name and the decimal mark until a restart.
- Armenian: one word for "Pause" and "Stop".
- If the receiver gives no speed and course, wander is judged the old way; endless wander is called off the route
  after 60-90 s.
- The owner has not answered: does "show the compass" hide the button or switch the sensor off (today: the sensor).

## Ideas from WristTopo 9 and Garmin (the owner, 2026-12-24), to plan after stage H

Seen in a video of WristTopo 9 on an Apple Watch Ultra (https://youtu.be/Na-fkDT5tk4, from 3:40) and in Garmin's
manual. None of them is in the code yet, except the first.

- **Back to the start, two ways.** Garmin: TracBack along the walked way, or "Straight" by the shortest route. We
  have it: `BackSetting {Track, Shortest, Ask}` in `way_back.hpp`. Nothing to do.
- **A ring of scale around the position.** While the map is zoomed (crown, buttons, pinch), a circle around the
  position with its radius written on it ("0.3 mi"); it fades when the zoom rests. It answers "how far is that" at
  once, which a scale bar on a small screen does not.
- **A crosshair to choose a point.** Instead of a tap, which is not exact under a finger: a fixed crosshair in the
  middle, the map moves under it, the crown zooms; a button below shows the place's name and the distance to it and
  starts "route to here" or drops a mark. For a summit or a junction of trails.
  The owner: the mark in the middle need not be a crosshair; try several looks of it and choose the handsome one,
  the crosshair stays only if nothing better is found.
- **A direction to a point of interest, without a route.** A chosen place stays as a mark on the screen's rim, in
  the direction it lies, with the distance; one walks toward it by any way. The owner's rules: the place is
  anything, an object of the map, a mark, a saved place or bare coordinates. It is a mode of its own beside the
  two we have: (1) a route to a point and its guidance; (2) a free recording, walking wherever; (3) a point of
  interest, with a recording or without one. While a route is followed there is no point of interest. To decide:
  one place or several, its name in the menu.
- **A compass that says the direction.** A circle with the letter of the heading (N, NE, E...) and a small pointer
  moving along its rim, instead of a needle alone.
  The owner: with care, it must not load the processor (no redraw more often than the heading's letter or the
  pointer really changes) and it must be handsome, or it is not taken.
  The owner asked again (2026-12-25, a picture: a round button with N and a mark on the rim). The reviewer's
  proposal: no new button; the needle inside the "my position" button, shown while the map turns, becomes the
  letter with a mark on the rim; redrawn only when the letter changes (8 sectors) or the mark moves by 5°. A trial
  on both watches with screenshots of needle and letter side by side, the owner picks.
- **A countdown before an outing,** 3-2-1 in the system's manner, then the recording starts.
- **Numbers over the map, not beside it.** This is the minimal panel above. The owner: not WristTopo's look; the
  point is only that the panel takes the least of the screen and gives the least needed, so that the map is seen
  whole, and every detail is one tap away in the cards.

Lessons for our guidance from the same video: WristTopo sent the hiker along a road instead of the trail beside
him until he was far from the road, and it stayed "off route" for about three minutes after a GPS wander. Check
both on our watches (the approach to a trail next to a road; the return on the route after a wander).

## The ring of scale: the plan (2026-12-24, after stage H is merged)

What the owner sees: while the zoom is changed by hand (crown or rotary, the +/- buttons, a double tap), a ring
appears around the position, or around the screen's middle once the map is moved; its radius is a round distance
written on it ("200 m", "1 km", "500 ft", "0.5 mi"). It stays 1.5 s after the last change and fades in 0.4 s.
There is no pinch on either watch, so nothing to do for it.

Rules, one for both watches, decided in the core:

- **The radius** is the largest of 1-2-5 (10 m … 2000 km; feet up to 2000 ft, then 0.5, 1, 2, 5 … mi) whose ring's
  diameter is not over 80 % of the screen's smaller side. While the zoom moves the ring grows or shrinks with the
  map and steps to the next round value when it leaves 32–80 %; the written number is always round.
- **On the ground.** The ring lies on the map: with the tilt it is drawn through the same projection as the map
  (a closed line of about 48 ground points), so it is right in every direction. The accuracy circle stays flat as
  it is. If this costs frames on the SE, fall back to a flat ring at the pivot's scale and say so.
- **When.** Only a zoom by hand shows it (`zoomedAt` on both watches); the auto zoom and "show the whole route" do
  not. Wear OS: a double tap out to the shown route must count as a zoom by hand, as on watchOS.
- **Not shown** with the screen dimmed (always on), with the map hidden, under an open card of a place.
- **The text** is the core's own: no "1.0 km" and no "530 ft"; the unit's word from `Distance::GetUnitsString()`.
  It sits on the ring below and to the right, away from the arrow, with the labels' halo (24 % of the font).
- **The look** adds no colour: `m_primaryText` over a `m_panel` under-stroke, as `LongPressRing` does. The ring is
  thin (about 1.5 pt over 3 pt) and does not hide the route.

The core (`libs/wearable/scale_ring.hpp/.cpp`, tests in `wearable_tests/scale_ring_tests.cpp`):

- `GetMetersPerPixel(lat, zoom, tileSizePx)`, exposed to both platforms (today Wear OS counts it inline and
  watchOS measures two points).
- `GetScaleRing(metersPerPx, smallerSidePx, units)` gives `{meters, text}`.
- `ScaleRingFader` with `Aim / Step(seconds) / IsSettled / Get()` as `PositionMarker`: the hold and the fade.
- Tests: the series and its borders, the step between values with a hysteresis so it does not flicker at a
  border, feet to miles, the texts in both units, the fader's times, zoom 2 and 19, the pole's latitude.

Lanes and order (the map's files are in work in `wearables-h-fix-map-9`, so nothing starts before it is merged):

1. **Core** — one coder, branch `wearables-j-ring-core`: the files above, the bridges' functions for both
   platforms (`MWMWatchMap`, `WearMapJni.cpp`, `WearMapNative.kt`), the six entries in `Watch.xcodeproj`,
   `WEARABLES_FEATURES.md`, `libs/wearable/README.md`. Merged first.
2. **Apple Watch** (`wearables-j-ring-watch`) and **Wear OS** (`wearables-j-ring-wear`) in parallel, each in its
   own files: the ring between the labels and the position's mark (`MapLayerView`; `MapRenderer.drawScene` with a
   `ScaleRingPainter`), the trigger in `MapModel`, frames kept coming while it fades on Wear OS.
3. **A look on the devices**: SE 40 and Ultra 49, Wear small and xl; light and dark; flat and tilted; followed
   and moved; both units; the frame rate while the crown turns.

To check on real watches later: whether the ring is readable in the sun and whether 1.5 s is enough.

## Direction to a point: the plan (2026-12-25)

The third mode beside route guidance and a free recording. The watch shows where a chosen point lies and how far
it is, in a straight line; the user finds the way themselves.

**Rules (core, `point_direction.*`, tests first)**

- The target is any point: a found place, a saved mark, a point picked by the ring, coordinates.
- Works with a recording or without one. Never together with route guidance: starting a route clears the
  direction, and while a route is guided the action is not offered.
- On the map: the target has its own mark. While the target is outside the visible map, a small mark stands on
  the edge of the visible map (the round rim, or the rectangle less the side panel) on the bearing from the
  position to the target, pointing outward, with the distance beside it. Once the target is on the screen the
  edge mark goes and the distance stands at the target.
- Distance text is the core's, in the user's units, rounded as elsewhere.
- Within 30 m of the target: one notice and one tap "reached"; the direction stays until the user clears it.
- The target survives a restart of the app, as a recording does.
- No position yet: the target mark only, no edge mark, no distance.
- Wrist down / dimmed screen: follow what the route line does there.

**Entry and exit (both watches alike)**

- The place card gets "Direction" beside "Route".
- The map menu and the outing menu get "Clear the direction" while one is set.

**Lanes**

1. Core + bridges + Apple Watch (one coder), look on SE 40.
2. Wear OS screen from the ready bridges (another coder), look on small round.
3. Both in the final run: round and square edge, with the usual and the minimal panel, map turned and north-up,
   metric and feet.

**Not in this step:** a compass rose with a heading letter, height difference to the target, several targets.

## Open bugs, one list (2026-12-25, morning)

The owner's decision: record every open bug here, merge all into `wearables`, then fix them one by one in one
session, not in parallel ones. A bug leaves the list only after a look on a screen.

**Apple Watch, seen by the owner on the SE 40 (ru)**

| # | Bug | State |
|---|---|---|
| A1 | Rows of menus and settings wrap into two lines; the owner wants one running line | fixed, merged `31923f74`; the owner has yet to confirm |
| A2 | The place card over the map stands in the middle of the screen after a point is picked, not at the bottom; only "close" and "save" on it | fixed, merged `d2188ba4` (cause: `65317f10`, the buttons moved into the card and the room under the system bar stayed empty) |
| A3 | The question after a short workout: "Keep" and "Delete" squeezed into one row and overlapping, boxes in boxes, "You have arrived!" shows through below, the cross doubles "Keep" | fixed, merged (cause: `1456b229`); all the app's questions are one screen now |
| A4 | Lists with icons (search categories): the title touches the icon, a wide icon sticks out to the left | fixed, merged (`c9f3bfd7`): a 24 pt slot for the icon, 6 pt before the title; wide icons are drawn smaller |
| A5 | Place page: cards run edge to edge with corners cut by the screen, the buttons' row has another margin, four buttons are cramped | fixed, merged (`28aec3b7`): button rows as wide as the cards, four buttons in two rows on 40 mm. The cards still stand 2 pt from the edge - that is the system list's own margin, the owner keeps it (2026-12-25) |
| A6 | Outing controls: "Allow access to Health" is a red three-line capsule of its own width and shape; red is for Stop and Delete only | fixed, merged (`5ee3a6e4`, cause `42fe96a5`): a usual row, white heart, the short label "Health access" |
| A7 | Long titles of screens stand cut (commit `98291247`, never reported or merged) | fixed, merged `31923f74` |
| A11 | Ultra 49: the place page's four buttons have sharper corners than the cards; the outing controls' rows are lower than the menu's and their icons nearer the edge | fixed, merged (`6e279934`): the system's own sizes; on the Ultra rows are 59 pt, fewer fit a screen |
| A8 | The 3-2-1 countdown has no motion as Apple's Workout has: the segments just go out | fixed on Apple Watch, merged (`da0b7fb0`): the ring sweeps, numbers grow and fade in; seen on a video of the SE 40 only; Wear OS to do |
| A9 | During an outing a place card with four buttons (close, save, direction, route to) appears over the map, by an unknown trigger; it lets the route be changed and cannot be used on 40 mm; its second line ("451 m - 17 m") is overlapped by a label | fixed on Apple Watch, merged `d2188ba4`: core rule `MayMapTapOpenCard`; Wear OS not wired yet. Side effect: a stop of the route can no longer be skipped on Apple Watch during guidance (the tap on its letter was the only way) - the owner: bring it back through the pick-point item, the picked stop's card shows the bin; done on Apple Watch (`48bf2b2e`), Wear OS still by the tap on the letter |
| A10 | The flag icon is sometimes the usual blue, sometimes pale blue | fixed, merged (`8a9e27cd`): the system's glass bar lightened coloured icons (also the bin and the heart); they are drawn as pictures now |

**A12. The place card's buttons while a route is planned (the owner, 2026-12-25) - open, both watches, rule in the core**

Today a tap on the map and "finish" at once asks "from where". Wanted:

- No point yet: three buttons only - From here, To here, Save.
- "From" is set: the next point offers From here (replaces the start) or To here (builds the route).
- A route is built: the next point offers To here (moves the finish) or Add a stop (goes into the middle of
  the route). No heart in this state.
- Decided (2026-12-25): "To here" with no start builds the route from the current position at once, no "from
  where" question. "From here" on another point afterwards rebuilds it from that point to the finish.
- The owner's idea for the look, to try: the card over the map keeps the name and two buttons, close and one
  action button; the action button opens a plain vertical list of the actions for the current state. Direction
  and Save live in that list, not on the card. The list is the core's (`GetPlaceActions(state)`), so both watches
  show the same rows; a vertical list is the native pattern on a round Wear OS screen too.

| State | Rows of the list, in order |
|---|---|
| Nothing set | To here, From here, Direction, Add to marks |
| Start set | To here (builds the route), From here (replaces the start), Direction, Add to marks |
| Route built | To here (moves the finish), Add a stop, From here (replaces the start) |
| Free recording, point picked by the menu | To here, Direction, Add to marks |
| Guided route, point picked by the menu | Add to marks; on a stop of the route - Remove the stop |


  Every row acts at once and closes the list back to the map: no confirming "Save"/"Done" button anywhere
  (the owner, 2026-12-25). "Add to marks" is the heart, named so it is not read as a confirmation.

  First on Apple Watch SE 40 for the owner to look at, then Wear OS.

  **The look, corrected by the owner (2026-12-25):** not a list over the whole screen (built so in `d14e7dd7`,
  merged into the integration branch only) but a speed dial: one round button over the map opens further round
  buttons out of itself, upward or in a fan, the map stays seen. He sent the pattern's names (speed dial,
  expandable FAB; `GlassEffectContainer`, `glassEffectID` on watchOS 26; exyte/FloatingButton, MIT, as a
  reference). The same pattern may later hold the map's own buttons (compass, zoom, layers), so it must be
  tried on every device first.

  To prove before it is taken: four buttons of 44 pt on the SE 40 (197 pt high) beside the card; on a round
  Wear OS screen a straight column is cut by the rim, a fan along the rim fits; icons without words must be
  told apart (To here, From here, Add a stop, Direction, Add to marks); a long press or the first opening may
  show the words.

**U1. Catch up with upstream - on hold, not asked for by the owner (my misreading of 2026-12-25); the trial merge's findings are kept for later**

`origin/master` is 63 commits ahead of the merge-base of 2026-12-17. A trial merge conflicts in five files:
`libs/routing/index_router.cpp` (routing options reworked upstream against our route preferences), the phone
apps' `RoutingBottomMenuController.java` and `NavigationDashboardViewController.swift`, `strings.txt`,
`categories.txt`. Upstream also changed the snapping of route endings - to check against the route lessons.

**Wear OS**

| # | Bug | State |
|---|---|---|
| W1 | Rows wrap into two lines | fixed, merged (`c5258336`): one running line that fades at the rim; coordinates and opening hours keep two lines |
| W2 | The same as on Apple Watch, in work one by one in `wearables-j-wear-list`: W-1 no card on a tap during an outing + skip a stop by pick-point; W-2 the countdown's motion; W-3 the questions; W-4 icons in lists, four buttons on the place page; W-5 coloured icons; W-6 = F1; W-7 = F7; W-8 = W3 | in work |
| W3 | `colors.txt` and `patterns.txt` are packed though the watch does not read them | open, small |

**Both**

- The final run of 2026-12-25 was stopped early (`reports/h-run/final-watch.md` at `39f4ab85`, `final-wear.md` at
  `e5803e06`). No crash on either watch.

**From the final run**

| # | Bug | Where |
|---|---|---|
| F1 | Direction to a point, map by heading, the point behind: the distance is hidden under the street's name, only the triangle is seen; usual and minimal panel | Wear xl |
| F2 | A turn-around is noticed in ~25 s when the receiver gives no course (7-11 s with it); the old turn leaves the panel in 12 s on small Wear | both |
| F3 | Without a course a sideways shift of 22-33 m is already called off the route (38 m is not with a course) | Apple Watch |
| F4 | The time on the pick-point screen once stood a minute behind (10:38 at 10:39:51) | Ultra |
| F5 | "Cafe" with the English interface finds places hundreds of km away | Ultra |
| F6 | Pause and auto-pause look the same on the minimal panel | Apple Watch |
| F7 | The picked point is called "7" on its chip and "Address" on its card | Wear |
| F8 | The scale ring once did not show after the first turn of the crown (maybe the shot was early) | small Wear |

**Not checked in the final run**

- Wear OS: start beside a trail, "arrival after dark", passes and peaks, a whole bicycle outing; on the small round
  also search, non-map screens, Layers/Share, pick-point, direction, all Russian screens; the standing-noise case
  with the map north-up; reaching the point and clearing the direction from the outing menu; the panel at lost GPS
  and at a pause by hand.
- Apple Watch SE 40: the compass off, passes and peaks; in part the scale ring, the minimal panel, the countdown
  (start with it off), pick-point, direction.
- Known and left, see "Where it stands" above.

Decided by the owner (2026-12-25): a place's page keeps its four action buttons in sight (on the small Wear watch
two rows of two at 48 dp, W-4), not one button that opens them.

### D1. The direction's point is lost when it leaves the screen (the owner, 2026-12-25, seen in an emulator)

The owner set a point for the direction (the orange one), moved the map so that the point went off the screen, and
nothing was left: no mark on the edge. The rule above ("Direction to a point") asks for a mark on the edge of the
seen map on the bearing to the target, with the distance, all the time the target is outside; the core has it
(`point_direction.hpp`, `m_edge`, `GetDirectionEdgeMark`). So either the screen does not draw it in some state
(map moved by hand, no position yet, panel shown) or the owner means a route's stop, which has no edge mark at all.
To do: reproduce on both watches with a position and without one, map moved by hand and following; fix what is a
bug. The owner confirmed: it was the direction (a tap on the map, the dial, "Direction", an orange ring with a dot), then
the map dragged by hand.
Goes before W-4.

### D2. The direction's point cannot be picked to remove it (the owner, 2026-12-25, Apple Watch)

A tap or a long press on the orange ring of the direction picks nothing; the direction is cleared only from the
menu. The owner: a tap on it must open its card with "remove", as a route's stop has its card with the bin.
Rule for the core (`GetPlaceActions`, both watches): a tap on the direction's mark, or a point picked beside it,
opens the card of the target (its name, the distance) with one red bin "Clear the direction"; the menu's item stays.
During an outing a tap on the map opens no card (decided earlier), so there the same card comes through the menu's
"pick a point", as the skip of a stop does. Goes after W-6.

### State of the list (2026-12-25, evening)

Closed and merged into `wearables-integration-5` and `wearables`: A1–A12 with the dial on both watches and its
folding, W-1…W-8, D1 (edge mark without a position), D2 (the direction's card with the bin), D3 (the street's name
gives way on Apple Watch, one formula of distance, coordinates in one running line on the card).
Left open: U1 (upstream merge, on hold), F2–F8 of the final run, the audit (P1–P5 and smaller), L2–L8, R1–R8, the
compass with a letter. Seen and not looked into: on the Apple Watch simulator the position's arrow sometimes does
not turn after the way for a turn or two (maybe the simulator gives no course). Not checked anywhere: real watches,
large watches for most fixes, Neon Blue and Roadster, large font.

## From the audit against wearable design practice (the owner, 2026-12-25): after the list above

Source: `reports/wearables-ui-practices-audit.md`, written by another session from the code at `b5345028`, nothing
run on a device. Every item is first re-checked on the current code and on a screen, then fixed one at a time.

**First**

| # | What | Watch |
|---|---|---|
| P1 | The dimmed screen of a free recording counts the time on a pause and has no pause sign | Apple Watch |
| P2 | A swipe in the history deletes a workout with its Health data without a question; maps, marks, tracks too | Apple Watch |
| P3 | `ScaledToWatch` shrinks buttons below 48 dp on a 192 dp watch (map buttons 40.6, card's close 30.5, the eye 23.7); keep the picture small, the touch target 48 dp | Wear OS |
| P4 | White text on the system green, orange and red is 2.0-3.4:1; the core's colours give 4.4:1 | Apple Watch |
| P5 | The system's "remove animations" is not read, running lines run for ever, also under the dimmed screen; on Apple Watch the map's glide, the zoom and the countdown's ring ignore Reduce Motion (the countdown's numbers already obey it since `da0b7fb0`) | both |

**Smaller**

- GPS: Wear OS does not tell that location is switched off; no word before the first fix on the plain map on
  either watch; poor accuracy is not shown during an outing; the minimal panel tells a pause, lost GPS and off
  the route mostly by colour (see F6).
- Screen readers: icon buttons without labels (the map's menu and the trails' chevrons on Apple Watch, route
  kinds and plus/minus on Wear OS); the map has no actions for picking a point or zoom.
- Apple Watch sizes under 28 pt: the bin at a route's point, the trails' arrows 22x30, search and the route
  hint's close 26x26; between 28 and 44: zoom 32, the card's close 28.
- Apple Watch: a map that failed to download does not say why on the card.
- Wear OS: no question when a mark is removed by the heart, a built route is cancelled, a download is cancelled
  by a tap on its row.
- Wear OS: no pinch and the zoom buttons are off by default; a swipe does not close the map screen (allowed for
  maps, but an explicit close button is required - may come up at the Google Play review).
- "Waiting for GPS" in the status runs and is cut: a status is shown whole.

**Bears on the speed dial**

- Touch targets: 44x44 pt on Apple Watch (28 the least), 48x48 dp on Wear OS.
- The audit advises against translucent "glass" over the map: it hinders reading. The owner pointed at Liquid
  Glass for the dial - to judge on the trial's screenshots over a busy map.

**Left on purpose:** the light map by day on Wear OS (Google asks for a black background; readable in the sun).

## From the owner's pattern library (2026-12-25): examples, not orders

The owner gave two archives, unpacked to `reports/trilgo/` (git-ignored): `design-research/…/patterns/07…14`
(pattern catalogue, gestures, platform mapping, icons, screen flows, checklist), `assets/icons` (54 symbols, mono and
color, 24 grid, 1.8 stroke) and `assets/previews` (sketches). The second archive repeats `research/` of the first.
They are examples to look at, not a specification; its palette (lime route and so on) is a proposal and is not taken.

What the code has already (grep, 2026-12-25): Wear uses `EdgeButton`, `TransformingLazyColumn`, a rotary picker,
Material 3; Apple Watch uses `swipeActions`, a vertical `TabView`, the crown, glass on the dial.
What it lacks: Wear has no `SwipeToReveal` and no pager; no screen cycles values by a swipe except the side panel's
button on Apple Watch (a swipe over it opens the outing's cards).

Proposals, each one item of the one-bug rhythm, after the Wear list (W-2…W-8); the owner picks:

| № | What | Apple Watch | Wear OS |
|---|---|---|---|
| L1 | The dial of a place's actions | done, dense glass | in work; if 4 + main do not fit at 48 dp: a fan along the rim or two rows, never smaller buttons (08, "Ergonomics") |
| L2 | Buttons in the platform's own manner | glass capsule and discs, as now | Material 3: `EdgeButton` for the one main action of a screen (start, build, confirm), shape change on press; check every screen that has a main action and no `EdgeButton` |
| L3 | A swipe over a row opens its actions | have (`swipeActions`); add the question or "undo" (audit P2), a route's stop first: its bin takes 45×44 pt since the touch targets, so a slip is easier | add `SwipeToReveal` to the same rows: marks, tracks, maps, workouts, a route's stops; the same action stays reachable inside the row |
| L4 | Groups of buttons that open, beyond the place's dial (library: expandable pill, fan, button group, floating toolbar) | the map's own buttons (menu, position, zoom) as one capsule that opens; the outing's controls (pause, go on, end) as one group | the same groups in round form: a fan along the lower rim around the main button, the outing's controls as a Material 3 button group whose buttons change shape and width on press |
| L5 | Buttons shaped by the screen (Wear OS) | not applicable: the capsule and the disc are the system's | every main action as the button along the lower arc (`EdgeButton` is used only in questions and one list now); map buttons placed on the circle, not in a square's corners; check that the library version has `ButtonGroup` and shape morphing |
| L5a | The map's buttons along the circle (the owner, 2026-12-25, after the P3 sheet: + and − stay as they were, at the rim, variant "a"; asked whether a layout exists that follows the watch's form) | not applicable | a trial: menu, "my position", + and − set on the rim by angle (Wear Compose has `CurvedLayout` with `curvedComposable`, which lays ordinary composables along an arc; or the angles counted by hand), each target 48 dp; a sheet with the map alone, with the side panel, with a card and with the dial open; the owner picks |
| L5d | The owner on the L5a sheet (2026-12-25, night): the buttons along the circle look good; the zoom buttons stand too far apart. His idea, for both watches: one zoom button beside "my position" (upper right); a tap opens + and − just under it, with the dial's animation; they stay open while the zoom is changed (a tap on + or − does not close them); the button turned into a cross closes them. Shown only when the setting "zoom buttons" is on. So one button on the map instead of two | one zoom button that opens, in the glass manner of the dial | menu and "my position" by the circle as in L5a; one zoom button that opens along the rim |
| L5b | The owner's rule (2026-12-25): in general the buttons follow the screen's form; L5 and L5a are how, screen by screen, each shown on a sheet first | — | every screen with buttons |
| L5c | The owner (2026-12-25): this must be everywhere, so that different forms of watches do not break; that is what the library's layout approaches were given for. A sweep of every screen on small round, large round and square Wear OS and on Apple Watch 40 and 49: what is cut, overlaps or sits by fixed coordinates is listed and then moved to the form's own layout (margins as a share of the screen, the round safe zone, the system's scaffold and edge button) | the sweep on 40 and 49 | the sweep on three forms; `ScaledToWatch` and every fixed offset looked at |
| L6 | Pages of an outing in a loop (map → numbers → profile → controls) | vertical pages exist; look whether a loop helps | no pager now: look how the pages change and whether `VerticalPager` fits with the map's pan |
| L7 | A map's download as a ring along the rim with megabytes, when the size is known | check what is drawn now | the same |
| L8 | The library's "Rotary Picker" as one component (the owner showed it, 2026-12-25): a framed field with a small label above, the current value large in the middle, the neighbours faded above and below; a swipe up and down by a finger turns it (the main way, on every watch); the crown or bezel is an addition where the watch has one. For numbers and for texts alike | have it for the loop's distance; use the same for the loop's steepness (a stepper now, `LoopScreen.swift:68`) and for choices among a few texts (kind of outing, units, map view and the like) where a list or a switch stands now | `WheelChoice` for the loop's distance; plus and minus remain on that screen (`LoopScreen.kt:221`); the same for text choices |

The owner (2026-12-25): the point of the library is not swipes but groups of buttons that open and buttons whose
form follows the watch's form; where a screen's layout must change for that, change it and show it first.
L4 and L5 change how screens look: sketches or screenshots of variants go to the owner before the code is merged.

Icons. The dial now draws: a flag (to here), an arrow from a dot (from here), three dots (add a stop), a slanted
arrow (direction), a heart (to marks). The library's rule (11): "from here", "to here", "add a stop", "direction"
and "remove a stop" must differ by shape, not only by color, and stay readable in one color on the dimmed screen.
Its own symbols fit by meaning (`route-start-here`, `route-finish-here`, `waypoint-add`, `route-navigate-to`,
`waypoint-remove`) but the 1.8 stroke is too thin for a 40 pt disc over a map. Asked of the owner: these five in a
bold cut (stroke about 2.4–2.6 on the 24 grid, or filled), one color, SVG with `currentColor`; the reviewer converts
them for Xcode (template image) and Android (vector drawable). Not needed: the heart, close, "more", zoom: the
systems' own symbols stay.

Phone apps and the web. The phone apps are Organic Maps' own screens; changing them moves the fork away from
upstream, so nothing there until the owner cuts the apps for the own navigation app. The companion site is not
started; when it is, its notes are in the library: a menu out of one round button, a sheet from below for a picked
place, a side pane on a wide window (09, 12).

### P4 decided by the owner (2026-12-25, night)

Not dark text on bright plates (branch `wearables-j-watch-contrast`, 00cd5efc, is not merged and is dropped as it
is). The text stays white; the plates lose their acid brightness: deeper, calmer shades of the same hues on which
white reads at 4.5 or more, tuned per look (the dark shades Neon Blue and Roadster already had for notices are the
direction; their "Ahead" plates need the same). Where a look has dark text, the shade is picked for that. One
place, the palette. A sheet before/after with the numbers goes to the owner before the merge.

The owner looked again (2026-12-26): the deep plates of `wearables-j-calm-plates` (29d886ed) are too dark, and
only some colors needed correcting, not all. Not merged. Asked of the coder: a sheet of three variants (as it was;
only the plates under 3.0 corrected, to 3.0–3.5 for white bold text; the deep ones), the owner picks.

P4 closed by the owner (2026-12-26, on the sheet `p4c-variants.png`): the plates stay as they were, white text;
only the bright cyan of "drinking water" takes the middle shade (`0B9CC0`, 3.2). The contrast under 3 of the
orange and the green is accepted by him knowingly. `wearables-j-calm-plates` and `wearables-j-watch-contrast` are
dropped; kept from them: the white "A" on white of the chosen start on Wear OS in Neon Blue and Roadster.

Audit closed for the large items (2026-12-26): P1–P5 merged, the zoom button (L5d) and the buttons by the circle
(L5a) merged, S1 and S2 of the sweep merged, the small leftovers merged. The owner: with reduce motion on, rows keep
the ellipsis, no second line. Still true of the audit's smaller list, by the code, not fixed: no message before
the first position on the plain map; poor accuracy not shown during an outing; the minimal panel tells pause, lost
GPS and off-route by color alone; labels and map actions missing for screen readers; Wear OS: location switched
off not recognised, a built route and a download cancelled by one tap without a question, no pinch and no plain
close button; Apple Watch: targets under 28 pt (the bin of a route's point, arrows of trails, the route hint's
buttons), the map's card does not say why a download failed. Left of the sweep: S3 (the lens at the bottom, a
place's card beside the panel), S4, S6.

### L5c done: the sweep over five forms (2026-12-25, night)

Table: `reports/h-run/shapes/sweep.md`, 14 contact sheets beside it. No code changed. Worst: small round Wear OS,
where the circle cuts the corners and the start of the text of the first and last rows in nearly every list,
subtitles and tiles too. Causes named: `ScaledToWatch` (two different dp on one screen), system questions not
scaled with the rest, `plain{}` rows as wide as the screen, margins in dp and not as a share of the screen.
Order taken: S1 lists on small round (margins by the chord, subtitles, tiles, − and +); S2 one main answer as
the edge button, shorter texts; S3 the map (L5a, the "no maps" hint over + and −, the lens at the bottom, a place's
card beside the panel); S4 history and summary open from the top, "Automatically" by width; S5 SE 40 (dimmed
screen, "Ahead", route and missing-map cards) and the "no maps" hint; S6 the empty lower part of choices of two.
`ScaledToWatch` itself: not decided, its removal alone does not cure the cut rows.

## The round trip's choices, after another app's planner (the owner, 2026-12-25): an idea, not started

The owner liked how a phone app (Stamio, a screenshot) asks for a round trip: distance by chips; Surface (mixed /
mostly trails / mostly pavement); Elevation (any / mostly flat / flattest / hilly / custom with a top gain, up to
250 m); Start (my location / a found place / a tap on the map); Direction (towards a point on the map, or a side
of the world); then it offers three routes. A reference for what to ask, nothing of it is copied.

What ours has (`route_generator.hpp`, `LoopRequest`): kind (foot / bicycle), length, difficulty 0–5, a side of the
world (8 or any), start = the request's point; several loops come back, each with length, ascent, difficulty,
repeated share. The screens ask length, difficulty and side.

What is missing, and the cheap way to each (the reviewer's proposal, the router itself untouched):

| № | What | How |
|---|---|---|
| R1 | Surface: mixed / mostly trails / mostly paved | the route's shares of ways and surfaces are already counted for the overview; rank the loops found by the share asked, show the share in each loop's row |
| R2 | Climb in plain words (any / flat / hilly) and a top gain in metres | each loop has its ascent: filter and rank by it; keep the 1–5 difficulty as the fine setting or drop it from the screen, the owner decides |
| R3 | Start: here / a found place / a point picked on the map | `m_start` takes any point: add "Round trip from here" to a place's actions and to the picked point |
| R4 | Direction towards a point | the bearing from the start to a picked point goes into `m_bearing` |
| R5 | The screen itself | one page of a few rows, each a "Rotary Picker" (L8), and the main button along the edge; three loops as now |

| R6 | The found loops as small cards (the owner's second screenshot, 2026-12-25): length, gain, share of trails, length through green; the chosen one drawn on the map | our row has the outline, length, ascent and a street's name now; add the share of trails (R1) and, if the data gives it cheaply, the way through parks and along water; on a watch a row per loop stays, the outline in it |
| R7 | One line that says why the nearest is not what was asked ("the flattest here: 14 m of gain") | from the same ranking as R1 and R2 |
| R8 | Crossings of busy roads counted on the loop and announced 200 m ahead during the outing | to study: needs the class of the crossed road along the route; not cheap, apart from R1–R7 |

Limits to say plainly: R1 and R2 choose among loops the generator finds, they do not make the router prefer trails
or flat ways; if none fits, the nearest is shown and named as such. Order: after the Wear list and D1, with L8,
since the screen is rebuilt once.

## The order from here (the owner, 2026-12-26)

1. Bugs and leftovers first: the final run's findings F2–F8, the audit's smaller list that is still true, the
   leftovers of the sweep (the third dial button over the panel on the square watch, the place button over the
   panel in Arabic, "Find" over the loop's wheel), the position's arrow not turning on the Apple Watch simulator.
2. A swipe over a row opens its actions on Wear OS (L3).
3. Pages of an outing in a loop (L6); a map's download as a ring by the rim with megabytes (L7).
4. The separate ideas: the compass with a letter (trial, the owner picks). The ring of scale and the point of
   interest are there already, the owner says; nothing to do for them.
5. The rest: the round trip's choices (R1–R8), then what is left of the plan.
Later, not now: the outing's controls as one group of buttons (part of L4); the wheel as one component for numbers
and texts (L8).

### N1–N3. Planning during a recording, the minimal panel, the menu (the owner, 2026-12-27): all three taken

The owner said yes to the drawings and asked to check afterwards that it is handsome on the watches: each item is shown
to him in frames of both apps before its merge. One at a time, N1, N2, N3, after the touch targets of the Apple Watch
and before the swipe over a row (L3). Both watches, the rules in the core.

**N1. An empty panel while a route is planned (a bug).** Seen on the SE 40: a third of the screen black, a pause's
sign alone in it, the panel's handle under the cross. By the code: a recording runs, so `GetPanelShow` keeps the panel
(`NumbersCovered`) and hides its numbers; a turn is there only while a route is followed, so in planning there is
never one, but for the phone's route. The rule "the position does not move aside and back" was made for a card looked
at on the way; in planning the map shows the whole route, not the position. Proposed: while a route is built or shown
before the start, and in a trail's or a way's preview, the panel gives way to the raised minimal mark whatever the
setting is, and the map has the whole width. After the start or the cross the chosen panel is back.

Done in `wearables-j-panel-planning` (2026-12-27), waits for the owner's look; the hint "Where to" and a map to download
by the same rule. Seen then: the plate "Building the route…" covers the mark on the Apple Watch, says cancel twice
("Cancel" and a cross) and shows two spinners. The owner chose "without the plate" (2026-12-27, `reports/h-run/panel-planning/n1-building-sketch.png`):
no plate in the middle, building looks as the built route does, each thing already in its place (the cross by N1a),
"Building…" and the target's name where the length and the time will be, the platform's spinner in the circle where the
green start will be. The same while a start waits for the GPS ("Waiting for GPS", which runs and is cut now).

**N1a. One card and one cross over the map (the owner, 2026-12-27).** He asked for neater banners ("Where to", the
mark's and the like), then on the first drawing: the direction is right, but the cross now at the top, now at the bottom
is not; think it over as a whole. Today the cross is in four places: at the top right (a place, choosing a point), at the
bottom left (a route, a trail, a way, the phone's route), at the bottom right (building, Apple Watch), in the plate
("where to", a map to download). Taken by him the same day: `reports/h-run/panel-planning/n1a-one-rule-sketch.png`
(the first drawing beside it, `n1a-banners-sketch.png`, is out).
- One cross: at the top right, in the place of "my position", as a place's card has it already. It takes one step back.
  The top left is the menu's or the mark's, the clock stays in the middle.
- One card at the bottom: two lines of words and one round main button. Blue goes on (search, take the point, to here,
  the dial's dots), green starts (go, download), a wait is the spinner there. The whole way "Where to", "Building…",
  the ready route, Go is one card whose words and button change; nothing moves.
- Apple Watch: the place card's capsule for all, the button inside its right end. The trail's second plate and the two
  round buttons under it go. The numbers of a ready route: the length large, under it climb and time (below, Hero Metric).
- Wear OS: the lens at the bottom and the button at the right by the rim, as the built route has them; the left is free.
  Only a place keeps its button in the middle: its four actions open around it along the rim.
- A notice (`StatusPanel`) has neither a cross nor a button: a capsule as wide as its words, in the middle of the map's
  part, the colors as they are; two lines beside the panel where one is short.
- The price: no "my position" button while something is open, as with a place's card now. After the cross it is back.
- The phone's route: shown before the start, the same card and cross. While the phone guides, the position's button and
  the compass are needed: no cross on the map then, "Stop" in the menu instead, one tap on the panel, with the cross's
  question of today (hide here or stop on the phone). `GetMenu` has only the row that shows this route: a new row.
- Two things open at once (the phone's route shown and over it "where to" or a map to download: two crosses and two green
  buttons today): only the last opened has its card, the cross closes it, and the card under it is back.
- The arrows to the other trails stay at the sides; the stop's banner (O1) has its cross there already; O2's flag and
  O3's times come into this card.
The library's panels tried on the ready route (the owner pointed at them, 2026-12-27, "just to think"):
`reports/h-run/panel-planning/n1a-bottom-panels-sketch.png`. Taken by him the same day, in the card's first part:
- Hero Metric: the length alone large, under it climb and time. It mends a fault of the first drawing: "24,6 км ↗ 1240 м"
  is 102 pt wide at 12.5 pt and the capsule has 89 on the SE 40, so the main number of a long route would run. The length
  stands; the second line, climb and time in full, runs where it does not fit (the owner: "это наш стиль"), nothing is
  dropped or shortened.
- Expandable Pill: the card grows out of its round button to the left (Wear OS: the lens rises from the edge) and goes
  back into it with the cross; the button itself never moves. Reduced motion: at once.
Not taken: the Edge-hugging Button (needs a second plate for the numbers, together half as high again, and lies on the
start of the route; `EdgeButton` stays for questions and lists), the Bottom Information Panel to the edges (a second
kind of plate beside the place's capsule; the lens is that already on Wear OS), the Floating Toolbar (is our capsule),
the Split Button with the way of travel (the overview has it, a tap on the words).
Platforms: Apple's HIG gives actions the corners and the bottom, no more than three glyph buttons in a row; Wear Compose
Material 3 has no banner over a map, its confirmations cover the whole screen, so ours stay.
Part 1 done and merged (2026-12-27, the owner's yes on `n1a-card-1-short.png`): "where to", the building, the wait for the
GPS, the ready route. The swipe back on Wear OS takes the same step back as the cross. Part 2, in detail:
- Choosing a point: what is under the mark and how far, a blue check takes it, as a tap on the words does.
- A trail and the way of a workout: the name, under it length and climb, the green way of travel. O2 makes the trail's
  button the blue flag. The arrows to the other trails stay.
- A map to download: the name, under it the size, the progress or why it failed; green down arrow, while it downloads the
  platform's ring with the progress in its place. Without any maps: the same card, blue, opens Maps, without a cross.
- The phone's route shown: as the ready route, length large, under it where it goes and the time where known; green start,
  the cross hides it; a tap on the words shows it whole on both watches.
- The phone guides: nothing over the map. "Go on with the watch" and "Stop" (with the question of today) are rows of the
  menu a tap on the panel opens, of the outing's one too while the watch records. New here: the green button goes from
  the map as well; to be told to the owner with the frames.
- Wear OS: the climb's sign in the card is our `ic_climb`, the font's arrow is too small.
Part 2 done and merged (2026-12-27, the owner's yes on `n1a-card-2-short.png`, the green button's way into the menu
told to him). With it:
the card's lines run at their full size, never smaller; on Apple Watch the map follows the position while the phone
guides; the menu's second line is under the word.
Part 3 done and merged (2026-12-27, the owner's yes on `n1a-card-3-short.png`), the notices, in detail:
- The plate is a capsule as wide as its words, in the middle of the map's part (between the panel and the edge; on a
  round screen where the chord at that height leaves it), under the clock as now. Not a strip over the whole part.
- One line: a full capsule. Two lines beside the panel: the same corner, not an ellipse; the words to the start, the
  sign and the number in the middle of the height. The widest is the map's part without its gaps, then as today: two
  lines, a smaller size, the shorter text, running last. A notice is read at a glance, so here a smaller size stays.
- Colors, signs, words, order and times do not change: the core chooses the notice (`GetNotice`).
- Above the outing's cards: the same capsule in one line, in the middle.
- The map around it takes touches again, on it they stay with it. The frame told to the core is the capsule's own; the
  position on the map does not move as a notice comes and goes.
- The number of metres off the route changes each second: figures of one width, the capsule does not tremble.
- One place in the code on each watch (`StatusPanel`); Wear OS's sign alone above the cards while a route is found again
  is the same plate.
- Seen in review (2026-12-27), fixed before the merge: right to left on Wear OS inside the plate; one line a little
  smaller (down to 0.9) before two.
- **Neon Blue and Roadster** (the owner asked, 2026-12-27): not looked at on a screen since 2026-12-25, parts 1 and 2
  only in Light and Dark. Their frames come with part 3 (`n1a-views.png`). From now on the sheet of each item that
  changes a screen has a row of each, on one Apple Watch and one Wear OS.
- From those frames, merged after it: on Wear OS the ring of waiting has a solid ground, as on Apple Watch (the map's
  names showed through it).
- Roadster's brown of "good" (the plate at the goal, the button Go) stays, though it is close to the map (1.3): the
  owner saw it beside Neon Blue's green and chose the brown (2026-12-27). The white sign on the light round button of
  a card stays too, as on the other bright plates.
Order: the mark instead of the empty panel is merged first; then this card with "where to", the building, the wait for
the GPS and the ready route; then the point, the map to download, the trail and the way; then the notices. Before N2.

**N2. The minimal mark always at the top left, in the menu button's place,** which is free during an outing. The raised
place is there already (a card, planning); it becomes the only one. Apple Watch: 48 to 44 pt (the menu's button is 30,
the least comfortable target 44), notices under it at the whole width. Wear OS: the mark stays 48 dp, the least target
there, on the rim by the circle as the menu (L5a); notices as now with the raised mark. To see on frames: "120 m" with
an arrow and a pause's sign at 44 pt, the corner of the Ultra 49, the clock with the "no phone" sign, two lines of a
notice, Arabic.
Given to the coder on 2026-12-27 (`wearables-j-mark-top-left`). Added: under the raised mark a notice of two lines
reaches the middle of the SE 40, where the position without a course stands; two trials on the Apple Watch, under the
mark or at its right as on Wear OS (the planner leans to the second), to be chosen on frames.
First part done the same day (`ee6e5ae0`), not merged. Chosen on its frames: the notice at the mark's right on both
watches. Being finished before the owner sees it: on Wear OS the notice right under the position's button, for the
arrow in the middle to be seen; and the largest words first in a notice: in a row, then with a number the sign and the
number over the words, without one the words alone, only then smaller ones. A sign is never alone over the words.
Done (`df841d94`, `385e56f6`; `8f435b5e` and `aac8678a` keep the distance and the speed's unit off the mark's rim on the
Apple Watch), seen in all four views, Russian, English and Arabic. **Merged on the owner's word on 2026-12-27**
(`84d8741b`).

**N3. The menu in three groups by what the user wants.** Now ten rows in one list; three of them speak of routes in
Russian ("Маршруты и кольцевые", inside it "Кольцевой маршрут" and "Маршруты рядом"), none says how to get to a place.
Proposed, no row more taps away than now, the round trip one tap nearer:
- Start: Record Track, Round trip ("Trails and round trips" goes).
- Route to a place: Search, Pick a point, Bookmarks and Tracks, Trails nearby (moved here by O2: a trail is a place).
- More: History, Maps, Map Styles and Layers, Share My Location, Settings.
Stop, the phone's route and "Clear the direction" stay above the groups. The outing's own menu does not change. Core:
`GetMenu` gives the groups; Russian and Ukrainian: "Тропы рядом", "Точка на карте" and the like. The price: three
headers make the list longer; on small round Wear a header takes a row's place.
Given to the coder on 2026-12-27 (`wearables-j-menu-groups`). Settled on the code: the groups are marks in the core's
flat list, as in the settings; the round trip opens from the menu at once, its row leaves the trails' screen; the point's
row is called as the card it opens, "Map Point". A trial on frames: the first group without its header, which would
stand right under the app's name.
Done the same day (`07382132`). **The owner chose on frames: the first group has its header "Start"** (the planner had
advised none), so to be merged as drawn. Before the merge both headers get keys of their own: the phone's "Start" is
"start moving" in Ukrainian, its "More" means "details" in some languages. **Merged on 2026-12-27** (`c72e3e17b`).
Left to O2: on the SE 40 some trails tell their length and distance in two lines, others in one; one line for all.

**Frames for the owner, before and after, in Russian.** On SE 40, Ultra 49, small and large round Wear; light and dark.
- N1: a route built and shown during a recording, moving and in an auto-pause, with the usual and the minimal setting; a
  trail's preview; the start and the cross, the panel coming back without the map jumping.
- N2: the number, "120 m" with an arrow, an arrow alone, a pause of both kinds, off the route with its notice, no GPS.
  Even gaps: the mark to the screen's edge as the position's button on the other side, to the clock, to the notice.
- N3: the whole menu from top to end, scrolled; the first screen without scrolling; with Stop and with a direction set;
  English too. Nothing cut by the round rim, the headers as in the settings.

### O1–O3. A stop passed by, trails as places, route variants (the owner, 2026-12-27, answering T1)

Order: N1, N2, N3, then O1, O2, then the audit's leftovers and L3 as before; O3 together with the round trip (R1–R8),
its measurement earlier. "Through this trail" (T1's 6) is dropped by the owner: a variant or a stop on the trail does it.
Looks go to the owner in frames before each merge. Components checked first against the platforms' libraries (the
owner's rule of the same day): Apple's HIG (a primary action as a wide button, Double Tap on it, corners for the
secondary ones), Wear Compose Material 3 (`EdgeButton` for the one main action, `AlertDialog` only for questions).

**O1. A stop missed: a banner with "Skip".** The owner: a stop counts within 25 m, as now (`kReachedMeters`), or, at some
distance from it, a banner tells it; "Skip" counts it as passed and the guidance goes on; closed, the watch waits until
the user comes to it or takes it out by hand.
- When: not by the distance alone, or a trail winding towards the stop would raise it. Off the part that leads to the
  stop, and going away from its nearest approach (the numbers from T1's 49 cases and a walk of switchbacks: no banner
  while on the line, one within some seconds after passing). Core: a new state of `RouteFollower`, `Notice::StopMissed`
  above WrongWay and OffRoute, which would contradict it; both watches.
- Look (the owner on the drawings, 2026-12-27: likes them; to fit our screens, stylish and modern, nothing clumsy).
  Sketch in the watches' sizes with the real tilt and anchors: `reports/h-run/routes/o1-skip-stop-sketch.png`. In the
  manner of our place card, no new element: the cross in the place of "my position" at the top right, the main button
  blue as the dial's, the stop's orange letter and the way to it on a dark plate. Apple Watch with the minimal mark: one
  capsule, letter and metres at the left, "Skip" in it at the right, as the place card's; beside the usual panel the
  small plate above the button. Wear OS: the plate above an `EdgeButton`, beside the panel cut to the map's part along
  the rim, the label whole inside it. Nothing at the top, the map there stays free. Double Tap presses "Skip".
- The position rises meanwhile (the owner's idea): low, at `kAheadHeight` 0.75, the plate would lie on the arrow, and
  the missed stop, which is behind, would be below the screen. It glides to the middle of what the cross and the plate
  leave free, about 0.45, and back after the answer; the tilt stays, its axis goes with the position; with Reduce Motion
  at once. If the stop is still not seen, the map zooms out by up to one level. Only for a suggestion with a button: a
  notice that only tells stays at the top and moves nothing. Not while a turn is near (`kNoticeTurnMeters`): it waits.
  The rule is `GetFollowedAnchor`'s, in the core, for the suggestions to come as well.
- Once for a stop: after the cross it is not told again. It goes by itself when the user turns back to the stop.
- By hand: a row "Stop B · Skip" in the outing's menu, 2 taps instead of 4 and six scrolls.
- "Skip" rebuilds the route from the user through the stops left; the finish is never skipped.

- In two parts, the first given to the coder on 2026-12-27 (`wearables-j-stop-missed`): the core's rule with its
  measurements, no screens. Settled on the code: the state lives beside `RouteRebuild`, for a rebuilt route leads back to
  the stop and must neither lose the question nor ask twice; the question does not wait for a near turn, as every turn
  then leads back to that stop; "turn around", "off the route" and "rerouting" keep quiet while it stands.
  Part 1 done and merged into the integration (2026-12-27, `2859e85b9`; no screens yet, so not in `wearables`). Measured
  on five places of the Carinthia map (`reports/h-run/routes/o1-missed-stop.md`): no question in 2800 walks along the
  line; passing 30–50 m aside it comes 130 m after the nearest point on foot (100 s) and 163 m by bicycle (36 s), 100 m
  aside 210 m. Weak: one in ten of those passing 100–200 m aside is asked only after 500–630 m, and of those who cut
  off 0.45–1 km before the stop two thirds are asked, as the rebuilt route leads on along their way for a while. The row
  in the menu is for them.
- The second part, two looks on one sheet for the owner before either is finished: the card of N1a (the question in its
  words, a round blue check, the cross at the top right) and the sketch's button with the word "Skip". Beside the usual
  panel the card's words have some 50 pt, so the question would run there.
- Settled for it: the question stands until answered, and only the three notices above keep quiet, the rest show at the
  top as always. The map zooms out by up to two levels, not one: asked 130 m past the stop, at zoom 18 some 45 m are seen
  below the position; where two are not enough the zoom stays, the distance is in the card.

- The owner took the second look on both watches (2026-12-28): the letter and the metres on a plate, a wide button "Skip"
  (`o1-choice.png`, Б). Left for the coder in `wearables-j-skip-stop`: the strings, the true letter, round corners of the
  button beside the panel on Wear OS, a lower button there with the minimal mark, up to three levels of zooming out if
  that shows the stop in all eight cases, a stop removed by hand while guided keeps the old route until the new one is there.

**O2. A trail is a place on the map, not a route.** The owner: the map's trails are drawn and joined badly, so they are
shown, not walked as a whole; a trail is an object with "To here", which leads to its nearest point.
- The trail's card on the map stays as it is, name, length, climb, a cross; in the place of the green "go along it" the
  dial's blue flag, "To here" (`reports/h-run/routes/o2-o3-trail-variants-sketch.png`). A built route is no longer
  replaced without a word. A tap on the card opens the details.
- "To here": a route to the trail's nearest point (by a straight line, then pulled to the way); already on it (25 m), it
  says so and builds nothing. A short tap on the trail still gives the point under the finger with its own actions.
- "Go along the trail" stays in the details only, with the direction chosen there.
- "Trails nearby" opens the same card; in the menu it moves from Start to "Route to a place" (N3 is drawn so at once).
- Routing. By bicycle the marked routes count already: the generator gives their ways `bicycle=yes`
  (`relation_tags.cpp:147`), 0.9 of a cycleway's speed, three times a path's. On foot they do not: `foot=yes` only allows
  the way, its weight speed is 5 as any path's (`pedestrian_model.cpp`). Proposed: on foot, a way of a hiking or foot
  relation costs somewhat less, read from the map's relations at routing, for the watch only (the core is the phone's
  too). Checked on T1's points: no longer detours than an agreed share, the time of a search no worse than 10 %.

**O3. Variants on the map, as in the usual navigators.** The owner: the main route bright, one or two others pale, a tap
makes one bright, the plate below opens its details, back returns to the choice, stops are added as now. The first route
must not come later than now.
- How: the main route is shown as now; the others are searched after it in the background and appear when ready; "Start",
  a change of points or the cross cancels the search. Nothing while guided.
- In the core one variant is ready ("shorter", `RoadRoutingStrategy::DistanceBiased`), 0.5–1 of the main search by the
  core's own comment, 0.5 s against 1.0 s for both on a Mac in T1; "flatter" and "paved" are our settings, one more full
  search each. A variant that differs too little is not shown.
- The screen of the built route stays as it is; new are the pale lines and a small "+4 min" on each (the same sketch).
- A tap near a pale line chooses it, elsewhere it picks a point as now. For fingers on 40 mm the same variants are a list
  in the details, as Apple's Maps on the watch lists its routes.
- First a measurement, no UI: routes of 3, 10 and 30 km on foot and by bicycle; the time of the main one and of each
  variant, where the main one's time goes (maps, search, heights), how often a variant is really different. Release
  build; on the Mac and the emulators only the shares are told, not a watch's seconds. The owner has a Samsung watch only, to
  be checked much later: until then the variants are searched in the background, two at most, and the time is measured
  there first of all.

### M1–M4. From the owner's look at the map (2026-12-27, evening)

M1, M2 and M4 are done and merged into `wearables` (2026-12-28, `db50b4533`); how it works is in `WEARABLES_FEATURES.md`
("Smooth movement", "Ring of scale"). Eight quick "-": 0.02 s at the longest on Apple Watch, 0.04-0.05 s on Wear OS with
the optimised core, 11-13 tiles instead of 25-47 on Apple Watch; table and videos in `reports/h-run/zoom-out/`. The ring
is 52 % of the room, not 60: it touched the open + and - on SE 40. Left: right after a cold start one picture may have
empty squares; a real watch is not checked. Small things for the next change of this code: `interruptTiles` is lost when
it comes before the queue begins (`_isInterrupted` is reset there), up to 0.1 s of tiles nobody needs; `TileCache` on
Wear OS does not go back to 24 tiles once it kept more. M3 when the owner says.

**M1. Zooming out fast is slow.** Measured on an Ultra 49 simulator, from zoom 16, dark, trails on (Gradenegg):

| | tiles drawn | a tile, median / max | the picture stands still |
|---|---|---|---|
| 8 quick taps on "-", the build installed now | 34 | 25 / 72 ms | 0.91 s, then jumps 8 levels at once |
| the same, the core built with -O3 | 33 | 6 / 16 ms | 0.14 s |
| the crown, 20 steps, the build installed now | 20 | 25 / 80 ms | 0.44 s |
| the same, -O3 | 20 | 4 / 15 ms | 0.19 s |

One run each; the Mac was building meanwhile, more so in the first one. Wear OS is not measured.

Two causes. (1) The builds put on the simulators are Debug, the core without optimisation: four times slower a tile.
From now on the builds for a look are built with `GCC_OPTIMIZATION_LEVEL=3` on the command line (same app, same data,
asserts stay); the same is to be found for Wear OS. (2) Ours, and a real watch is several times slower than the Mac, so
it will show there in a release too: every level passed on the way is rendered in full, tiles nobody will see, and
`waitsForFrame` holds the old picture until the last one is whole (up to `frameWaitSeconds`, 1.5 s); by the crown the
frame does not go ahead to the end as it does by the buttons. Both watches have the same logic (`FrameWait` in Kotlin).
A profile of the -O3 build (few samples) shows no single slow place in a tile: half is drawing, half reading and styling
the map. So the gain is in how many tiles are drawn and in what order.
The way, one rule in the core for both watches:
- a cover: one to four coarse tiles, three to five levels up, for the screen as if zoomed out three levels more, drawn
  when the map rests and kept from eviction (MapLibre prefetches four levels up for the same);
- where the screen has empty squares the cover goes first, then the tiles of the level aimed at, from the middle; levels
  only passed by are not drawn, a tile's level is checked before each tile;
- by the crown the frame is composed up to a level ahead, as by the buttons; the hold stays only for a map just opened,
  0.3 s at most;
- Wear OS draws tiles on the thread of the screen, so the picture stands still meanwhile, when dragged too: one tile a
  picture while the map moves; a thread of its own only if that is not enough.
Done when the same runs, three each on both watches, show no still picture over 0.1 s with the optimised core and none
over 0.25 s in Debug, with less than half of the tiles, zooming in and dragging no worse, nothing drawn at rest.

**M2. The ring of scale keeps its size, the number changes** (the owner, 2026-12-27, on a video of another app: the crown
is very smooth, the ring does not jump, the map shrinks smoothly). A ruler under the clock was drawn
(`reports/h-run/scale-bar/scale-bar-sketch.png`) and dropped by him: the ring shows the distance on the map itself. Goes
with M1. Ours jumps because its radius is a round distance: it grows and shrinks from 28 to 80 % of the room and then
steps 2 to 2.5 times. Our note of 2026-12-24 argued for round numbers; the owner's wish goes first.
- One share of the room always (0.6 proposed), the number in two significant digits ("85 m", "340 m", "1.2 km"), at most
  5 % off. The text keeps its one place, below at the right: the route goes up from the position. On the leaned map it
  lies on the ground as before. Shown for the same time.
- The ring and the number change with each picture of the screen, also while a frame of the map is waited for.
- The zoom goes after the crown or the bezel instead of jumping with it: now a step is 0.1 of a level on Apple Watch
  (7 % at once), 0.25 a click on Wear OS (19 %). The crown sets the aim, the shown zoom closes on it as e^(-t/τ), τ some
  0.07 s; at once with Reduce Motion. One rule in the core.

**M3. The map's looks.** There are: light and dark, each usual or "Outdoors", Neon Blue, Roadster; relief and contour
lines, trails as layers. A fresh watch shows the plainest: outdoors and relief are off by default (row of frames:
`reports/h-run/style/looks-now.png`). Proposed: (a) outdoors on by default on the watches, relief on where its data is
there; (b) a fifth look after the owner's photo of another app: pale ground, relief in front, white roads, thin dotted
trails, only our route bright; colors of our own in `data/styles/outdoors/`, as Neon Blue was made.
The same photo is a reference for the compass with a letter: a small dial with ticks, "N" in it, a red mark at the north.

The owner (2026-12-28): (a) yes; (b) no fifth look, he only thought of making the map prettier in general: M5.
(a) is a small change of the defaults for a fresh watch; a choice made before stays.

**M5. A prettier map** (the owner, 2026-12-28: yes, all of it, in all four looks). Drawn with the watch's own renderer on
the Mac, five trial changes, before and after: `reports/h-run/style/map-could-be.png`, `map-could-be-neon-roadster.png`;
the trial's code beside them in `proto/` (a sketch, not to be copied as it is).
1. Trails, on foot and by bicycle alike, under the path, not over it: a wide translucent band of the waymark's color,
   softened, the path's own dashes on it. The owner likes it, "neatly, so that it looks well". Two or three trails on one
   way take turns along one band (`reports/h-run/style/trails-could-be.png`): side by side they blurred on switchbacks. Now they are pure red, blue and yellow in every look, brighter than our own route.
2. From far, zoom 12 and out, no forest tracks and paths: they are a mesh of dashes there. A third of the lines at zoom 11
   (1088 of 3363), a tile 10 % faster on the Mac.
3. Contour lines by rank: each fifth bold with its height, the rest thin and pale; brown on light, sand on dark.
4. One family of icons: a circle, a white symbol, a color by meaning (water, stay, food, nature, transport, sights,
   services), what matters outdoors larger; a peak with its height; house numbers from zoom 18. Now circles, squares and bare
   silhouettes are mixed. Drawn with SF Symbols in the sketch, which are for Apple's systems only: ours need a set of our own
   for both watches, from Maki, Temaki or Pinhead (CC0). Cable car, ferry and the "i" are still the old ones there.
5. Calmer colors: dark green and blue instead of olive and teal in the dark look, its shading lighter, the names brighter;
   less acid green in the light one. Light and dark outdoors are the phone's styles: the watches need their own copies in
   `drules_watch`, as Neon Blue and Roadster have.
Speed: no slower in any of the four places measured. Left to look at: names over the relief in the light look are pale.
Three steps for the coder after O2, each with its sheet for the owner before the merge: M5.1 the defaults of M3 (a), the
trails and the far map; M5.2 contour lines, colors, names; M5.3 the icons. All in the styles and the drawing, nothing in
the map data, so that it suits any maps, the owner's own ones too.

The owner's own maps are a task apart from the watches, taken up later: [MAPS_GENERATOR_PLAN.md](MAPS_GENERATOR_PLAN.md).

**M4. The round trip: no word for the difficulty.** The owner: the bars tell it. The word under "Difficulty" goes on
Apple Watch (`LoopScreen.swift`, the section's header) and after the dot on Wear OS (`gradeTitle` as the title); it stays
for screen readers. With no grade ("Any") all bars are grey: look on a frame that this reads as "any".

### T1. A test asked by the owner (2026-12-26): routes in forests and changing a built route

No code. Routes on trails in a forest that run beside roads, and what the user can do when a route built by a tap
on the map is nearly, but not quite, the wanted one (he knows stops do it; to be checked).
Cases: a target tapped on a trail 20–50 m from a parallel road, on foot and by bicycle (which way is taken, where
the target snaps); a target a little off any way in the forest; start on a trail, target across a road; a trail
that crosses a road; the same with the hiking and cycling layers on. Changing: add a stop on the wanted trail,
move the finish, "from here", remove a stop, the count of taps and screens for each on both watches; whether the
router can give alternatives at all for foot and bicycle (to verify in the core, not assumed); what happens to a
changed route after leaving it and a rebuild. Output: a table with frames, expected against got, and proposals.

### T1 done (2026-12-26): what the test found

Table: `reports/h-run/routes/t1-routes.md`, six sheets beside it. Measured by the watch's core on the Carinthia
map, 120 points on trails with a road 20–50 m beside, and walked on small round Wear, SE 40 and Ultra 49.
- The start is pulled to a way, the finish and the stops are not. A tap exactly on the trail works on foot (119 of
  120); 6 m off towards the road and in 12 of 120 the route comes by another way and goes up to 39 m straight over
  the ground, by bicycle in 68 of 120. That stretch is drawn as the same blue line.
- A stop on the wanted trail helped in 15 of 22 on foot and 18 of 36 by bicycle, often with a detour there and back.
- After every change the map shows the whole route again; a trail cannot be told from a road at that zoom.
- The core has one alternative ("shorter") for foot and bicycle; the phone shows it, the watch does not ask.
- A rebuild keeps the stops; passing a stop by more than 25 m leads back to it; skipping it costs 4 taps.
- The hiking layer: a long press on a colored trail opens the trail's card, which has no "To here".
Proposals (the coder's, by size): 1 finish and stops hold to the way under the finger (core); 2 a stop counts as
passed when it is passed by, "Skip" in the panel; 3 the map does not zoom out after a change; 4 the stretch over
the ground dashed; 5 "another way", up to three as a list; 6 "through this trail"; 7 "To here" in the trail's card.
Taken as bugs and done: 1, 3 and 4. Decided by the owner on 2026-12-27: 2, 5 and 7 as O1–O3, 6 dropped.
Not checked: real watches, the time of a search on them; rebuild and skip on Apple Watch; one bicycle case that
did not finish in 10 minutes (cause unknown).

### U3: the unit of speed on the Apple Watch is long (the owner, 2026-12-26)

Seen by the owner: "km/hour" in place of the short form. Confirmed on today's code: `Measurement<UnitSpeed>.speedUnit`
(`iphone/Watch/WatchApp/NavigationTiles.swift`) asks `MeasurementFormatter` for the medium style, which gives
"km/hour" and "miles/hour" in English, "км/годину" in Ukrainian and whole words in Persian. Wear OS takes the short
`kilometers_per_hour` and `miles_per_hour` from the strings ("km/h", "mph"). To do after F5: the Apple Watch shows the
same short units as Wear OS, from the same strings, in the side panel, the minimal panel and the summary.

### S5: a category's exact name is searched as the category (the owner's yes, 2026-12-26)

Left by F5. A query that is exactly a category's name in the list (in the interface's language or the query's) is
searched as that category, the same way as a tap on it in the list: "Wasser" in German gives water nearby first and
not the town Wasserburg 224 km away; typed "Shelter" gives what the category "Shelter" gives (no bus stop covers).
In `libs/wearable` with tests, the same on both watches. Not taken: Ukrainian names with the English interface.
To do after U3.

### The final run's list closed (2026-12-26)

On `7ca6009d`: F2+F3 fixed (`53954ab6`, turn-around without a course in 9 s by the median, a fast GPS wander called
off the route 14 of 270 times, was 131), F6 fixed (the two pauses differ by a sign on the minimal panel), F5 fixed
(the query's language by its script; S5: a category's exact name is the category; a tap on a category finds places
in all 57 languages, 220 empty pairs of 1425 before), U3 fixed (short units on the Apple Watch). F4 and F8 did not
repeat in 10 and 20 tries (the time there is drawn by watchOS; the ring's first turn may come late after frequent
dimming), F1 and F7 were fixed by later work. Not checked: real watches.
