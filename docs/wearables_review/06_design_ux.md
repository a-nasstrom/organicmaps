# 06 — Design and UX of the watch apps (watchOS + Wear OS) and their phone parts

Reviewer scope: the SwiftUI views in `iphone/Watch/WatchApp/`, the Compose UI in
`android/wear/src/main/java/app/organicmaps/wear/ui/`, the map's look (`libs/cpu_render`, `libs/wearable/user_layer.cpp`),
the phone hooks (`iphone/Maps/UI/Bookmarks/...`, `android/app/.../BookmarksListFragment.java`), the specs
(`docs/WEARABLES_FEATURES.md`, `docs/WEARABLES_STATUS.md`) and the design boards in `docs/wearables_research/screens/`
(simulator screenshots, Russian UI). Branch `wearables` at 8f941b8e, read on 2026-12-18. Nothing built or run.

Legend: **[V]** checked in the code (path:line given), **[I]** inferred (from docs, screenshots or the lack of a grep hit).
Severity: P0 crash/data loss/wrong guidance, P1 wrong result or big UX/battery cost, P2 quality, P3 nit/idea.

## 1. Summary for Fable

The two apps share one well thought-out interaction model (map first; one thin guidance row at the top; one thin
"what is left" row at the bottom; a menu like the Workout app; metric pages; Always On with no map, only the next step;
Double Tap / double pinch as "the screen's main action"). The weak points are not in the model but in its execution
for **glance at arm's length, in motion, in sunlight**:

1. watchOS status banners put **white text on bright system colors** (orange, yellow, cyan, brown…), several far below
   any contrast floor; Wear OS already fixed this with darker fills and colored icons. (UX-01)
2. The watchOS **Always On turn sign is drawn in the dark panel green** on black, then the system dims it again. Wear
   OS uses bright green. (UX-02)
3. **Numbers that matter sit at the end of a marquee** (off-route distance, sunset time): a 1 s glance may catch the
   text scrolled. (UX-03)
4. **Type is small and fixed**: watchOS nav/metric text is `.system(size:)` (no Dynamic Type), 11–16 pt; Wear OS metric
   values are `labelMedium` (~15 sp) and the whole UI is shrunk 15 % on 192 dp watches. (UX-04, UX-05, UX-12)
5. **Missing workout/navigation states**: no manual Pause on either watch; no "waiting for GPS / GPS lost / location
   denied" state; no download-failure reason or free-space check. (UX-06, UX-07, UX-20)

Parity: Wear OS is ahead of watchOS on several design details (48 dp targets, contrast-safe banners, progressive turn
sign, AOD colors). The next design pass should mostly port Wear OS fixes back to watchOS, not the other way round.

## 2. Design principles we follow (keep them; do not "fix" these)

| # | Principle | Where |
|---|---|---|
| D1 | The map is the home screen; everything else is one level away (menu top-left, position/compass top-right). | `MapScreen.swift:403-419`, `ui/MapScreen.kt:250-290` |
| D2 | One thin guidance row at the top (28 pt / 32 dp) and one thin "left" row at the bottom; the map stays seen on 40 mm. User's taste: "a small, quiet screen". | `NavigationViews.swift:8-50`, `NavigationBars.kt:165-178` |
| D3 | Guidance banners are not controls: touches pass to the map (`allowsHitTesting(false)`). | `NavigationViews.swift:48,79` |
| D4 | Priority of the top row: rerouting > route start > stop reached > wrong way > off route > lap > sunset > place ahead > next turn; sunset/ahead never over a turn closer than 150 m. | `MapScreen.swift:215-251` |
| D5 | Labels never wrap: one line, marquee; Marquee stills in Always On and becomes 3 wrapped lines under Reduce Motion. | `Marquee.swift:1-60`, `ui/*` `.marquee()` |
| D6 | Always On draws no map: only the next step + what is left, light on black, minutes not seconds, redrawn 1 s near a turn/state else 10 s (60 s recording). | `NavigationViews.swift:145-280`, `ui/AlwaysOnScreen.kt` |
| D7 | Nothing relies on a haptic being felt: every guidance state is also on screen and in Always On. | spec "Turn notices" |
| D8 | One main action per screen (Double Tap on watchOS, double pinch / stem button on Wear OS). | `WatchIntents.swift`, `ui/MainAction.kt` |
| D9 | Small round map buttons near the rim at 45°, dark fill + thin light rim, legible on light and dark maps; zoom buttons off by default (crown/bezel zooms). | `ui/MapButtons.kt`, `MapScreen.swift:385-398` |
| D10 | Settings never on the navigation screen; Voice/Repeat removed from it (user's choice). | `NavigationViews.swift:1647` |
| D11 | Values changed by steppers with a visible scale (loop length, difficulty bars), clamped. | `LoopScreen.swift:35-60` |
| D12 | Quiet defaults: laps off, auto-pause off for hikes, no climb shading on lists/markers, "Stop?" confirmation on. | `MapSettings.kt:21-45`, `SettingsScreen.swift` |
| D13 | Position as Google Maps: dot + compass beam (half width = heading error 20–50°), arrow only without compass. | spec "Compass button" |
| D14 | Every string localized (60 languages, tag `apple-watch`), checked on 3 sizes per platform. | `docs/WEARABLES_STATUS.md` |

## 3. What is GOOD (do not touch)

- **Wear OS map buttons**: 32 dp circle centered in a 48 dp target, `Role.Button` + content description
  (`ui/MapButtons.kt:30-47`) — exactly Wear app-quality WO-V2.
- **Wear OS progressive turn**: far from the turn only a small pill (sign + distance) between the top buttons; the full
  row appears within the mode's `closeTurnMeters` or for a few seconds after a notice (`route/Guide.kt:38-45`,
  `NavigationBars.kt:51-110`). Good answer to "thin banners" vs "big when it matters".
