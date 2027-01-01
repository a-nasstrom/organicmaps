# Wearables: what is ahead

Only what is not done yet, in its order; renewed on 2027-01-02. What is done is not repeated here: how it works is in
[WEARABLES_FEATURES.md](WEARABLES_FEATURES.md), how it was decided and checked in the plans of its time
([WEARABLES_PLAN_H.md](WEARABLES_PLAN_H.md), [WEARABLES_PLAN_D.md](WEARABLES_PLAN_D.md),
[WEARABLES_PLAN_C.md](WEARABLES_PLAN_C.md)). A finished item leaves this page for those.

The aim (the owner, 2026-12-29): first the watches, ideal in functions, design and speed. Later the main phone app takes their design
and works with the owner's own maps. The phone's screens are not touched until the owner says so.

## 1. Now: own maps

In small pieces, one coder, each piece compared with the ready maps: [MAPS_GENERATOR_PLAN.md](MAPS_GENERATOR_PLAN.md), "Taken up
again". Slovenia, Carinthia and Montenegro are built; the first gaps of the generator are being closed. Then, in this order: depths
of the sea; heights, peaks and contour lines, with tunnels and bridges; trails; borders and the routes over them; search; the time of a build;
a run on both watches and the phone. Then Hawaii and western Ecuador (a download to be asked for).

**The apps stay on the ready maps of Organic Maps until the release, even when this work is fully done** (the owner, 2027-01-02).

## 2. Then: the structure of the code

The owner, 2027-01-02: after the maps, before the stores. Nothing changes for the user.

1. **Apple Watch, the two largest files.** `MapModel.swift` (3316 lines) and `Navigator.swift` (3251) hold one class each of some 3000
   lines. Split by what they already have as parts: settings, choosing a point, what lies over the map, the route and the
   library, map files, drawing and smooth movement; for the navigation the guidance, the cards, auto-pause and laps, the
   recovery after a kill, what is ahead. On Wear OS the same parts are files of their own (`map/`, `route/`): the names alike on both.
   Where a part has its own state, a type of its own; an extension in another file only where it has none.
2. **Folders in `iphone/Watch/WatchApp`**, 49 sources in one now: as on Wear OS (`ui`, `map`, `route`, `library`, `maps`, `glance`). The project
   file, the scripts and the links of the docs follow.
3. **`libs/wearable`**, some 100 files in one folder: look whether folders make it clearer; not if it only moves files.
4. **The plans of finished stages** (`WEARABLES_PLAN_C`, `_D`, `_H`, `WEARABLES_RUN_FIXES`) to `docs/wearables_archive/`, with the links to them in
   the docs and in the sources of `libs/wearable`.

One piece at a time, moving apart from changing, a commit for each. Done when all tests and both builds of each watch pass, the
measurements of the speed pass are no worse, and the main screens of both watches are walked through: the map, a route, an outing, a kill and
"Continue", the lists.

## 3. Before the stores

[WEARABLES_RELEASE.md](WEARABLES_RELEASE.md): own ids and team, the icon of the Apple Watch app (sketches first), the one check of everything,
the description, the signed releases. The owner will ask for help with the upload.

## 4. Waits for a real watch

- **Samsung:** the check of everything; the taps, the battery with the wrist down, the heart rate and the steps; whether positions come in
  batches (8.4); a pair with a Samsung phone app for "Show on watch".
- **One recorded ride by bicycle with 20-30 turns, two or three passed on purpose:** the rule for a missed turn is fitted to it (8.5).
- **An Apple Watch, when there is one:** navigation without the Health workout (8.2), by
  [navigation_without_health.md](wearables_research/navigation_without_health.md); the tile of the iPhone's navigation.

The numbers are of item 8 of [WEARABLES_PLAN_H.md](WEARABLES_PLAN_H.md).

## 5. Put off, only on the owner's word

- The way between GPS fixes by the sensors, a rarer GPS: [gps_between_fixes.md](wearables_research/gps_between_fixes.md),
  [navigation_wrist_down.md](wearables_research/navigation_wrist_down.md).
- Beside another workout app (step 16), the workout on the iPhone (15), safety without a server (17), the workout's analysis (18):
  [WEARABLES_PLAN.md](WEARABLES_PLAN.md).
- Hosting of the maps, and with it new maps without an update of the app (G5, G6 of [MAPS_GENERATOR_PLAN.md](MAPS_GENERATOR_PLAN.md)).
- The phone app in the design of the watches.
- The outing's controls as one group of buttons (L4); the wheel as one component for numbers and texts (L8).

## 6. Small things known and left

- In Arabic, Hebrew and Persian a long Latin name on Apple Watch stands with its end first; the minus of a height and the "+4" of another
  way stand on the wrong side of the number.
- "Surface" over the bar of a route has 16 languages (`type.psurface`), our own `watch_loop_surface` has all.
- A Debug build may stop at an old ASSERT of `turns_generator.cpp` while round trips are looked for (seen once).
- A track recorded in a bus in batches: the climb goes back to when the batch came, not to the boarding.

## 7. Decided against, not to be proposed again

The forecast of the battery; a carried load; undo after deleting; pages of an outing in a loop; zoom by two fingers on Wear OS; a pale look of
the map; a quicker notice of a missed turn on foot; "avoid unpaved" on foot on the watches.
