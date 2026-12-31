# Watch

Organic Maps for Apple Watch: a watchOS app (watchOS 10+) that draws offline maps on the watch with
the CPU renderer from `libs/cpu_render`, builds routes on the watch and works with the iPhone app.
It runs without the phone once maps are on the watch. Where the work stands and what is left:
[docs/WEARABLES_STATUS.md](../../docs/WEARABLES_STATUS.md).

- `Watch.xcodeproj`: the `OMapsWatch` scheme in `xcode/omim.xcworkspace`. It references the core
  library projects in `xcode/` and builds them for the watch.
- `WatchApp/`: SwiftUI app.
  - Zoomed out, the regions of the maps on the watch are shown filled, and a tap on a country opens
    its maps, to download one or all ("Download All" with the size of those not on the watch); zoomed in
    where the watch has no map, as the phone offers the country seen, a card gives the region, its
    size and Download.
  - Map: drag to pan, Digital Crown, double tap and optional "+" and "-" buttons to zoom, the user's
    position as a dot with a small triangle at its rim where the watch looks by its compass (navigating
    and moving, the arrow of the way in its place), and a button to follow it, bookmarks, tracks and the route. A tap drops a pin right there, the map
    staying as it is, and selects the object when the finger is right on it or else the point itself:
    any point of a street or between the trails can be a route point; the pin moves with the map, and
    another tap moves it. A long tap selects what the phone's tap does, the nearest object, a trail or
    a point of the route, and slides it to the middle of the screen; a green ring fills around the
    finger for its second, and it runs once the ring is full, held or not. A card over the map, as the phone's place page preview, shows its name,
    its height above the sea (its own, or the terrain's) and its distance, in a capsule with one round button at its end
    (`SpeedDial.swift`), the cross at the screen's top closes it; the button opens what can be done now as round buttons over the map, each at once ("Route to", "Route from", "Add stop", the direction, the marks; the core's
    choice, docs/WEARABLES_FEATURES.md "What to do with a place"). A place of the marks is on the map as a pink disc with
    a white heart, the phone's bookmarks as discs in their color with a white dot, as Google's places. "Add destination"
    under the route's points asks for the next points on the map or by the search, each added after the finish. The route's points are
    lettered: A the start, B, C and on the stops; a tap on one, the finish too, offers to remove it. The
    start button shows the way of travel (a walker or a bike) in green. Found places closed now
    are marked so. A tap on the card opens the place: whether it is open now, "Details" with the week of its hours, its phone to call,
    cuisine, wheelchair, Wi-Fi, ATM, level, operator, its OpenStreetMap and Wikipedia descriptions,
    its coordinates (a tap changes their format) and sharing it (`PlaceScreen.swift`).
  - Menu: map styles and layers, four of the phone's (the outdoors style, the terrain, the hiking and
    cycling routes; the terrain: contour lines and hill shading, its files downloaded with
    the maps); search over the maps on the
    watch, as the phone's: a query typed or dictated, the last ones, and the phone's categories; a found
    place opens its card on the map, to plan the route from or to it (`SearchScreen.swift`); bookmarks
    and tracks from the
    iPhone and My Places of the watch, shown or hidden per list, a route to a bookmark, guidance along
    a track; trails nearby with their elevation profile, to view or follow, and a round trip of a length and
    difficulty and direction asked where no trail fits, each with its shape (`LoopScreen.swift`); record a track; workouts;
    share my location; settings; stop navigation or the recording. Set up once, in the settings:
    download maps (near me, search, the countries tree, or from the iPhone; swipe to delete; as the
    phone, each with its terrain; the world map and coastlines for the zoomed-out map are always
    needed: they come with any map downloaded, updated or sent by the iPhone, "Update All" offers
    them whenever they are missing, and the list leaves them out; and "Update All" with its size for the outdated maps and the missing
    or older terrain, marked by a dot in the settings) and import of bookmarks and tracks (the lists of the iPhone, where GPX and KML
    files are opened).
  - Settings in the core's three groups (`wearable/screen_lists.hpp`), as on Wear OS: Map (appearance:
    light, dark, automatic by the sun; the compass; auto zoom; the zoom button, off by default, as a
    double tap toggles a close and an overview zoom; larger labels; where bookmark names go), Outing
    (auto-pause, laps, confirming a stop, taps before turns, voice instructions, the GPS accuracy of
    navigation and recording: automatic, maximum, battery saving, see docs/WEARABLES.md; the maximum
    heart rate; the roads to avoid per type of route), System (units, mobile data, the version).
  - Navigation, as on the phone: "Route to" and "Route from" plan the route on the map, under the
    card of its length and Start; with only the start chosen the map asks for the finish; the card of the route opens its overview, with the way
    of travel (walk, bike, the ruler; the last one is kept), the time (on foot and by bike at the user's own
    pace on the way's grades, learned while following routes), length and arrival, the points from
    the start (the user, or a place chosen with "Route from", then the finish is picked on the map)
    through the stops to the finish, each removed with its cross, the elevation profile, the swap of a
    chosen start and the finish, and Start always in sight (from a chosen start the guidance goes by the
    approach to it first); the start, the
    stops and the finish are drawn as the phone's route points (a letter or number inside), apart
    from the user's position; then the side panel on the left of the map (`SidePanel.swift`, its content the
    core's choice): the heart rate, the next turn, one large number, an accent line and the progress along its
    edge; a tap on it opens the menu, a swipe the workout's metrics; and taps on the wrist
    before turns with the phone's spoken instructions (headphones or the speaker; Voice and Repeat under
    the controls).
    Stops are added from a place or a bookmark ("Add stop", where it lengthens the way least, lettered on the map)
    and removed in the route overview or, also while navigating, by a tap on one; a new finish keeps
    them, as on the phone. A reached stop is told by a tap and "Stop reached" for a few seconds. A tap on the map
    picks what is nearer to the finger: a trail under it rather than a label beside it.
    A track opens with its shape, length and distance, and is followed from its nearer end (the other
    way by the overview's reverse button). A start farther than 60 m (a chosen start, a track's, a trail's)
    gets an approach: the shortest way there, a green dashed line apart from the route, not counted in it,
    shown in the overview ("To the start", and whether the workout takes it in: by default it begins at the
    route's start), guided first, "Route start" there. While navigating, the map comes back to the position 10 s
    after it is moved, and at once with the wrist down. The menu lists the items used on the way
    first; deleting a list is asked first. The position button is a compass needle showing the
    north by the compass, whichever way the map is turned: a tap goes back to the position, then turns the map along the compass and back
    north up (navigating, the map turns by the way, and a tap turns it north up and back). The Compass
    setting turns the compass off: the button is the position's arrow, which follows the movement only. The menu (without the side panel) and the position buttons sit in the top bar over
    a shade that keeps the clock readable; the shade and the zoom buttons follow the map's light or
    dark style (the Appearance setting: by the sun, light or dark; the watch has no system one).
    The map turns with the user, the position low on the screen; on a bright screen the position, the
    map following it, its turns and the return to the position glide rather than jump: a frame bigger than the
    screen is composed now and then and the system moves and turns it; the route being planned and
    recalculated is shown, the first instruction comes right at the start, off the route the
    distance back to it, the climbing left, and a summary on arrival.
    The position is followed, zoomed by the speed, shown on the route's line when the GPS's error
    explains the difference (on foot 10 m at most), "Turn around" with a tap when going back along
    the route, off the route for sure (some 10 s and some way, not GPS drift) a tap and the distance and an
    arrow to the point of the route ahead to rejoin it, repeated after a minute and longer pauses, a tap
    back on it, and the route rebuilt then, less often after failed rebuilds;
    tracks and trails get turn hints where they bend. Navigation runs as a workout
    (`WorkoutSession.swift`), so it goes on with the wrist down: the screen stays on dimmed (Always
    On) without the map, which would only spend the battery: the next turn (or off the route, turn around,
    rerouting) and the minutes left, drawn each second near a turn, else every 10 s; taps only wake it. A swipe over the side panel opens the workout's
    metrics: time, heart rate, distance, average speed, steps and active energy, with the position
    on the elevation chart, what lies ahead (the next water, toilets and sights that fit the screen, with
    the distance, time and climbing to each, the title opening all of them to the finish; a tap and their
    name 100 m before each), and at its end the controls: stop and back to the start. Navigation stops, there or from the menu, after "Stop navigation?"
    (turned off in the settings, as the Workout app's End Workout Confirmation) and shows its
    summary as the Fitness app shows a workout: the totals, the heart rate, speed and elevation
    charts, the splits per kilometer or mile and the way on the map (`WorkoutSummary.swift`). The
    last 30 are kept under Workouts in the menu, listed with the shape of the way, as the workout
    apps do; trails nearby and tracks are listed with their shapes too; a trail with its length, how far it is,
    and a dot from green to red of how hard it is in five grades: on foot by the U.S. National Park
    Service's hiking rating, by bicycle by British Cycling Grading, both by length and ascent. Record Track in the menu, as
    the phone's track recording, runs as a workout without a route, a walk or a ride as chosen (the kind sets
    its pages and its Health kind): the way is recorded with its
    heights and heart rate, Back to start, as the Compass app's Backtrack, leads to where it began the
    way the user came or by the shortest route (during a navigation too), and at its end the way is
    saved as a track to My Places or deleted. The heart rate, steps and energy are measured and the workout saved to
    Health (asked again from the metrics while the system can ask, else the metrics say where on the
    iPhone to allow it) with its route (shown in Fitness and the apps reading Health) only when the user allows it;
    the distance then comes from the GPS positions, the accurate ones without jumps. Without the
    measured energy it is estimated from the user's weight, age and sex in Health by published
    equations (`libs/wearable/workout_energy.*`: the heart rate by Keytel et al. 2005, walking and
    running by the ACSM metabolic equations, cycling by the Compendium of Physical Activities), and
    shown as not known without the weight. A way shown on the map from a summary gets the card of a
    tapped trail: its way of travel, name, length and climbing (a tap opens the summary), a cross to
    hide it and a start along it the same way of travel; the summary offers to save a recording after
    the rest. The lists, bookmarks and tracks on the watch are deleted by a swipe. The iPhone's route
    is shown only when taken from the menu ("Route from iPhone"), with its next turn while the iPhone
    navigates: its cross hides it on the watch only, its green button guides along it on the watch.
  - The elevation charts mark the position on the route or the tapped point of a trail; a tap on a
    chart shows the distance and height there, and from the mark how far and how high it is.
  - `PhoneLink.swift`: WatchConnectivity on the watch; `WatchLibrary.swift`: maps and bookmark lists
    stored on the watch; `Navigator.swift`: routes built on the watch; `Navigation*.swift`: the
    navigation screen by part (the pages and their tiles, what lies ahead, the controls, the notices, the wrist
    down), beside the map `SidePanel.swift`, the route overview, the elevation chart and the cards over the map;
    `SettingsScreen.swift`: the settings; `WatchPalette.swift`: the colors by what they tell, of the core's look.
  - `LocalizedStrings/`: generated from `data/strings/strings.txt` (tag `apple-watch`), do not edit.
- `WatchCoreApi/`: Objective-C++ bridge. `MWMWatchMap` owns `wearable::WearableFramework` and draws
  frames from cached tile images; `MWMWatchRouter` builds routes and guides along them;
  `WatchCanvas` is the CoreGraphics + CoreText backend.
- `Shared/`: phone <-> watch message types, compiled into both apps. The phone side is
  `iphone/Maps/Core/Watch/`; a bookmarks list, an imported GPX too, goes to the watch with "Send to
  Apple Watch" in the list's menu on the phone.
- `Widgets/`: the extension `OMapsWatchWidgets`, the signs of the watch face and the card of the Smart Stack
  (docs/WEARABLES_FEATURES.md "From the watch face and a tile"). It has neither the core nor the maps: the app writes
  for it what goes on into the app group.
- `scripts/`: command-line builds of the core for watchOS, core tests in the watch simulator, copying
  maps to a simulator.
- `WidgetTests/`: tests of `Widgets/WidgetState.swift`, run on the Mac.
- Planned: `WatchTests/`.

## Build and run

```bash
xcodebuild -workspace xcode/omim.xcworkspace -scheme OMapsWatch -configuration Debug \
  -destination 'platform=watchOS Simulator,name=Apple Watch Series 12 (46mm)' build
```

Or open the workspace in Xcode and run `OMapsWatch`. The iPhone app (`OMaps`) embeds the watch app and
builds it too. For a real watch, set your team and bundle ids in the Signing settings of both
targets; the watch app's bundle id is the iPhone app's id plus `.watchkitapp`: `WATCH_APP_BUNDLE_ID` of the project
`Watch.xcodeproj`, in Debug and in Release. The extension's id is that plus `.widgets`, the app group's `group.` plus
that; both follow it by themselves. In the developer account there have to be, which Xcode makes when signing
automatically:
- the ids `app.organicmaps.watchkitapp.widgets` and, for Debug, `app.organicmaps.debug.watchkitapp.widgets`;
- the groups `group.app.organicmaps.watchkitapp` and `group.app.organicmaps.debug.watchkitapp`, each allowed for the
  watch app's id and for its extension's.

A simulator needs none of it.

The iPhone and the watch app see each other only when the watch app comes from the iPhone app's
bundle. In a paired simulator, install the iPhone app, then the embedded watch app:

```bash
APP="<DerivedData>/Build/Products/Debug-iphonesimulator/Organic Maps (Debug).app"
xcrun simctl install "iPhone 18 Pro Max" "$APP"
xcrun simctl install "Apple Watch Series 12 (46mm)" "$APP/Watch/OMapsWatch.app"
```

The app shows maps from its Documents folder. They are downloaded by the watch (Maps -> Download) or
come from the iPhone (Maps -> From iPhone). The simulators deliver files from the phone to the watch
daemon but not to the app, so in the simulator download maps or copy them (World maps for zooms below
10, country maps above):

```bash
iphone/Watch/scripts/copy_maps_to_simulator.sh "Apple Watch Series 12 (46mm)" data/World.mwm data/WorldCoasts.mwm path/to/Country.mwm
```

The simulator's location can be set with `xcrun simctl location <simulator> set <lat>,<lon>`. A start
position can be passed as launch arguments: `-WatchMapLatitude 53.9 -WatchMapLongitude 27.56 -WatchMapZoom 15`.

### The signs of the watch face and the card in a simulator

- After the first install restart the simulator (`xcrun simctl shutdown`, then `boot`): only then the app is in the list
  of the widgets.
- Watch face: hold it, swipe to the "+", "All Faces", add one ("Infograph" has corners and circles, "Modular" circles
  and a wide place, "Timelapse" lines of text), swipe to its complications, tap a place, "Organic Maps", then "Map",
  "Record Track" or "Start". The crown's button closes it.
- Smart Stack: swipe up on the face, hold a card, "+", "Organic Maps".
- The links have no app registered: `simctl openurl` does not open them, only a tap does.

## Tests

```bash
iphone/Watch/scripts/run_widget_tests.sh
```

runs the tests of what the widgets are told, on the Mac.

```bash
iphone/Watch/scripts/run_core_tests.sh Debug
```

builds `cpu_render_tests` and `wearable_tests` for the watch simulator and runs them there, with all of
`libs/wearable` and the libraries the watch app links (`build_core.sh`, `compile_for_watch.sh`: keep them
in step with `Watch.xcodeproj` when the core grows). The same tests are part of the desktop CMake build.

## Known

- watchOS 27.3: the first view that takes the Digital Crown makes the system's crown indicator window,
  whose status bar change lays out a navigation bar inside SwiftUI's update; with the navigation stack
  already there the app stopped at launch ("setting value during update"). `RootScreen` takes the crown
  in a first frame without the stack, then the map gets the crown's focus.
- Crown turns sent to the watchOS 27.3 simulator by automation tools reach no app, not even the app grid;
  check the crown by hand in the Simulator or on a watch.

See [docs/WEARABLES.md](../../docs/WEARABLES.md).