- **Wear OS banner palette**: TURN_GREEN 0xFF1F733D, ORANGE 0xFFD97800, RED 0xFFD6332B, LAP 0xFF8A6D00, place banners on
  near-black with the kind's color only on the icon (`NavigationBars.kt:260-272`). Contrast-aware.
- **Wear OS Always On**: bright green turn sign 48 dp, distance in `displayMedium`, clock drawn, pixel shift each
  minute, redraw throttled by `GlanceContent.isDue` (`ui/AlwaysOnScreen.kt:120-235`).
- **Back on Wear OS**: closes the card first; while navigating it opens the route screen instead of leaving the app
  (`ui/MapScreen.kt:88-97`).
- **Long-press ring** (green progress around the finger, 1 s, slop 10 pt) on both: discoverable and cancellable.
- **The shade under the clock** (black 55 %/35 %) keeps the system time readable over a light map.
- **Marquee** implementation (fade edges, 2 s pause, Reduce Motion fallback, a11y label = full text).
- **Status priority and "never over a close turn"** rule (D4).
- **AccessNote sheets** chained (location → Health → motion), one at a time (`MapScreen.swift:61-87`).
- **Haptic vocabulary on watchOS** uses Apple's navigation haptics (`.navigationLeftTurn/.RightTurn/GenericManeuver`),
  distinct `.notification` for places ahead (`Navigator.swift:1237-1249`).

## 4. Findings

### UX-01 — watchOS banners: white text on bright fills fails contrast (P1, high, [V])
- Evidence: `NavigationViews.swift:73-78` `StatusPanel` always `.foregroundStyle(.white)` over `color`; callers
  `MapScreen.swift:216-246` pass `.orange` (rerouting, turn around, sunset), `.yellow.opacity(0.9)` (lap),
  `point.kind.color` (ahead: `.cyan` water, `.orange` peak, `.brown`, `.purple`; `NavigationViews.swift:1476-1487`),
  `.green` (route start, stop reached), `.red` (off route).
- Why: approx. WCAG ratios for white text: yellow ≈1.1:1, cyan ≈1.5:1, orange ≈2.2:1, system green ≈2.0:1,
  red ≈3.6:1. At 13 pt semibold, arm's length and in sun, "Turn around", "Rerouting", the lap and the ahead banner are
  close to unreadable. These are the moments that matter most.
- Fix: port Wear OS's palette (D-colors in `NavigationBars.kt:266-272`): dark fills (≥4.5:1 with white), and for places
  a near-black fill with the kind's color on the icon only. Define it once (`Color.guidance*`) and use it in
  `StatusPanel`, `AlwaysOnScreen.state`, the banners. Check with the system's "Increase Contrast" too.

