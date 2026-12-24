# wearable

Application facade for watches: local maps, viewport to tiles, tile rendering, the label cache and
label placement per frame, the route, tracks and bookmarks, routing and guidance. The API that watch
bridges (ObjC++ on watchOS, JNI on Wear OS) call.

Depends on `cpu_render`, `routing`, `storage` (country borders and tree, the terrain grid only),
`terrain`, `indexer`, `platform` and lower layers, and the opening hours part of `editor` (`ui2oh`) and
the Wikipedia texts of `descriptions`. Never on `map` or `drape`.

- `wearable_framework.*`: `WearableFramework`, with the phone's map settings and the place under a tap.
- `tilt.*`: the map leaned back on an outing: the angles, the matrix both watches draw the flat frame through, and
  the position's place.
- `scale_ring.*`: the ring of scale while the user zooms: the meters in a pixel, its round radius with its text, and
  how it fades.
- `user_layer.*`: the route, tracks and bookmarks projected to a frame.
- `route_builder.*`: routes on the watch with `routing::IndexRouter`, along tracks and trails with
  `routing::TrackRouter`, trails of the map data.
- `route_follower.*`: guidance along a route or a track, through its stops, with turn notices for
  haptics.
- `route_generator.*`: round trips of a length, a difficulty and a general direction from a start, where no
  trail fits; distinct variants, each with its direction and shape.
- `power_policy.*`: what the GPS, the compass and the frames may cost for what the user does (the map
  looked at, the wrist down, navigation, a rest, Low Power Mode, heat), and the rest detector.
- `place_search.*`: the phone's search everywhere over the maps on the watch, by a name, an address,
  coordinates or a category.
- `place_info.*`: what the phone's place page tells about a map object (no editing, no address),
  whether it is open now and its week, and its coordinates in the phone's formats.
- `workout_energy.*`: the active energy of a workout the watch does not measure, by published
  equations (Keytel et al. 2005 by the heart rate, ACSM for walking and running, the Compendium of
  Physical Activities for cycling).
- `workout_route.*`: which positions make a workout's way, for its route in Health and its distance.
- `workout_metrics.*`: the metric pages of a workout: the fields, their presets by kind of workout, the
  choices of a field, large type, the pages kept as text, and the live current speed, heart rate zone and
  climbing.
- `route_ahead.*`: what lies ahead on a route: the map's water, toilets, shelters, huts, viewpoints and peaks
  near it, the user's marks, the stops and the finish, ordered along it, with the route's time and the
  profile's climbing to each.
- `phone_route.*`: which of the phone's routes a watch takes, and as what way of travel: on foot and by bicycle only.
- `personal_pace.*`: the user's own time on a route: the router's time on each stretch times the user's
  factor for its grade, learned on the way and kept between routes.
- `voice_notices.*`: the watch's turn notices in the phone's spoken words (data/sound-strings) and units.
- `daylight.*`: whether a way ends in the daylight: the next sunset and the end of civil dusk against the
  arrival, and the time to the sunset.
- `workout_events.*`: what a workout notices on its own: a stop (auto-pause), a lap of a distance or by hand,
  a way back at its start; the length of a workout too short to keep.
- `elevation_profile.*`: the elevation chart of a route or a trail with its ascent and descent, and how hard
  it is in five grades: on foot by the U.S. National Park Service's hiking difficulty rating, by bicycle by
  British Cycling Grading.
- `maps_catalog.*`: maps the watch downloads by itself: countries tree, names, borders, hashes, servers, and
  the terrain blocks of each map (`twm_grid.json`).
- `wearable_tests/`: unit tests.
- `watch_core_bench/`: feasibility benchmark of the core on watchOS.

See [docs/WEARABLES.md](../../docs/WEARABLES.md).
