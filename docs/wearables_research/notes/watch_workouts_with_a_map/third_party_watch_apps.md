# Third-party map/navigation/outdoor apps on Apple Watch: UX features and user feedback

Research date: 2026-12-14. Sources are mostly developer pages, App Store listings and press reviews. Reddit threads did not surface in search (see Gaps). Dates are given where the source shows them. Undated info is marked as such.

## Q1. Which apps let users create or modify a route directly on the watch, and how?

### Takeaway
On-watch route creation is rare and simple: Cartograph Maps (offline BRouter, from current position, 24 profiles, alternatives), Pedometer++ ("Plan a Route" by picking a couple of waypoints for a detour), and WristTopo Pro ("Quick Route" to a destination; needs a connection). WorkOutDoors, Footpath, Gaia GPS, komoot, Strava, AllTrails and Outdooractive all plan on the phone or web and send to the watch. No source showed loop/round-trip-by-distance generation on the watch.

### Cited Findings
- **Cartograph Maps**: "Routes are planned on the watch, starting from your current position", 24 built-in BRouter routing profiles, alternative routes, fully offline; works with routes planned on the watch or sent from the phone. The watch app is a separate one-time purchase (not part of Pro); watchOS 10+. — [Cartograph: watchOS and Wear OS](https://www.cartograph.eu/v3/cartograph-maps-on-apple-watchos-and-google-wearos/)
- Cartograph release notes (via App Store): watch route planning now starts at current position; a 4.0.5 fix for BRouter planning failing with "no route found"; offline routing with BRouter on the watch "since 4.0.3". BRouter needs .rd5 routing segments (5°×5°) that are downloaded for the area when needed. Changelog dates on the App Store pages are inconsistent. — [App Store: Cartograph Maps 3](https://apps.apple.com/us/app/cartograph-maps-3/id1588186796); [Cartograph: BRouter how-to](https://www.cartograph.eu/v3/how-to-use-brouter-offline-router-on-ios-macos-windows-android/)
- How points are placed (tap on map vs. search) for Cartograph's watch planning is not documented on the watch page. — [Cartograph: watchOS and Wear OS](https://www.cartograph.eu/v3/cartograph-maps-on-apple-watchos-and-google-wearos/)
- **Pedometer++ 5.3 (Dec 2023)**: tap "Plan a Route" on the wrist, pick a couple of waypoints, and get a quick distance and route estimate for a detour. You can save the route for the rest of the hike or until the detour is done. — [David Smith: Pedometer++ 5.3](https://www.david-smith.org/blog/2023/12/04/pedometer-hiking-update/)
- Pedometer++: "custom routing is available on the iPhone and Apple Watch"; maps on the watch are a Premium feature ($3.99/month or $29.99/year). — [Pedometer++ FAQ](https://pedometer.app/faq); [pedometer.app](https://pedometer.app/)
- **WristTopo**: Pro unlocks "Quick Route planning on your Apple Watch". You pick a destination and, with a connection, the watch plans the route. The main flow is still to plan on the iPhone and sync, and the free tier caps planning at 5 route points. — [wristtopo.app](https://wristtopo.app/); [App Store: WristTopo](https://apps.apple.com/us/app/wristtopo-maps-for-watch/id6739765329)
- **WorkOutDoors**: imports routes (GPX/TCX/FIT). The listing does not mention route planning on the watch. A third-party review says WorkOutDoors "does not do route planning". — [App Store: WorkOutDoors](https://apps.apple.com/us/app/workoutdoors/id1241909999); [lamountains.com](https://lamountains.com/best-hiking-app-apple-watch/)
- **Footpath**: planning happens on the iPhone (Cue Sheet → "Send to Watch"). The watch guide describes no on-watch creation or editing. — [Footpath: Apple Watch guide](https://footpathapp.com/user-guide/apple-watch/)
- **komoot (new standalone app, Jan 2026)**: the watch has "Choose a route" and "record or choose route". The review describes no on-watch creation. — [the5krunner, 26 Jan 2026](https://the5krunner.com/2026/01/26/komoot-apple-watch-app-review/)
- **Strava (Jan 2026)**: subscribers sync saved Routes to the watch (Watch settings → Routes). Route suggestions come from Strava activity data, but those are created on the phone. — [9to5Mac, 28 Jan 2026](https://9to5mac.com/2026/01/28/apple-watch-offline-map-routes-debut-for-strava-and-komoot-apps/); [OnOff.gr](https://www.onoff.gr/blog/en/apple-watch/strava-and-komoot-offline-maps-on-apple-watch-without-iphone/)
- User rating of on-watch planning: WristTopo App Store reviewers call the route planner "extremely easy to use and sticks to paths very well". It isn't clear whether they mean the phone or the watch planner. One cyclist reported back-and-forth routing over short distances. — [App Store reviews: WristTopo](https://apps.apple.com/us/app/wristtopo-maps-for-watch/id6739765329?see-all=reviews&platform=iphone)

### Inferences
- The on-watch planning that exists covers quick detours: "from here to there", a couple of points, or a destination. It is not full route editing, and nobody offers round-trip-by-distance on the watch. That looks like an open niche.
- Cartograph is the only app found doing fully offline routing on the watch (BRouter). WristTopo's Quick Route needs a connection.

### Gaps
- No user reviews found that specifically rate on-watch planning in Cartograph or Pedometer++.
- How Cartograph and Pedometer++ take points on the watch (tap on map, crown, list) is not documented in the sources reached.
- No source found for loop/round-trip generation on the watch in any app.

## Q2. Waypoints/POIs along the route (approach alerts, distance to next, "up ahead")

### Takeaway
Waypoint support on the watch mostly means "navigate to a point" (compass + distance), plus creating and saving points on the wrist. No source documented an "up ahead" list or approach alerts for POIs along a route. WorkOutDoors and WristTopo are the most complete.

### Cited Findings
- **WorkOutDoors**: create, navigate to, and export waypoints. Selecting one shows a compass and distance in a corner of the map. Map POIs (e.g. cafes) can also be navigated to, and POIs can be enlarged. — [App Store: WorkOutDoors](https://apps.apple.com/us/app/workoutdoors/id1241909999)
- **WristTopo**: "saved places" (spring, camp) can be marked offline. With a connection, one tap routes you there. Free tier allows 20 places, PRO unlimited. GPX waypoints are imported with the route. — [wristtopo.app](https://wristtopo.app/)
- **Gaia GPS**: waypoints can be added from the watch launch screen at any time, including while recording or navigating a route. — [Gaia GPS help (search snippet)](https://help.gaiagps.com/hc/en-us/articles/360058372613-Gaia-GPS-on-Apple-Watch)
- **Cartograph**: bookmarks sync both ways between phone and watch; the watch shows coordinates and elevation of any point (DD, DMS, UTM, MGRS). — [Cartograph: watchOS and Wear OS](https://www.cartograph.eu/v3/cartograph-maps-on-apple-watchos-and-google-wearos/)

### Inferences
- An "up ahead" list of POIs or waypoints along the route, with distance and ETA to each (as on Garmin "Up Ahead"), was not found in any Apple Watch third-party app. That could set an app apart.

### Gaps
- Approach alerts for route waypoints were not documented for any app.
- Footpath, komoot and Strava waypoint handling on the watch is undocumented in the sources reached.

## Q3. Navigation screens, customizable metrics, haptic patterns

### Takeaway
WorkOutDoors leads on customization, with 800+ fields, mergeable cells and graphs, and distinct left/right turn haptics. Footpath gives voice-first turn-by-turn with three editable metric pages and an auto-zooming elevation profile. WristTopo adds climb detection with a haptic at each climb start. komoot launched (Jan 2026) with fixed fields and buggy haptics. Strava shows the route line without turn text.

### Cited Findings
- **WorkOutDoors**: turn-by-turn from navigation waypoints in the route file, or "bend detection" when there are none. Next turn shows as icon and distance, and the map can zoom in on approach. A shake gesture announces distance to the next turn or route end. v6.3 added distinct haptics for left and right turns. Multiple configurable screens draw on 800+ data fields; adjacent fields can be merged; metrics are searchable by name; screens can include graphs. — [App Store: WorkOutDoors](https://apps.apple.com/us/app/workoutdoors/id1241909999)
- **Footpath**: spoken turn-by-turn with a mute button at the top. Double-tap the navigation screen to replay the next turn. Three vertically-swiped metric pages; long-press a metric to change it (elevation gain, power, cadence, calories, battery…). The elevation profile screen auto-zooms when a climb starts. The Ultra Action Button can toggle the map (useful with gloves). — [Footpath: Apple Watch guide](https://footpathapp.com/user-guide/apple-watch/)
- **WristTopo**: voice prompts and "turn taps". Climb detection taps the wrist as each climb begins and shows the climb's height and remaining distance. The elevation profile is colored by grade and shows your position. Time, distance, HR and remaining climb are shown on the map. 33 sports, each with its own screen setup. — [wristtopo.app](https://wristtopo.app/)
- **Cartograph**: spoken turn instructions, off-route alert, and a "tap on the wrist" (Apple Watch only). Settings for text size, colors, position marker, and how fast controls fade. — [Cartograph: watchOS and Wear OS](https://www.cartograph.eu/v3/cartograph-maps-on-apple-watchos-and-google-wearos/)
- **komoot (Jan 2026)**: high-res map with on-route arrows. Small turn-by-turn text at the bottom, which the reviewer counts as an advantage over Strava. Metrics: distance, time remaining to destination, current elevation. Customizable data fields were promised "around mid-March 2026". Haptics for turns and off-route "not working properly" at launch. The reviewer wants turn indications "super clear" like Apple Maps. — [the5krunner, 26 Jan 2026](https://the5krunner.com/2026/01/26/komoot-apple-watch-app-review/)
- **Gaia GPS**: turn-by-turn on pre-planned routes. The track screen shows distance, time and elevation. — [Gaia GPS help (search snippet)](https://help.gaiagps.com/hc/en-us/articles/360058372613-Gaia-GPS-on-Apple-Watch)

### Inferences
- Patterns worth copying: distinct L/R turn haptics (WorkOutDoors), a climb-start haptic with remaining height (WristTopo), elevation profile auto-zoom on climbs (Footpath), double-tap to repeat the instruction (Footpath), and turn text visible on the map screen (komoot).
- WorkOutDoors-level customization brings a learning curve (see Q6). Per-sport default screens (WristTopo) are a simpler middle ground.

### Gaps
- Exact haptic patterns (WKHapticType choices, repetition before turns) are not documented by any app.
- Customization of the Strava, AllTrails and Gaia watch screens is not documented in the sources reached.

## Q4. Back to start / retrace, off-route warnings, rerouting

### Takeaway
Back-to-start exists in WorkOutDoors (alert, optional auto-end), WristTopo (one-tap Backtrack, computed offline on the watch) and Strava (retrace your steps). Off-route alerts are common (WorkOutDoors with a compass to the nearest route point, Gaia vibration, Cartograph, AllTrails paid, Strava). On-watch auto-rerouting is mostly absent; komoot promised it for 2026 with a connection required.

### Cited Findings
- **WorkOutDoors**: an optional "Back to Start" alert can auto-end the workout (since v4.5). Off-route alert, after which a compass points to the nearest part of the route. — [App Store: WorkOutDoors](https://apps.apple.com/us/app/workoutdoors/id1241909999)
- **WristTopo**: Backtrack gives one-tap turn-by-turn along the recorded track. Computed on the watch, so no signal is needed. A user review says it "warns you when you go off route". — [wristtopo.app](https://wristtopo.app/)
- **Strava (Jan 2026)**: maps show the destination and "how to retrace your steps". The later hiking update bundled off-route alerts with route following (mostly paywalled). — [9to5Mac](https://9to5mac.com/2026/01/28/apple-watch-offline-map-routes-debut-for-strava-and-komoot-apps/); [Gadget Hacks](https://android.gadgethacks.com/news/strava-hiking-update-adds-navigation-toolsmost-behind-paywall/)
- **Gaia GPS**: the watch can vibrate whenever you've left the planned route. — [Gaia GPS help (search snippet)](https://help.gaiagps.com/hc/en-us/articles/360058372613-Gaia-GPS-on-Apple-Watch)
- **AllTrails**: wrong-turn/off-trail alerts are a Plus (paid) feature. The watch app is a companion that needs the phone on and connected over Bluetooth. — [millennialsdotravel 2026](https://millennialsdotravel.com/alltrails-app-review-hiking-navigation/); [hikingguy 2026](https://hikingguy.com/gear/using-the-apple-watch-for-hiking/); [sheexplorestheusa Nov 2025](https://sheexplorestheusa.com/2025/11/alltrails-app-review-free-vs-paid-is-it-worth-it/)
- **komoot**: no auto-rerouting at launch. Komoot said it is coming "in the next few weeks" and will need a connection. Off-route haptics were buggy. — [the5krunner, 26 Jan 2026](https://the5krunner.com/2026/01/26/komoot-apple-watch-app-review/); [Forbes, 26 Jan 2026](https://www.forbes.com/sites/andrewwilliams/2026/01/26/two-app-updates-make-the-apple-watch-even-better-for-fitness-tracking/)
- Apple Maps offline national park trails have no off-trail alerts ("if you miss a junction, you won't know"). — [hikingguy 2026](https://hikingguy.com/gear/using-the-apple-watch-for-hiking/)

### Inferences
- Offline rerouting on the watch would set an app apart. Only Cartograph (offline BRouter on the watch) could do it technically, and the sources don't say it auto-reroutes.
- "Compass to nearest route point" after going off route (WorkOutDoors) is a cheap, robust fallback that needs no rerouting.

### Gaps
- Whether komoot shipped auto-rerouting later in 2026 was not verified.
- Footpath's off-route behavior on the watch is not covered in its watch guide.

## Q5. Workout integration and phone sync

### Takeaway
Most standalone apps save HealthKit workouts (Cartograph, Gaia, komoot, WristTopo, WorkOutDoors) and send the track to the phone automatically. Footpath has a notable mode that runs alongside another workout app without writing a duplicate Health workout. Auto-pause is common; komoot launched without a way to turn it off.

### Cited Findings
- **Footpath**: pause/resume with Digital Crown + side button. "Use with other workout app" mode (must be enabled each time) gives guidance through notifications and audio, saves the GPS track to the iPhone, but does not save a workout to Health, to avoid duplicates. Recordings longer than 0.25 mi / 400 m are saved and sent to the iPhone (Tracks tab) automatically. Navigation doesn't end automatically at the destination; you swipe → Pause → Stop. Works alongside Apple Music, Podcasts, and most audio apps, with known Overcast resume issues. — [Footpath: Apple Watch guide](https://footpathapp.com/user-guide/apple-watch/)
- **WorkOutDoors**: auto-pause for all outdoor activities with adjustable sensitivity. v6.3 added a "Possibly Resumed" alert. Automatic and manual laps, lap splits for several metrics, interval schedules (set up on the phone). Strava connection (fixed in v6.4). — [App Store: WorkOutDoors](https://apps.apple.com/us/app/workoutdoors/id1241909999)
- **Cartograph**: countdown, pause, a new segment after each pause, heart rate. The recording is saved as an Apple Health workout, and finished tracks are sent to the phone. — [Cartograph: watchOS and Wear OS](https://www.cartograph.eu/v3/cartograph-maps-on-apple-watchos-and-google-wearos/)
- **Gaia GPS**: watch recordings are separate from phone recordings. They show up in Apple Health and sync to the phone after saving on the watch. Following a route also records a track automatically. A 2021 forum complaint about missing map and sync is outdated. — [Gaia GPS help (search snippet)](https://help.gaiagps.com/hc/en-us/articles/360058372613-Gaia-GPS-on-Apple-Watch); [Gaia community 2021](https://help.gaiagps.com/hc/en-us/community/posts/360037823254-Stand-Alone-Apple-Watch-App)
- **komoot (Jan 2026)**: syncs to Apple Health and updates the rings. Activities sync to the account once back online. Supports Water Lock. Launch bugs: no Ultra Action Button support, and auto-pause can't be disabled. — [the5krunner](https://the5krunner.com/2026/01/26/komoot-apple-watch-app-review/); [9to5Mac](https://9to5mac.com/2026/01/28/apple-watch-offline-map-routes-debut-for-strava-and-komoot-apps/)
- **WristTopo**: every workout goes to Apple Health; Strava gets the closest sport type. Navigation and recording live in one app. Routes and maps sync through the user's iCloud, no account needed. — [wristtopo.app](https://wristtopo.app/)
- **Outdooractive**: record a track or follow a route on the phone and see it on the watch (pan and zoom). Apple Health connection for tracks. Appears to be a companion; one German review mentions moving routes to WorkOutDoors to navigate on the watch. — [App Store: Outdooractive](https://apps.apple.com/gb/app/outdooractive/id1364846172)

### Inferences
- Two integration modes matter: (a) a standalone HealthKit workout with navigation, and (b) navigation running beside the user's own workout app without duplicate workouts (Footpath). Users who live in Apple Workout or WorkOutDoors want (b).
- Auto-sync of the recorded track to the phone with no user action is the norm. A distance threshold (Footpath: 400 m) avoids junk tracks.

### Gaps
- On-watch workout summary or history screens are not documented for any app in the sources reached.
- Lap/split details exist only for WorkOutDoors.

## Q6. Offline maps, battery/GPS modes, Always On, glanceability

### Takeaway
Offline approaches split three ways. Some download a corridor along the route automatically (Footpath, komoot's 3 km strip, Gaia with route). Some let you download regions on the watch (WorkOutDoors, Cartograph, WristTopo, komoot regions). Pedometer++ reads tiles from the phone and is not truly standalone. Battery data comes from developers only. Complications and widgets are barely documented. Live Activity on the watch is shown by Cartograph (iPhone recording mirrored to the watch).

### Cited Findings
- **Footpath**: "Send to Watch" automatically downloads all topo tiles needed for the route. Multiple routes can be stored on the watch. Turn-by-turn and offline maps need Footpath Elite; they're lost when the subscription lapses. App v4.10.7 (12/06/2025), watchOS 9+. — [Footpath guide](https://footpathapp.com/user-guide/apple-watch/); [Footpath FAQ](https://footpathapp.com/support/faq/); [App Store: Footpath](https://apps.apple.com/us/app/footpath-route-planner/id634845718)
- **komoot**: a 3 km-wide tile strip along a saved route. Recording without a route downloads a 5.5×5.5 km square around you. Tiles refresh every 7 days. Region downloads on the watch. Offline navigation is free for users with an unlocked region (no Premium needed). Forbes called it a beta experience. — [the5krunner](https://the5krunner.com/2026/01/26/komoot-apple-watch-app-review/); [Wareable](https://www.wareable.com/sport/komoot-offline-mapping-route-guidance-apple-watch-app-update); [Forbes](https://www.forbes.com/sites/andrewwilliams/2026/01/26/two-app-updates-make-the-apple-watch-even-better-for-fitness-tracking/)
- **Pedometer++**: the watch does not store maps itself. It reads tiles from the iPhone when connected, with route-corridor or wide-area downloads on the phone. — [Pedometer++ FAQ](https://pedometer.app/faq)
- **Cartograph**: Mapsforge vector maps (Elevate theme, OpenAndroMaps themes), MBTiles and Locus raster. Downloadable on the watch or sent from the phone, including large maps as a download link. Optional hillshading (off by default). Download elevation data for the map area at home. "Cartograph Link" lets an Apple Watch work with Android/Mac/Windows. iPhone recording and navigation appear on the watch as a Live Activity. — [Cartograph: watchOS and Wear OS](https://www.cartograph.eu/v3/cartograph-maps-on-apple-watchos-and-google-wearos/)
- **WristTopo**: Light/Dark/Satellite styles, auto mode that follows the sun on the watch. Hiking/Cycling/Winter layers (v8.4 ski). Labels stay upright while the map rotates (v8.0). Satellite downloads about 20×20 km; vector covers a state or country with PRO. Maps work on both devices. Always On: the dimmed map still shows location. Developer battery tests while recording and navigating: Ultra 4 about 22 h (4.5%/h), 25+ h in Low Power Mode; Ultra 3 about 14 h (7%/h), about 18 h in Low Power Mode. — [wristtopo.app](https://wristtopo.app/)
- **WorkOutDoors**: maps stored on the watch, downloaded as needed when online. Complications supported, with a single-color option for multicolor faces. Always On keeps metrics visible. On-screen battery indicator and configurable low-battery alerts. — [App Store: WorkOutDoors](https://apps.apple.com/us/app/workoutdoors/id1241909999)
- **Tooboo** (another watch hiking app): developer claims about 8%/h on Ultra, or 5% in Low Power Mode. Not independently tested. — [App Store: Tooboo](https://apps.apple.com/app/id6736378337)
- Footpath's listing warns that maps plus continuous background GPS "can dramatically decrease battery life". — [App Store: Footpath](https://apps.apple.com/app/id634845718)
- **AllTrails**: offline maps are paid. One reviewer says downloads often get "lost" while off signal. — [sheexplorestheusa Nov 2025](https://sheexplorestheusa.com/2025/11/alltrails-app-review-free-vs-paid-is-it-worth-it/)

### Inferences
- An automatic route-corridor download at send time removes the "forgot to download" failure. Region downloads on the watch cover ad-hoc use.
- Publishing per-model battery figures (WristTopo) and showing battery or low-battery alerts on screen (WorkOutDoors) answers the top worry users have.

### Gaps
- No source documents Smart Stack widgets or watch-native Live Activities for any of these apps (beyond Cartograph mirroring iPhone recording).
- No independent battery tests found (all figures come from developers).
- No onboarding/hints documentation found for any watch app.

## Q7. Top recurring complaints and praised features

### Takeaway
Praise centers on standalone offline navigation that "replaces a Garmin", deep customization (WorkOutDoors), and clean Apple-style design (komoot, Pedometer++ 5.3). Complaints center on learning curve and data overload (WorkOutDoors), phone dependence (AllTrails, Pedometer++ maps, Outdooractive), paywalls (Footpath Elite, Strava, AllTrails Plus), map download failures needing reboots (WristTopo, AllTrails), launch-quality bugs (komoot haptics, auto-pause, slow map render), and battery drain. Reddit evidence could not be retrieved.

### Cited Findings
- WorkOutDoors: rated 4.7/5 from 1.7K ratings. Praised as "hands down the best watch running app" (2020) and "developed by serious runners for runners" (2024). A 2022 review warns the data can overwhelm newer users. — [App Store: WorkOutDoors](https://apps.apple.com/us/app/workoutdoors/id1241909999)
- A WristTopo user calls it "FAR easier to use than WorkOutdoors". A WristTopo review reports maps wouldn't download to the watch until phone and watch were rebooted. WristTopo is rated 5.0 from 36 ratings (small sample). — [wristtopo.app](https://wristtopo.app/); [App Store reviews: WristTopo](https://apps.apple.com/us/app/wristtopo-maps-for-watch/id6739765329?see-all=reviews&platform=iphone)
- Tom's Guide picks WorkOutDoors as best for navigation; its maps are "seriously detailed" with topo and POIs. — [Tom's Guide](https://www.tomsguide.com/wellness/smartwatches/ive-hiked-hundreds-of-miles-and-these-are-the-3-apple-watch-apps-i-use-to-keep-from-getting-lost)
- A 2026 hiking guide calls paid Footpath the easiest third-party option, rivaling a Garmin. — [hikingguy 2026](https://hikingguy.com/gear/using-the-apple-watch-for-hiking/)
- the5krunner (2023): "Where Apple Ultra fails, the Footpath app wins". — [the5krunner 2023](https://the5krunner.com/2023/02/01/where-apple-ultra-fails-the-footpath-app-wins/)
- komoot Jan 2026: praised as "very much in line with Apple's Watch app guidelines". Criticized for "an odd delay in rendering the map", the "instantly" marketing claim (about 5 s route download), and broken haptics at launch. A reader thinks the €30 "World" pack should be free for the watch. — [the5krunner](https://the5krunner.com/2026/01/26/komoot-apple-watch-app-review/)
- Pedometer++ 5.3: the developer redesigned the watch UI because the old one felt "heavy" and cumbersome. — [David Smith](https://www.david-smith.org/blog/2023/12/04/pedometer-hiking-update/)
- Strava hiking update: reviewers flagged unknowns in off-route alert sensitivity, offline map reliability, and battery on multi-hour hikes. Most of it is paywalled. — [Gadget Hacks](https://android.gadgethacks.com/news/strava-hiking-update-adds-navigation-toolsmost-behind-paywall/)
- AllTrails: the watch app "doesn't work" without the phone. — [hikingguy 2026](https://hikingguy.com/gear/using-the-apple-watch-for-hiking/)

### Inferences
- Design target: WorkOutDoors' power with WristTopo/komoot's simplicity. Sensible per-sport defaults plus optional deep customization.
- Reliability of offline map transfer to the watch is a recurring pain point. Visible download state and retry matter as much as features.

### Gaps
- Reddit (r/AppleWatch, r/AppleWatchFitness, r/hiking, r/WorkOutDoors) threads did not appear in search results, and I couldn't fetch them. Complaint frequencies can't be quantified.
- The Gaia GPS help article fetch failed (connection reset), so Gaia details come from search snippets only and may be dated.
- No dedicated David Smith "Workout Map" app was found. Pedometer++ is the relevant app.
- Outdooractive watch details are thin (App Store snippets only).
- AllTrails had a reported Apple collaboration question in comments, which I didn't verify.