### UX-02 — watchOS Always On turn sign is dark green on black (P1, high, [V])
- Evidence: `NavigationViews.swift:209-211` `.foregroundStyle(Color.navigationPanel)`;
  `NavigationViews.swift:1740` `navigationPanel = Color(red: 0.12, green: 0.45, blue: 0.24)` (≈3.6:1 on black, before
  watchOS dims Always On further).
- Why: the dimmed screen exists only to show the next turn; its sign is the least visible element on it. Wear OS uses
  `0xFF30D158` (`ui/AlwaysOnScreen.kt:240`).
- Fix: use the bright system green (or white) for the AOD sign and the off-route/wrong-way colors with ≥7:1 on black
  (`#FF453A`, `#FF9F0A` as Wear OS). Keep the dark green only as a fill behind white text.

### UX-03 — critical numbers inside the marquee (P1, high, [V])
- Evidence: watchOS `MapScreen.swift:228-233` `"\(L("watch_off_route")) · \(distance.formatted)"` into `MarqueeText`;
  sunset: `NavigationViews.swift:1449-1453` appends the time; Wear OS `GuidanceStep.kt:43` same concatenation and
  `NavigationBars.kt:145-161` `.marquee()`.
- Why: German "Abseits der Route · 120 m" or Russian "Прибытие после заката · Закат 17:12" overflow 40 mm/192 dp; the
  number scrolls out for most of each cycle. The user glances for ~1 s.
- Fix: split into a fixed, non-scrolling trailing value (distance/time, `fixedSize`) and a marquee label before it —
  as `TurnPanel` already does for the turn distance. Same in the AOD `state(...)` (it uses `minimumScaleFactor`, OK).

### UX-04 — watchOS ignores Dynamic Type on the screens used in motion (P1, high, [V])
- Evidence: fixed `.system(size:)` in `TurnPanel` (17/16/12/11 pt, `NavigationViews.swift:16-40`), `StatusPanel` 13,
  `WorkoutPanel`/`RemainingView` 11–13 (`:119-132`, `:356-370`), `MetricTiles` 11/22 (36 with Large font,
  `:1555-1559`), `AheadRow` 14/11. No `dynamicTypeSize`/`relativeTo:` anywhere (grep). The app's own "Large font"
  setting reaches only the map labels and metric tiles (`MapModel.swift:226-240`, `NavigationViews.swift:1118`).
- Why: users with a larger system text size get the same 11 pt bottom line; Apple's HIG asks watch apps to support
  Dynamic Type; fixed sizes were chosen to fit 40 mm, which is legitimate, but then they must scale with the system.
- Fix: `Font.system(size:weight:design:)` → `.custom`/`relativeTo:` or `@ScaledMetric` for the sizes, cap with
  `.dynamicTypeSize(...DynamicTypeSize.accessibility2)` on the thin rows, and let the row height grow
  (`minHeight` instead of `.frame(height: 28)`). Tie the app's "Large font" to the same scale.

### UX-05 — Wear OS metric values too small; UI shrunk on small watches (P1, medium-high, [V])
- Evidence: `ui/MetricTiles.kt:97-100` value `labelMedium` (~15 sp), title `bodyExtraSmall`; `titleLarge` only with
  Large font. `ui/WearApp.kt:47-57` `ScaledToWatch` multiplies density by `screenWidthDp/227` (0.85 on 192 dp), text
  included.
- Why: a workout value at ~13 sp physical on a 192 dp watch is below what Workout/Garmin use for primary fields
  (30–40 pt). watchOS shows 22 pt for the same tile. Shrinking also pushes 48 dp targets to ~41 dp (UX-08).
- Fix: values in M3 Wear numeral styles (`numeralSmall`/`numeralExtraSmall`, 24–30 sp; `numeralMedium` in one-column
  Large font); titles `labelSmall`. Replace `ScaledToWatch` by M3's own responsive margins
  (`ScreenScaffold`/`TransformingLazyColumn` already adapt) or limit the scale to spacing, not text and touch targets.

### UX-06 — no manual Pause in either app (P1, high, [V])
- Evidence: watchOS `WorkoutSession.pause()` is called only by auto-pause (`Navigator.swift:655`);
  `NavigationControls` offers Stop, Back to start, Lap (`NavigationViews.swift:1639-1700`). Wear OS:
  `NavigationScreen.kt:43-75` Stop, back, lap; `WorkoutClock.pause` only from events.
