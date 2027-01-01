# Wearables: what the first full run found, and who fixes it

**Done, kept as history. What is ahead: [WEARABLES_NEXT.md](WEARABLES_NEXT.md).**

Written 2026-12-22 from the first full run on the devices (`reports/full-run/watchos.md`, `wearos.md`, local, with
screenshots; the rows are those of `reports/full-run/scenarios.md`) on Apple Watch SE 40 mm and Ultra 49 mm,
`OM_Wear_small_round` and `OM_Wear_xl_round` with the paired phone. No crash and no lost outing was seen. The rules,
roles and lanes of [WEARABLES_PLAN_C.md](WEARABLES_PLAN_C.md) hold: core first, both watches from one spec, strings
only in `strings.txt`, one commit per item with a test where the logic allows. Branch: `wearables-integration-4`.

Every item is built for both watches even when it was seen on one: the other gets the same behaviour or a line in
the report saying it already has it.

## Lane GUIDE: `guidance`, `route_rebuild`, `route_follower`, `daylight`, the navigators' guidance code

| # | Seen | What to build |
|---|---|---|
| G1 | both: outside the maps a rebuild fails once (`StartPointNotFound`), is never retried, and "could not rebuild" with Try Again never shows (it needs six failures, and outside the maps only the first try starts) | When a rebuild cannot start because the watch has no map at the position, tell it at once and once: "No map here: the route cannot be rebuilt", with Try Again; retry by itself when the position is on a map again or after the usual movement. Tapping the notice must not drop a pin under it |
| G2 | watchOS: joining a trail from the side, the approach holds about a minute, "To the start" grows and "off the track, recalculating" is spoken twice while on the trail; Wear joined at once | One behaviour: on the approach, being inside the route's corridor is never "off"; no off-route prompt on the approach before the route is entered; find why watchOS takes a minute and Wear does not (the join rule is the core's) |
| G3 | watchOS: a 63.6 km trail that passes 1 km away is approached by 85 km on foot to its far start | For a trail or a track (not a route the user built from A to B): when the nearest point of the line is much closer than its start (state the ratio), the approach leads to that point and the route is entered there, forward; the overview says so ("from the nearest point") and offers the start instead. The same on both |
| G4 | watchOS: "Off the route 0 m" for 25 s while standing back on the route | Being back inside the corridor clears the notice at the fix that shows it, also without movement |
| G5 | watchOS: with location off, navigation starts behind the note from the last known position | No start without a position newer than a bound; the note's Continue asks for access or leads to the settings as far as each system allows; the same on both |
| G6 | sunset: watchOS says "arrival in the dark" for an arrival a minute before sunset (the margin state should say "close to sunset"); Wear shows the warning only on the route page, not at the start of navigation nor when it worsens | The two states exactly as the core gives them, shown on both in the same places: the route page, the start of navigation, once again each time it gets worse |
| G7 | watchOS: on the approach the bar's "left" and "time left" count the approach only, "arrival" the whole way | Say which each number is ("to the start" on both numbers), or make all three the whole way; the same on both |
| G8 | both: the first "off the track" is spoken 7 s after Go on the approach; one prompt repeated after 60 s standing | No repeat while the user stands |

## Lane WORKOUT: `workout_session`, `workout_route`, `workout_metrics`, `workout_analysis`, the summary, the Health sessions

