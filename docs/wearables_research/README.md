# Wearables: research notes

The studies made for the watch apps (December 2026), kept as written: in Russian, with their sources. Each
report is a synthesis; `notes/` holds the researchers' raw notes behind it. Where a report names a notes
folder by its Russian title, it is the one listed beside it below. Marks in the texts: "[не проверено]",
"[не подтверждено]" (not verified), "[анекдотично]" (forums only), "[наш выбор]" (our own choice).

The rules and formulas taken from them are in [WEARABLES_REFERENCES.md](../WEARABLES_REFERENCES.md) and
the specs of what was built in [WEARABLES_FEATURES.md](../WEARABLES_FEATURES.md); what is left is in
[WEARABLES_STATUS.md](../WEARABLES_STATUS.md).

| Report | Notes | What it concluded | What was taken, what is left |
|---|---|---|---|
| [power.md](power.md) (Energy efficiency of maps on Apple Watch) | `notes/power/` | The battery goes on three "always on" modes, not on drawing: GPS at best accuracy from launch, a continuous compass stream, frames nobody sees (wrist down, Always On) | Taken: the power policy (5 m filter, coarse 20 m when standing, GPS modes), the heading filter, frames moved by the compositor, Always On without the map. Left: measuring on a real watch |
| [map_engines.md](map_engines.md) (Map engines for watches compared, 2026-12-08) | `notes/power/open_source_engines.md` | Where our CPU renderer spends time, and what mapsforge/VTM, MapLibre, Tangram, libosmscout do instead (tile caches, label placement periods, collision indexes) | Partly taken (tile cache, neighbouring zooms shown while drawing). Left: see the report's list against [WEARABLES.md](../WEARABLES.md) "Roadmap" (curved road names, shields, labels out of the clock area, drawing while dragging) |
| [ferrostar.md](ferrostar.md) | `notes/off_route/mapbox_maplibre_ferrostar.md` | Do not take Ferrostar's core: our follower does the same. Take four ideas | Taken: GPS simulation and whole-route tests, rebuild guards (50 m, pauses, a new route dropped if back on the old one), the accuracy gate, arrival by straight distance. Left: move the rebuild policy from `Navigator.swift` into the C++ core before Wear OS needs it |
| [valhalla.md](valhalla.md) | — | Valhalla is a server design (tile cache per thread, protobuf); our router already works the same way (bidirectional A*, heights in the weight); a few ideas worth borrowing | Ideas only; none built yet. Check them before routing changes |
| [garmin.md](garmin.md) (Garmin's experience for watch navigation) | `notes/garmin/` | Take Garmin's calculations, not its screens: personal time by grade, ClimbPro's idea, Up Ahead, round trips, battery forecast | Taken: personal pace (step 7), Ahead (step 6), round trips with a direction (step 12), auto-pause and laps (step 11). ClimbPro tried and dropped by the user (689a40c). Left: battery forecast (step 14) |
| [watch_workouts_with_a_map.md](watch_workouts_with_a_map.md) (Watch workouts with a map: what users value) | `notes/watch_workouts_with_a_map/` | Users want reliable basics: the route on the wrist, trustworthy off-route alerts, which way at junctions, no phone; what WorkOutDoors, Footpath, Gaia, komoot, Strava, Garmin, Apple do | The prioritized list became [WEARABLES_PLAN.md](../WEARABLES_PLAN.md) steps 1–17 |
| [neon_side.md](neon_side.md) | [Neon Blue](screens/popka_neon_blue.png) and [Roadster](screens/popka_roadster.png) | Two offline cycling views planned in [stage H](../WEARABLES_PLAN.md#h-neon-blue-and-roadster-on-the-wrist). |
| [gps_between_fixes.md](gps_between_fixes.md) | [Sources](../WEARABLES_REFERENCES.md#walking-between-gps-fixes) | Wrist navigation research, Breadcrumb Trek replay and PopkaStudio marker motion. [Stage I](../WEARABLES_PLAN.md#i-walking-between-gps-fixes) will compare step estimates, route matching and adaptive GPS on both watches. |
| [navigation_wrist_down.md](navigation_wrist_down.md) (Navigation with the wrist down, 2026-12-22) | — | The phone navigates well by dense fixes, not by smart processing: nothing to port for saving the GPS. What still wakes the watches with the wrist down, a GPS schedule by the distance to the next fork, steps before wrist heading, experiments E0–E8 with their decisions | Nothing built. First: a power log in the journal and baseline runs on real watches |
| [own_maps.md](own_maps.md) (Own maps: what is open and what is missing, 2026-12-28) | [Found code](own_maps_refs/README.md) | Ready files may be kept with attribution; the public generator writes neither trails nor terrain, an early terrain packer is in the history | Nothing yet: a task of its own, [MAPS_GENERATOR_PLAN.md](../MAPS_GENERATOR_PLAN.md) |
| [own_maps_data.md](own_maps_data.md) (Own maps: heights, trails and serving, 2026-12-28) | — | Ready files need no new code to be served; trails are in OSM and only their writer is missing; heights from Sonny, GEDTM30 or Copernicus; Drive behind a small server works, object storage suits a public app better | Trails in the generator and `tools/terrain_generator`, tried on Slovenia; hosting is put off: [MAPS_GENERATOR_PLAN.md](../MAPS_GENERATOR_PLAN.md) |
| — | `notes/off_route/` | How OsmAnd, Organic Maps, GraphHopper, Mapbox, MapLibre, Ferrostar decide "off the route", smooth GPS, alert hikers | Step 2 (off-route alerts that can be trusted) |
| — | `notes/always_on/` | How navigators behave in Always On and ambient mode | Always On without the map (after step 2) |

`screens/`: design boards of the watch app made in the simulator (December 2026): the app's overview,
variants of the place card's buttons, the compass button and map marks, heart rate zones. Also
`position_look_and_way.png`, the user's example of a map app's position mark, for step 19 of the plan.