- Why: Pause is the first control of Apple Workout, Garmin, WorkOutDoors, Komoot recording. With auto-pause off for
  hikes (D12) a café stop inflates time, pace and the personal pace model (`personal_pace` learns from it).
- Fix: Pause/Resume as the first control on both (watchOS: Action+side button pause comes for free with
  `HKWorkoutSession`; spec `WEARABLES_FEATURES.md:660` says it was skipped because no pause existed). Show "Paused" in
  the bottom row (already exists for auto-pause) and keep guidance running.

### UX-07 — no GPS states: acquiring, lost, denied (P1, medium-high, [V] by absence)
- Evidence: no "searching/lost/old fix" state in `MapModel.swift`, `MapScreen.swift`, `ui/MapScreen.kt`,
  `map/MapModel.kt` (grep for stale/lost/age/no-fix: none). Starting a route without a fix ends in a modal
  `current_location_unknown_error_title` (`Navigator.swift:477`, Wear `route/Navigator.kt:509`). Location denied:
  watchOS asks once (`MapModel.swift:411`), Wear OS once (`MapActivity.kt:79-83`, `KEY_LOCATION_ANSWERED`); after a "no"
  nothing in the app says why there is no dot or how to fix it.
- Why: the most common outdoor failure (forest, canyon, first fix after launch) is invisible; guidance silently
  freezes with the last distance. Apple Workout shows a GPS state before start, Garmin "Acquiring GPS"/"Signal lost".
- Fix: a small state in the position button (outlined/grey dot, pulsing while acquiring; position dot grey when the
  fix is older than ~10 s / accuracy > 50 m), a thin status row "Waiting for GPS…" instead of the modal (start the
  navigation when the fix arrives), and a "Location off — open Settings" card when denied (watchOS cannot open
  Settings; say where). Same strings for both.

### UX-08 — touch targets below platform minimums (P2, high, [V])
- watchOS (HIG ≥ 44 pt on 44-49 mm; ~38 pt absolute floor on 40 mm): zoom buttons 32×32 with no larger hit shape
  (`MapScreen.swift:385-397`), card close 28×28 (`PlaceScreen.swift:459-468`, `MapScreen.swift:474-483`), trail flip
  22×30 `.plain` (`NavigationViews.swift:1821-1831`).
- Wear OS (48 dp): route-building "Cancel" is text + 6 dp padding (~26 dp, `RouteBars.kt:60-66`); rim buttons 42 dp
  (`RouteBars.kt:158`); everything × 0.85 on 192 dp (UX-05).
- Fix: keep the small visual circles (D9) but give them a 44 pt / 48 dp hit area (`.contentShape(Rect().inset(-6))`
  / `Modifier.size(48.dp)` around the visual), as Wear's `MapButton` does.

### UX-09 — accidental taps on the map during a workout (P2, medium, [V])
- Evidence: a single tap drops a pin anywhere (`MapScreen.swift:147-156`, Wear `MapTouchHandler.onTap → dropPin`);
  while navigating the selection replaces the bottom row with `PlaceButtons` (`MapScreen.swift:345-347`).
- Why: rain, sleeves and jackets tap the screen; the "what is left" row disappears behind a place card.
  No Water Lock / touch lock offered.
- Fix: while a workout runs, require the long tap (ring) to select; single tap only wakes/recenters. Offer
  `WKInterfaceDevice.enableWaterLock()` on watchOS (menu or metrics controls), and Wear OS "touch lock" (ignore touches,
  stem button unlocks).

### UX-10 — haptic vocabulary gaps (P2, high, [V])
- Wear OS `TurnTaps.attention()` = APPROACHING pattern (`route/TurnTaps.kt:39-40,63`): a place ahead feels exactly like
  "a turn is coming"; watchOS distinguishes them (`.click` vs `.notification`).
- Off-route, wrong-way and route-start taps are silenced by the "Taps before turns" setting on both
  (`Navigator.swift:1254` guard; `TurnTaps.kt:19-35` via `play`). Off-route is a safety cue, not a turn cue.
- Wear patterns have no amplitudes (`createWaveform(pattern, -1)`), so intensity cannot be used to tell
  "light approaching" from "turn"; only rhythm.
- Fix: separate "Turn taps" from "Alerts" (off route / wrong way always on unless the user turns alerts off); give the
  ahead tap its own pattern on Wear (e.g. 2×30 ms soft); use `createWaveform(timings, amplitudes)` where
  `hasAmplitudeControl()`. Document the vocabulary in one table in the spec (both platforms side by side).