| # | Seen | What to build |
|---|---|---|
| W1 | Wear: a walk recorded 169 mi in 4 min when positions came from two sources in turn (the test provider and the emulator's GPS) | Replay that kind of input first (two interleaved sources, older timestamps arriving after newer ones, a speed field without movement): find what passes the filter and close it in the core; on a real watch the fused, GPS and phone sources mix too. Positions older than the last accepted one are dropped; a jump faster than the kind's bound is a gap, not distance |
| W2 | watchOS (the same core): a bus leg at 10 m/s with the GPS on is counted as a walk, with a split of 1:33 /km | A sustained speed above the kind's upper bound (6 m/s on foot, 20 m/s by bicycle) for more than a time you state is a vehicle: not counted, shown as a pause ("in a vehicle" is not needed: the pause is enough), and ended when the speed is back in range for a while. A sprint or a fast descent of a few seconds still counts |
| W3 | watchOS: the road types never add up to the distance (700 m for 630 m; 3.34 km for 2.9 km); they count the way walked while paused and the jumps; the saved track of a 340 m recording is 730 m long | One source for the distance, the splits, the surface, the road types and the saved track: the counted way only. A test that all five agree, with pauses, a gap and a jump inside |
| W4 | Wear: after a kill and Continue the summary's best pace is slower than its average | The best pace over the counted way across a recovery; a test |
| W5 | watchOS, once: a recovered navigation stopped by the user is not saved to Health ("Unable to finish a workout that is not currently ended") | Finish only after the session has ended; a recovered session included; say what Wear does |
| W6 | watchOS: a short workout's top Delete removes at once (the bottom one asks); "keep it or delete it" offers only Delete | Delete always asks once; a short workout offers Keep and Delete side by side at the top; the same on both |
| W7 | Wear: the workout time counts while the first-start permission dialogs are up (0:48 before the first fix) | The workout begins when the last dialog is answered; the same on both |
| W8 | Wear: `SeaLevel` logs a stack trace for every fix without an altitude | No call without an altitude, no trace |
| W9 | watchOS: a trail's "↘ 0 m" and a summary's "climb 0 / descent 0" under a chart that falls 6 m | Say whether it is the 5 m dead band at work; if so leave it and say so |

## Lane MAPS: `wearable_framework`, `maps_catalog`, the downloaders, the map lists

| # | Seen | What to build |
|---|---|---|
| M1 | watchOS: a map that finished downloading while the app was killed is never taken; the full size is offered again | Adopt finished and partial files at launch, as Wear does (its `.part` resumed from the byte) |
| M2 | Wear: with the network cut a download freezes at its percent for minutes with no word; watchOS not testable | "Waiting for the network" on the row while there is none, on both; the cause mapping is the core's |
| M3 | both: the sizes shown leave out what comes with a map (783 MB of terrain for about 400 MB of maps; the first map's card says 57.6 MB while World, WorldCoasts and terrain come too) | The size shown is what will be downloaded and stored, from the core's download set; the free-space refusal already uses it |
| M4 | Wear: the catalog has no "near me" first (watchOS has); the cancel ✕ is about 10 dp; maps are reachable only through Settings | "Near me" first on both; a 48 dp target; "Maps" in the main menu on both (see SCREEN S2) |

## Lane PHONE: the link to the phone

| # | Seen | What to build |
|---|---|---|
| P1 | Wear: "Share My Location" says the phone is not connected while the phone opened its share sheet | Tell success when the phone took it |
| P2 | Wear: dialogs of earlier phone events appear minutes later, one after another, when the app is opened late or on a second watch; the same route sent again does not arrive | An event older than a bound, or not about the phone's current state, is dropped; the newest state wins; a re-send of the same route arrives |
| P3 | both: "Route from phone — Later / Accept" does not say where the route goes | The destination's name and the length in the question |
| P4 | Wear: importing a bookmark list shows nothing on the import screen | A tick or a line when it has arrived, as the maps do |

## Lane SCREEN: the interface audit

The owner asked for it: what sits badly, what is useless, what is unused. Both testers' inventories agree on most of
it. The look may follow each platform; the set of entries, their order and their names are the same on both.

| # | What | Change |
|---|---|---|
| S1 | The workout's controls: on the small Wear watch Pause and Lap are below the fold, Stop sits right under the fields, and a long press on a field lands on Stop | The order on both: Pause / Continue first and largest, then Lap (when laps are on), Stop, Back to start. Pause visible without scrolling on the smallest watch. A gap between the fields and the first control |
| S2 | The menu: eight rows, three a screen; "Routes" means trails and "Workouts" means the history; the two ways to start an outing sit mid-list; Settings is two scrolls away; maps hide in Settings | The order on both: Record (walk / ride), Routes and trails, Search, Bookmarks and tracks, History, Maps, Layers, Share my location, Settings. Names that say what is behind them ("Trails and round trips", "History"), through the strings workflow |
| S3 | Layers: "Subway" is of no use on a hike or a ride; the hiking and cycling toggles are repeated at the top of the trails screen | Remove the subway layer from both watches (the toggle, its drawing in `libs/wearable/subway_layer.*`, its tests and strings). Keep the trail toggles in Layers only |
| S4 | Settings: 20 rows on watchOS, 22 on Wear, seven to eight screens | Remove on both: 3D buildings, Transliteration, and the +/− zoom buttons (the crown zooms; the buttons cover a trail's start on 40 mm and overlap the turn panel and the card's ✕ on Wear). Group the rest under three headers in the same order on both: Map; Outing (auto-pause, laps, confirm stopping, taps, voice, GPS accuracy, max heart rate, routing options); System (units, mobile internet, Health Connect on Wear, version). "Download maps" leaves Settings for the menu's Maps |
| S5 | Search: the phone's city and car order (fuel, parking, RV, bank before water and toilets); on Wear the results are around the map's centre, not the user | The categories of a hiker and a rider first, the same on both: water, toilets, shelter and huts, food, groceries, viewpoints and sights, bicycle shop and repair, pharmacy and hospital, lodging and camping, transport stops; the rest after them. Results around the user when a position is known |
| S6 | Navigation pages: "Ahead" (water, toilets with distance and minutes) is the fifth of seven | Ahead second, right after the first page, on both |
| S7 | The map bar says "Paused" for a manual pause and for auto-pause; "Auto-pause" shows only on the page, behind a scroll on 40 mm | "Auto-pause" and "Paused" told apart on the bar, on both; in Maximum GPS the first seconds of a lost GPS do not say "Paused" |
| S8 | The summary: six to eight screens; on Wear no Done, and it ends in a red Delete at the rim; on watchOS Save for a short workout is six screens down | The same end on both: Done (or Save) first and prominent, View on map, Delete in red that asks once; for a short workout Keep and Delete at the top (W6) |
| S9 | Round trip: the results appear below the button with no sign that anything happened; two results read alike | Scroll to the results and say how many; tell results apart by their direction or the place they go round |
| S10 | Wear: the position button is drawn as a compass and announced "Compass"; nothing says it brings the map back | Its own icon and name on both ("My position"); the compass look only while the map turns with it |
| S11 | Wear: after a kill and Continue the route and the dot are missing until the first fix; watchOS shows them at once | As watchOS: the route and the last journaled position at once |
| S12 | History: old entries named by coordinates; a track named by its date and cut | A name from the place nearest the start, the date as the second line |
| S13 | Wear: a lap taken by hand gives no sign | The lap's banner as on watchOS |
| S14 | Texts: Russian "Избегать паромы" → "паромов", "Темное" → "Тёмное", the recording's "Веломаршруты" → "На велосипеде", "Stop navigation?" for a recording whose route was not restored; the same distance written "1 000 м" and "1 км" in one list; VoiceOver and TalkBack names of the off-route arrow, the pin, the route type buttons | Fixed through the strings workflow; one distance formatter from the core for lists |
| S15 | Larger text and long words (German): menu and settings rows cut on Wear; tile titles cut on 40 mm ("Рассто…", "Высо…") | Titles that fit: shorter strings where the language has them, the tile's title in the smaller style before it is cut. The owner's rule stays: a label is one line that runs, never wraps |
| S16 | The hint "Hold a field to change it" shows only at the end of the page, on watchOS only on the Ultra; the field list offers three choices on Wear | The hint once, under the first page's fields, on both; the same choice of fields on both |

Zoom, as the owner decided (2026-12-22) after the review found that a Wear watch without a crown or a bezel could no
longer zoom out: a double tap on the map toggles between two positions, a close one and an overview, on both watches;
the +/− buttons stay as an optional setting (off by default) for the extremes, placed inside the free area so they
never cover a trail's start, the turn sign or the card's ✕. So S4 removes only 3D buildings and transliteration.

Kept as they are, on purpose: banners that let touches through to the map (the owner's step 10), except that a tap
on a notice must not drop a pin (G1); labels that run instead of wrapping; "Share my location"; "Mobile internet"
and "Bookmark names".

## Not seen in this run, still owed to a device

- watchOS: the whole link to the iPhone (no paired iPhone simulator), Always On and the wrist down, the Action
  button, free space, a resume after a cut network, haptics.
- Both: the compass on watchOS, the barometer with a real sensor, motion data (every "still or moving" branch), the
  back-dated pause in Health, a battery-saving stop (60 s to the pause without motion data).
- Wear OS, not run for time: E3, F7 (Health Connect), an out-and-back route, standing on the destination, GPS loss
  in the Auto and battery-saving modes, most of the largest watch outside C1–C3, D1, E1, E2, F2, F4, G1, G2.
- After the fixes of this document: only the rows they touch are run again, on the smallest and the largest watch.