### UX-11 — the turn row is small for a glance in motion; platforms differ (P2, medium, [V])
- Evidence: watchOS row is always the full 28 pt row, distance 16 pt (`NavigationViews.swift:13-49`); Wear OS shows a
  26 dp pill far away and the full row near (good, see §3).
- Why: Apple Workout/Maps on watch, Google Maps Wear and Garmin enlarge the next maneuver as it nears (Garmin pops a
  full-screen turn). The user's reference screenshot (2026-12-14) shows a bold pill near the turn and three big chips.
- Fix (respects D2): port Wear's two states to watchOS; inside the turn-notice lead (≈10 s, 30–50 m on foot) grow the
  row to two lines (sign 28 pt + distance 22 pt) for those seconds only. Keep the thin row otherwise.

### UX-12 — bottom row at 11 pt (P2, medium, [V])
- `RemainingView` and `WorkoutPanel` use 11 pt with 13 pt for one value, `minimumScaleFactor(0.7)` →
  down to ~8 pt on 40 mm (`NavigationViews.swift:109-135,305-372`). Wear `LensDistance` titleSmall/bodySmall.
- Fix: one value large (distance left, 15–17 pt), the rest small; drop the heart rate before scaling below 11 pt
  (`ViewThatFits` already orders this).

### UX-13 — color-only encodings; red/green (P2, high, [V])
- Grade colors green → yellow-green → yellow → orange → red (`NavigationViews.swift:812`) carry the difficulty in loop
  rows (`LoopScreen.swift:181-188`, only the outline color) and the elevation chart; deuteranopes (~5 % of men) see
  green/orange/red alike. Heart-rate zones add the zone number (fine). Splits mark the fastest by orange only.
- Fix: add the grade number/bars (the `GradeScale` already exists) to each loop row; use a CVD-safe ramp (e.g.
  blue → yellow → magenta) or vary lightness strongly; label the best split with a symbol.

### UX-14 — "km/h" not localized in the watchOS summary (P2, high, [V])
- `WorkoutSummary.swift:466` `UnitSpeed.kilometersPerHour.symbol` → always "km/h" (Russian screenshot shows
  "Скорость, km/h"). Use `MeasurementFormatter`/`Measurement.FormatStyle` unit-only output or a string from
  `data/strings`. Check Wear `WorkoutCharts.kt:109` header for the same.

### UX-15 — accessibility: turn signs and the map are mute (P2, high, [V])
- Wear turn/status icons `contentDescription = null` (`NavigationBars.kt:100,124,135,156`; ~70 such in `ui/`), so
  TalkBack says "300 m Main Street" without "turn left". watchOS `Image(systemName: details.turn.systemImage)` gets
  the SF Symbol's generic name; zoom buttons have no label (`MapScreen.swift:385`); the menu button has none.
  The map has no accessibility summary on either.
- Fix: a localized turn name per `Turn` (the phone has `TurnsDirection` strings) as label of the sign; combine the row
  into one element ("Turn left in 300 m onto Main Street"); `accessibilityLabel` on zoom/menu; a map element whose
  value is "You are on X, heading N, next turn …". Post an announcement (watchOS `AccessibilityNotification`, Wear
  `liveRegion`) on state changes when VoiceOver/TalkBack runs.

### UX-16 — Wear OS fixed-height rows with sp text clip at large font (P2, medium, [I])
- `PANEL_HEIGHT = 32.dp`, `SIGN_HEIGHT = 26.dp` with `titleMedium`/`labelMedium` (`NavigationBars.kt:183-197,257-262`).
  At font scale 1.3+ the text exceeds the row. Use `heightIn(min = …)`; test with `adb shell settings put system
  font_scale 1.3`.

### UX-17 — the map style is the phone's, unchanged (P2, medium, [V]+[I])
- Evidence: `cpu_render` draws the phone's `drules` at the device scale (`tile_renderer.cpp:106-130`,
  `kMinFontSizePx = 8`), no watch style in `data/styles` (`git diff 328293b3 wearables -- data/styles` is empty).
  The overview board shows dense labels, red dashed hiking routes dominating the outdoors style, labels under the
  clock and the buttons ("labels out of the clock area" is still "Left" in the roadmap).
- Why: at 1.6–2 in and in motion, the phone's POI density and 1–2 px paths are noise; the route must win.
- Fix (staged): (1) label exclusion rects for the clock, the 4 corner buttons and the top/bottom rows in
  `OverlayPlacer`; (2) a watch "glance" tweak layer: fewer POI classes, paths/tracks +50 % width at z15–17, hiking
  route overlays at 50 % opacity when a route is shown; (3) only then a separate style. Do not fork the full MapCSS.

### UX-18 — position dot and route line are the same blue (P2, high, [V])
- Dot `#1E96F0` radius 6 pt, 2 pt white ring, no shadow (`MapScreen.swift:592-627`); route `#2F7CF6` 4 px × scale with
  white outline (`libs/wearable/user_layer.cpp:31,63`). While navigating the dot sits on the route.
- Fix: as Google: a 1–1.5 pt dark shadow/halo under the white ring, or a darker dot (`#1A73E8`) on a lighter route;
  check both on light and dark maps. Same on Wear `PositionPainter.kt`.

### UX-19 — the passed part of the route is not distinguished (P2, medium, [I])
- `UserLayer::SetRoute` takes one polyline; no passed/remaining split found in `user_layer.cpp`. On out-and-back
  and lollipop routes the user cannot tell the done side; chevrons help only at z ≥ 15.
- Fix: draw the passed part grey (or trimmed) from the follower's matched distance. Settle first (open question Q3).

### UX-20 — downloads: no free-space check, no reason on failure, delete without confirm (P2, medium, [V] by absence)
- No storage check in `MapDownloader.swift`, `maps/MapDownloadWorker.kt` (grep: none); failure shows
  `downloader_status_failed` only (`ListScreens.swift:243`, `MapsScreens.kt:353`). watchOS deletes a map by swipe with
  no confirmation (`ListScreens.swift:194-200`, full swipe deletes at once).
- Fix: show size vs free space before download, reasons (no Wi-Fi/no space/server), and confirm delete (Wear has a
  dialog? check Q5).

### UX-21 — metric screens differ by platform; Stop placement (P2, medium, [V])
- watchOS: pages of 4 tiles, swipe/crown, controls last (spec). Wear OS: one scrolling list with **Stop directly under
  the first four tiles**, then back/lap/ahead/more fields/charts (`NavigationScreen.kt:43-75`).
- Why: a scroll fling with a wet finger lands on Stop (confirmation is on by default, so P2 not P1). Wear OS
  guidelines and Pixel/Fitbit Exercise use vertical pages for metrics and a separate controls page.
- Fix: Wear `VerticalPager` (M3 `VerticalPagerScaffold`) with the same page model as watchOS (core
  `GetDefaultPages` already gives pages), controls on the first page left/last page, as each platform's workout app.

### UX-22 — icon-only route actions on the place card (P2, medium, [V])
- From here / Add stop / To here are icons only (`PlaceScreen.swift:520-580`; board `place_card_buttons.png`
  explores 5 variants). First use is guesswork; the "via" icon is not a known convention.
- Fix: keep the icons, add a one-time caption row under them the first 3 times (or on long press), and use the
  phone's icons where they exist. Wear OS shows gesture hints already (`MainAction.Hint`); watchOS has no onboarding.

### UX-23 — onboarding thin; empty states inconsistent (P2, medium, [V])
- First launch = location sheet, then a map with "No downloaded maps" (`MapScreen.swift:495-512`). No word on what the
  app does, that maps can come from the phone (`PhoneMapsScreen` exists), that long tap selects, or that the crown zooms.
- Fix: a 2–3 card first-run (maps: from phone / download; tap vs long tap; Double Tap/pinch); the no-maps hint should
  offer "From iPhone/phone" first when the phone has maps.

### UX-24 — phone side is minimal and silent on failure (P2, high, [V])
- iOS `BookmarksListPresenter.swift` and Android `BookmarksListFragment.java` add "Send to watch"; a toast only on
  success; nothing on failure (watch unreachable). No phone screen for the watch (maps on watch, storage, the watch's
  settings, install status).
- Fix: failure toast ("Watch not reachable — opens next time" when queued); a "Watch" section in phone settings for the
  future standalone product (step 13/15 territory).

### UX-25 — no watchOS app icon (P2 → release blocker, high, [V])
- No `.appiconset` under `iphone/Watch/` (only 4 imagesets in `WatchApp/Assets.xcassets`); roadmap lists "app icon"
  as Left. The Workout-app intent list and Smart Stack will show a blank icon.

### UX-26 — "Auto" appearance gives a light map by day (P2, medium, [I])
- `MapModel.swift:390` default `.auto` follows the sun; Wear the same (`MapSettings.kt:23`). A light full-screen map
  on OLED costs much more power than the dark one and clashes with the black system UI; it is better in direct sun.
- Fix: decide with the battery reviewer: e.g. dark during workouts unless the user chose Light, or a "high contrast"
  light variant only when ambient light is high. Keep the user's explicit choice.

### UX-27 — settings labels wrap on watchOS (P3, high, [V])
- `Toggle(L("…"), isOn:)` in `SettingsScreen.swift:47-72` uses plain wrapping text ("Vibration vor dem Abbiegen"),
  against D5; pickers already use `Picker(marquee:)`. Add a `Toggle(marquee:)` helper.

### UX-28 — crown haptic density differs (P3, high, [V])
- watchOS `digitalCrownRotation(... by: 0.1, isHapticFeedbackEnabled: true)` (`MapScreen.swift:168-169`) ticks every
  0.1 zoom; Wear ticks every 0.5 (`ui/MapScreen.kt:70-74`). Align on 0.5 (or integer zooms) for a calmer crown.

### UX-29 — menu order puts Layers first (P3, low, [V])
- `ListScreens.swift` MenuScreen: [stop/phone route], Layers, Search, Routes, Bookmarks, Record, Workouts, Share,
  Settings. For an outdoor app the start actions (Search/Navigate, Routes & round trip, Record) are the 80 % path.
  The user asked for "a menu like Apple's Workout app": the Workout app leads with what to start. Suggest:
  Search, Routes, Record, My places, Workouts, Layers, Share, Settings.

### UX-30 — round-trip results lack what decides a choice (P3, medium, [V])
- Rows: outline (own scale), length, ascent (`LoopScreen.swift:181-190`); no time at the user's pace, no named
  street/peak, grade by color only (UX-13). Known: shapes look alike. Add time (personal pace exists), the grade
  number, one "via" name, and draw all outlines at one scale.

## 5. Per-screen table

| Screen | watchOS (file) | Wear OS (file) | Hierarchy / glance | Findings |
|---|---|---|---|---|
| Map, idle | `MapScreen.swift` | `ui/MapScreen.kt` | Good: map first, 2 corner buttons, shade under clock | UX-08, 09, 17, 18, 23 |
| Map, navigating | `MapScreen` + `TurnPanel`, `RemainingView` | `NavigationBars.kt`, `BottomLens.kt` | Top row too small on watchOS; Wear better (pill → row) | UX-01, 03, 04, 11, 12, 18, 19 |
| Guidance states | `StatusPanel` | `GuidancePanel` | Priority logic good; watchOS contrast bad | UX-01, 03, 10 |
| Always On | `AlwaysOnScreen` (NavigationViews) | `ui/AlwaysOnScreen.kt` | Concept excellent; watchOS sign too dark | UX-02 |
| Metric pages | `NavigationStatsScreen`, `MetricTiles` | `NavigationScreen.kt`, `MetricTiles.kt` | watchOS pages good; Wear list + small values | UX-04, 05, 06, 21 |
| Ahead | `AheadScreen`, `AheadRow` | `AheadScreen.kt` | Fixed-height rows that never scroll — good | UX-01 (banner), 10 |
| Place card / page | `PlaceScreen.swift` | `PlaceScreen.kt`, `PlaceButtons.kt` | Icon-only actions | UX-08, 22 |
| Route preview / overview | `RoutePreview`, `RouteOverviewScreen` | `RouteBars.kt`, `RouteScreens.kt` | Clear (time big, distance secondary) | UX-08 (Wear cancel) |
| Round trip setup | `LoopScreen.swift` | `ui/LoopScreen.kt` | Steppers with scale — good | UX-13, 30 |
| Workout summary | `WorkoutSummary.swift` | `SummaryScreens.kt` | Rich, Workout-like | UX-13, 14 |
| Menu | `ListScreens.swift` MenuScreen | `ListScreens.kt` | Marquee rows | UX-29 |
| Settings | `SettingsScreen.swift` | `ListScreens.kt` SettingsScreen | Same order on both | UX-10 (alerts), 27 |
| Downloads / maps | `ListScreens.swift` MapsScreen, `MapDownloader.swift` | `MapsScreens.kt` | Sizes shown; failures mute | UX-20 |
| Permissions | `AccessNote` sheets | `AccessNoteScreen` | Asked once, no recovery | UX-07 |
| Phone hooks | `BookmarksListPresenter.swift` | `BookmarksListFragment.java` | Single menu item | UX-24 |

## 6. Platform fit: where each should follow its own guidelines

| Topic | watchOS (HIG) | Wear OS (M3 Expressive) | Today |
|---|---|---|---|
| Lists | `List`, nav bar title, crown scroll | `TransformingLazyColumn` + `ScreenScaffold`, edge-hugging `EdgeButton` for the primary action | Both right. Wear could use `EdgeButton` for Start/Find on overview/loop screens. |
| Primary action | Double Tap (`handGestureShortcut`) | double pinch / stem key | Both done (D8). |
| Metrics | vertical pages (Workout) | vertical pager | Wear diverges (UX-21). |
| Dialogs | `confirmationDialog` | `AlertDialog` with Confirm/Dismiss | Both right. |
| Back | swipe from edge / nav back | swipe-to-dismiss; map is root | Wear: pan near the left edge may fight swipe-to-dismiss on the map root? (Q6) |
| Time | system clock in the bar | `TimeText` (curved) via `AppScaffold` | OK. |
| Type | Dynamic Type | sp + font scale; numeral styles | watchOS misses it (UX-04); Wear misses numerals (UX-05). |

## 7. Competitor notes (from general knowledge, not verified this session)

| App | Takeaway for us |
|---|---|
| Apple Workout | Pause first; GPS state before start; 1 hero metric + 3–4 smaller; controls page by swipe; Water Lock. → UX-06, 07, 09 |
| WorkOutDoors | Dark vector map by default; user-configurable data fields over the map; big route line; breadcrumb of the done way. → UX-19, 26 |
| Garmin (Fenix/Edge) | Full-screen turn pop-up near a turn; "Course" off-course alert always on; GPS acquiring screen; button lock. → UX-10, 11 |
| Komoot (watch) | Only the next instruction and distance, big; map optional. Confirms D2/D6 for AOD. |
| Google Maps Wear | Dot + beam (adopted); next maneuver huge in ambient; route lighter than the dot. → UX-18 |
| Footpath | Drawing/redrawing routes by finger on phone, watch shows distance to the route line — inspiration for the round-trip editor later. |

## 8. Open questions (settle with a targeted read)

- Q1: Does watchOS place any app text over the system clock in Always On (the AOD top padding 44 pt is fixed,
  `NavigationViews.swift:166`)? Check on Ultra 49 mm where the clock sits lower; compare with `safeAreaInsets`.
- Q2: Wear `RouteBars.kt:30-160` and `PlaceButtons.kt`: do the rim buttons stay ≥ 48 dp at 192 dp after
  `ScaledToWatch`? Compute from `RIM_BUTTON` × 0.846.
- Q3: Is the route trimmed/greyed behind the user anywhere other than `user_layer.cpp`? Read
  `iphone/Watch/WatchApp/Navigator.swift` (where it calls `setRouteLatLons`) and Wear `map/MapRenderer.kt`.
- Q4: Wear `WorkoutCharts.kt:109`: is the speed unit in the chart header localized (compare UX-14)?
- Q5: Wear `MapsScreens.kt` delete flow: confirmation dialog or not?
- Q6: Wear map root: does a pan starting at the left edge trigger `SwipeDismissableNavHost` dismissal of the MAP
  destination (it is the start destination, so probably the app's exit)? Check `ui/WearApp.kt:89` and
  `map/MapSurfaceView.kt` touch handling.
- Q7: The watchOS bottom bar is a `ToolbarItemGroup(.bottomBar)`; does the system give its buttons ≥ 44 pt and does
  `RemainingView` as a `.plain` button keep its whole width tappable (`MapScreen.swift:349-360`)?
- Q8: Heart-rate zone colors (`WorkoutSession.color(ofHeartRate:)`) and Wear `Metric.Tone` colors: CVD-safe?
  Read both and compare with the zone number placement on the summary.
