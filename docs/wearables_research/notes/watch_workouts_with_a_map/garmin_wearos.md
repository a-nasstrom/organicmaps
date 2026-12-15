# Garmin, Suunto, Coros and Wear OS map apps: on-watch navigation and outdoor workouts (benchmark for an Apple Watch / Wear OS offline map app)

Research date: 2026-12-14. Most web results came through a search/fetch summarizer, so short quotes are as returned by the fetch tool. Garmin manual pages are model-generic (the same GUID page is shared across Fenix 5/6/7, Forerunner 945, MARQ, etc.); undated manual pages are marked "undated".

## 1. How is a loop generated on-device (inputs: distance, direction, activity), and how do users rate the results?

### Takeaway
Garmin's on-watch Round-Trip Course asks for only two inputs (total distance and a heading), runs inside an activity profile (Run/Bike/Hike), and returns up to three candidate loops to scroll through. Garmin's manuals document it well, but the user feedback we could find (mostly Garmin forums, often about Edge cycling computers that share the routing engine) is largely negative: wrong lengths, odd out-and-back filler and surprising surfaces, with popularity routing on or off as the usual workaround. No other brand in scope (Suunto, Coros, Wear OS apps) offers on-watch loop generation, as far as we found.

### Cited Findings
- Garmin's flow: start a Run or Bike activity, hold MENU, go to Navigation > Round-Trip Course, enter total distance, choose a direction heading, then pick from the suggested courses. The device "creates up to three courses" to scroll through (undated, multi-model manual) — [Garmin manual: Creating a Round-Trip Course (Fenix 6 Pro)](https://www8.garmin.com/manuals/webhelp/fenix66s6xpro/EN-US/GUID-D39D8539-1FE6-492E-B9F2-7B71DA432E8E.html); [Forerunner 945](https://www8.garmin.com/manuals/webhelp/forerunner945/EN-US/GUID-D39D8539-1FE6-492E-B9F2-7B71DA432E8E.html)
- After picking a loop, the user can start navigation, view the course on the map, or see a turn list. Some models also show an elevation plot and a climb list, and can save the course — [Garmin manual (MARQ Athlete)](https://www8.garmin.com/manuals/webhelp/marqathlete/EN-US/GUID-D39D8539-1FE6-492E-B9F2-7B71DA432E8E.html)
- The activity profile drives the routing: the routing settings expose "Minimize Distance", "Minimize Time" and "Minimize Ascent", plus popularity routing — [Garmin forum, Edge 830](https://forums.garmin.com/sports-fitness/cycling/f/edge-830/266594/route-navigation-issue)
- Forerunner 965 user: round trip used to work but now "gives me routes of 0.2 miles" — [Garmin forum, FR965](https://forums.garmin.com/sports-fitness/running-multisport/f/forerunner-965/413310/965-roundtrip-planning-feature-not-working)
- Edge 1040: a ~15–18 mile trip routed as ~120+ miles. Turning popularity routing on, or avoiding certain road types, gave "reasonable routes" — [Garmin forum, Edge 1040](https://forums.garmin.com/sports-fitness/cycling/f/edge-1040-series/378862/edge-1040-routing-still-very-very-bad---120-miles-instead-of-18)
- Forerunner 945 user suspects gravel riders' heatmap data distorts popularity-based round trips for road riders — [Garmin forum, FR945 "popularity round trip routing ruined by gravel riders"](https://forums.garmin.com/sports-fitness/running-multisport/f/forerunner-945/220341/popularity-round-trip-routing---ruined-by-gravel-riders)
- Older complaint (2017, Edge 1000): round routing "wastes" miles with in-and-out-of-town detours — [BikeRadar forum](https://forum.bikeradar.com/discussion/13076795/garmin-1000-round-routing-issues)
- Edge 1050 bug report: round-trip GPX navigation can end early if not started exactly at the course start — [Garmin forum, Edge 1050](https://forums.garmin.com/sports-fitness/cycling/f/edge-1050/418881/navigation-bug-in-round-trip-gpx-routing-when-navigation-is-not-exactly-started-at-the-beginning-of-the-course)

### Inferences
- The input model (distance + heading + activity profile, then a choice of about three candidates with a map and elevation preview) is a minimal UX that fits a small screen. It's a good template for an OM watch "loop" feature.
- Most complaints are about routing quality (length accuracy, surfaces, detours), not the UI. Offering several candidates, showing the real length and ascent before starting, and keeping the length tolerance tight look more important than extra inputs.
- Popularity/heatmap routing is double-edged. OM has no heatmap data, so its loops will depend on OSM tags and its routing profile.

### Gaps
- No independent hands-on review (DC Rainmaker, the5krunner) of round-trip quality on Fenix/Epix/Forerunner was retrieved. DC Rainmaker's Fenix 7 review URL returned 404.
- Garmin doesn't document how the heading is used (strict bearing vs rough sector) or the distance tolerance.
- No Reddit r/Garmin or r/fenix threads were retrieved, since search results were Garmin-forum heavy.
- No on-watch loop generation was found for Suunto, Coros, Komoot or Strava on Wear OS.

## 2. How are waypoints/POIs ahead presented (list, alerts, distances), and climb info (ClimbPro)?

### Takeaway
Garmin offers two layers. Up Ahead is a list of the next course points or POIs along the route, with distance (and ETA/ETE data fields available), toggled in map/navigation settings. ClimbPro shows a list and profile of upcoming climbs on a course, with gradient, length and elevation gain, plus alerts at a climb's start or before it. Suunto shows up to 4 waypoints ahead per screen. Coros shows distance and climbing to the next waypoint, with alerts. A recurring complaint is that auto-generated "course points" are mostly turns, not meaningful POIs.

### Cited Findings
- Garmin "Up Ahead" setting: "turn on or off information about upcoming course points" (manual page dated April 2026, per search snippet) — [Garmin manual: Navigation Settings](https://www8.garmin.com/manuals/webhelp/GUID-9D99A9D4-467A-4F1A-A0EA-023184FEA3DD/EN-US/GUID-A302AFEE-C535-4C80-9DDD-95B717620C5B.html)
- In Garmin's map manuals, Up Ahead "displays upcoming locations along the route" with selectable location categories. It's opened from the map menu — [Garmin manual: Viewing Upcoming Locations](https://www8.garmin.com/manuals/webhelp/GUID-D5CC4776-D7B3-4238-9004-9B9B34498BA3/EN-US/GUID-033B9E44-1B66-4923-9E36-F2DB57CA85A4.html); [Garmin manual: Using the Map](https://www8.garmin.com/manuals/webhelp/GUID-FF19F323-D4BF-4950-9205-F12649BD0BBE/EN-US/GUID-B358E5AB-409D-4DD9-BD9E-EC9BD6E87396.html)
- Up Ahead can also be used on direct-path courses to change the active point — [Garmin manual: Routing Settings](https://www8.garmin.com/manuals/webhelp/GUID-8D90560B-85C8-4152-B6AB-6D738460D100/EN-US/GUID-922C19D8-F755-4A8A-9220-BDE56E760292.html)
- Data fields "ETA at Destination" and "ETA at Next" (time of day for the next waypoint) appear only while navigating — [Garmin manual: Data Field Options](https://www8.garmin.com/manuals/webhelp/GUID-7048343C-0809-4926-9736-E4A24C88F1C4/EN-US/GUID-6737C4F2-27A5-43B4-BCD2-37954BAD9DB8.html)
- Garmin users complain that Connect auto-adds course points by "curvature in the track", so the next waypoint is "a random turn 99% of the time". Locus's intersection-based points were judged better. Users want deletable turns, and GPX-with-waypoints sync without USB — [Garmin forum: Up Ahead coming to Fenix 6?](https://forums.garmin.com/outdoor-recreation/outdoor-recreation/f/fenix-6-series/282869/up-ahead-coming-to-fenix-6-or-at-least-usable-waypoints/1364194)
- Suunto users describe Up Ahead as a screen of upcoming route POIs with distances. Suunto shows up to 4 next waypoints per screen. A workaround is custom sport-mode ETE/ETA-to-waypoint fields — [Suunto forum "Up Ahead" topic](https://forum.suunto.com/topic/9730/up-ahead/5); [Suunto forum post](https://forum.suunto.com/post/132963)
- ClimbPro "helps you manage your effort for the upcoming climbs on a course". It shows gradient, distance and elevation gain before or during a course. Cycling climbs are color-coded by length and gradient. The setting path is activity settings > ClimbPro > Status > When Navigating. Options include a customizable data field, an alert at climb start or at a set distance before it, and descents on/off for running. It isn't available for every activity — [Garmin manual: Using ClimbPro](https://www8.garmin.com/manuals/webhelp/GUID-7AD1A592-9044-4D84-9688-7B5209F85BFF/EN-US/GUID-1FAB31AF-D372-4E6A-AA6B-61B25333330B.html); [Edge 830 ClimbPro](https://www8.garmin.com/manuals/webhelp/edge830/EN-US/GUID-EBAEC138-B55A-4730-8C10-DF21A40302A9.html)
- Coros (article dated 2026-07-29): with "Waypoint Alerts" enabled, the watch shows distance and climbing remaining to the next waypoint. Waypoints such as aid stations and summits are marked in the COROS phone app. Hills on running and hiking routes are classified automatically, and the elevation profile can be previewed — [COROS: 8 navigation features](https://coros.com/stories/latest-news/get-more-from-navigation)
- Early COROS checkpoints (2021) had no watch menu to navigate to a new checkpoint — [DC Rainmaker, COROS waypoint navigation, Jan 2021 (older)](https://dcrainmaker.com/2021/01/update-waypoint-navigation.html)
- Komoot Wear OS (Oct 2026) lacks distance to the next POI and on-the-fly climb profiles; both are planned — [BikeRadar](https://www.bikeradar.com/news/komoot-extends-its-phone-free-tech-to-wear-os-devices); [BIKE Magazin, 24 Oct 2026](https://www.bike-magazin.de/en/workshop/bike-computer/komoot-on-your-smartwatch-new-app-for-wear-os-android/)

### Inferences
- The user value is a short list of meaningful points ahead (water, summit, hut, user bookmarks), each with distance and time-of-day ETA. Turn-by-turn points don't belong in that list. For OM, bookmarks or track waypoints plus route-intersected OSM POIs (water, shelters, peaks) are a natural "Up Ahead" source.
- A ClimbPro-like screen (current climb: remaining distance, remaining ascent, average gradient, and a color-segmented profile, plus the count of climbs left) is a differentiator. Komoot on Wear OS still lacks it, so it's an open niche on Apple Watch/Wear OS.

### Gaps
- No source was retrieved for Garmin's exact ClimbPro gradient color bands (thresholds per color) or for the on-watch Up Ahead screen layout (how many rows, icons). A DC Rainmaker Fenix 7/8 review would be the source, but the fetch failed.
- No user satisfaction data on ClimbPro specifically.

## 3. Off-course behavior: alerts, recalculation, "back to course" pointer vs reroute. What do users prefer?

### Takeaway
Garmin alerts when off course, then offers either "Pause Navigation" or reroute suggestions. The first suggestion (shortest way back to the course) starts automatically after 10 seconds. Routing on/off decides whether the watch follows map data or points in a straight line. Back to Start has two modes: TracBack (retrace the recorded track) and Route/Straight Line (map routing to the start, or a bearing without maps). Coros uses a 20 m / 10 s deviation alert that repeats every minute. Komoot on Wear OS reroutes back to the original route without a phone. Users mostly complain about rerouting logic that drags them back to the start or skips loops.

### Cited Findings
- Garmin rerouting: choose "Pause Navigation" or reroute from suggestions. The first option, the shortest route back to the course, starts automatically after 10 seconds — [Garmin manual: Rerouting a Course](https://www8.garmin.com/manuals/webhelp/GUID-D9E9CF32-5A89-4140-8B6A-0A61633E397F/EN-US/GUID-62C3249E-F56E-467B-A9DA-83D907CDF4E6.html)
- The Routing toggle makes the course "follow map data and recalculate as needed" — [Garmin manual: Navigating Using TracBack / routing](https://www8.garmin.com/manuals/webhelp/GUID-8D90560B-85C8-4152-B6AB-6D738460D100/EN-US/GUID-0C057D11-E7CE-493B-8039-CDFBF6198435.html)
- Garmin navigation alerts include "Off Course", final-destination distance and "Final ETE" (time remaining) — [Garmin manual: Navigation Settings](https://www8.garmin.com/manuals/webhelp/GUID-9D99A9D4-467A-4F1A-A0EA-023184FEA3DD/EN-US/GUID-A302AFEE-C535-4C80-9DDD-95B717620C5B.html)
- Back to Start works "in a straight line or along the path you traveled". TracBack retraces every detour and wrong turn. Straight-line mode ignores rivers and cliffs, and its distance is to the start, not along the path. Off Course alerts apply during TracBack. GPS activities only — [the5krunner: Garmin Back to Start](https://the5krunner.com/garmin-features/navigation/back-to-start/); [Garmin manual: Navigating to Your Starting Point](https://www8.garmin.com/manuals/webhelp/GUID-BD965919-30AA-4EB5-95D7-A899658C50EB/EN-US/GUID-CF774818-0C30-4992-962C-DDA9EA00E8C6.html)
- Mapped Garmin watches can also navigate to the start of a saved activity — [Garmin manual: Navigating to the Starting Point of a Saved Activity (Fenix 7)](https://www8.garmin.com/manuals-apac/webhelp/fenix7series/EN-SG/GUID-F73535B9-2EEF-4AE1-94E4-E770B16D9029-2614.html)
- Coros: Back to Start "uses the GPS points already logged" with no route needed. The off-route alert fires after >20 m for 10 s and again after another minute, and can be disabled. Turn alerts can be dismissed with Back — [COROS navigation article, 2026-07-29](https://coros.com/stories/latest-news/get-more-from-navigation); [COROS support](https://support.coros.com/hc/en-us/articles/360039841072)
- A Suunto forum user who compared the same GPX on Coros, Amazfit, Garmin and Suunto says Coros reverses navigation cleanly when you turn around on a track, and Suunto had precision problems (anecdotal) — [Suunto forum](https://forum.suunto.com/post/190117)
- Komoot Wear OS: if you miss a turn, it calculates "a new route back to your original route" offline — [BIKE Magazin, 24 Oct 2026](https://www.bike-magazin.de/en/workshop/bike-computer/komoot-on-your-smartwatch-new-app-for-wear-os-android/)
- Garmin complaints: the device "kept trying to send them back to the start" on a course (Edge 530), and skipped or repeated loops (Edge 830) — [Garmin forum, Edge 530](https://forums.garmin.com/sports-fitness/cycling/f/edge-530/262723/my-garmin-is-taking-me-on-loops-on-reverse-and-i-don-t-know-what-i-m-doing-wrong); [Garmin forum, Edge 830](https://forums.garmin.com/sports-fitness/cycling/f/edge-830/266594/route-navigation-issue)

### Inferences
- Pattern worth copying: an alert, then a short countdown that defaults to "rejoin course at nearest point" (not to the start), plus a one-tap "Pause navigation". Always provide a no-map fallback: a bearing arrow and straight-line distance to the course or start.
- Reroute targets should be "nearest point ahead on the course", not the course start, which is the main source of complaints. Loops and self-crossing courses need direction-aware matching (Coros is praised here).
- Back to Start (TracBack) works without routing and is a cheap, high-value feature, since the recorded track is already available.

### Gaps
- No quantitative user-preference data (pointer vs reroute) was found. The preference statement above is inferred from complaints.
- Recalculation speed on watches isn't documented anywhere we retrieved.

## 4. Which glanceable data fields/screens do users value during navigation (distance to destination, ETA at destination, ETA at next waypoint, elevation remaining, time to sunset)?

### Takeaway
Garmin exposes a large set of navigation-only data fields (Distance to Destination, ETA at Destination, ETA at Next, ETE, Final ETE alerts) and a Sunset/Sunrise data field. We found no dedicated "sunset alert" in the manuals retrieved. Coros surfaces distance and climbing to the next waypoint. Users explicitly ask for ETA/ETE-to-waypoint fields (Suunto forum workarounds).

### Cited Findings
- Garmin data fields: "ETA at Destination" (time of day at the final destination) and "ETA at Next" (time of day at the next waypoint), shown only while navigating — [Garmin manual: Data Field Options](https://www8.garmin.com/manuals/webhelp/GUID-7048343C-0809-4926-9736-E4A24C88F1C4/EN-US/GUID-6737C4F2-27A5-43B4-BCD2-37954BAD9DB8.html)
- Garmin alerts: distance-to-final-destination and Final ETE alerts — [Garmin manual: Navigation Settings](https://www8.garmin.com/manuals/webhelp/GUID-F41EAFB3-6CC9-42DE-9C6C-9E358DBB0671/EN-US/GUID-A302AFEE-C535-4C80-9DDD-95B717620C5B.html)
- Sunset appears as a data field (sunset time from GPS position). The search found no sunset alert — [Garmin manual: Data Fields](https://www8.garmin.com/manuals/webhelp/GUID-EA40F185-39D1-4C3B-B512-7AA823FA3DB5/EN-GB/GUID-37A0AE2A-98CD-4463-ADB9-13749D79B09F.html)
- ClimbPro data field: customizable, with remaining climb metrics — [Garmin manual: Using ClimbPro](https://www8.garmin.com/manuals/webhelp/GUID-25EFCCBC-D0EB-4E1B-AE9F-B4B900891C20/EN-US/GUID-1FAB31AF-D372-4E6A-AA6B-61B25333330B.html)
- Coros: distance and climbing remaining to the next waypoint — [COROS navigation article](https://coros.com/stories/latest-news/get-more-from-navigation)
- Suunto users build custom sport modes with ETE/ETA-to-waypoint to get time or distance to the next waypoint — [Suunto forum](https://forum.suunto.com/post/132110)
- Locus's 2018 Wear add-on showed the next turn's shape and distance as the core nav screen (older) — [Locus blog, Jan 2018](https://www.locusmap.app/?p=11122)

### Inferences
- A minimal nav data page for OM's watch app: distance to destination, ETA at destination (time of day), next point name with distance and ETA, ascent remaining, and time to sunset. ETA as time of day, compared with sunset, is the safety-relevant pair for hikers. A "will finish after sunset" warning would go beyond what Garmin documents.
- The next-turn arrow with distance should be the always-visible element on the map screen.

### Gaps
- No survey or ranking of which fields users value most. The evidence is indirect (feature requests and workarounds).
- Whether newer Garmin firmware (Fenix 8 era) has a sunset or "daylight remaining" navigation alert couldn't be confirmed. No manual page was retrieved.

## 5. Common complaints (screen too small, routing quality, slow recalculation, battery) and praised features

### Takeaway
Complaints cluster around routing quality (round trip, course-point generation, reroutes to the start), slow or cumbersome setup (Suunto), large map downloads, and limited watch-side features in Wear OS apps (phone dependence, paywalls). Praised features: free offline maps with contour lines (Suunto), clear turn-by-turn on colour maps with a back-to-start function (Coros Nomad), haptic turn prompts and phone-free offline navigation (komoot Wear OS).

### Cited Findings
- Garmin course-point generation: the "next waypoint" is a turn "99% of the time". Users prefer Locus's intersection-based approach — [Garmin forum](https://forums.garmin.com/outdoor-recreation/outdoor-recreation/f/fenix-6-series/282869/up-ahead-coming-to-fenix-6-or-at-least-usable-waypoints/1364194)
- Garmin support said it is "actively working on improvements" to trail turn-by-turn, and promised a configurable, shorter turn-alert display time (older thread) — same source
- Round-trip and routing-length complaints — [FR965 forum](https://forums.garmin.com/sports-fitness/running-multisport/f/forerunner-965/413310/965-roundtrip-planning-feature-not-working); [Edge 1040 forum](https://forums.garmin.com/sports-fitness/cycling/f/edge-1040-series/378862/edge-1040-routing-still-very-very-bad---120-miles-instead-of-18)
- Suunto Race: free offline maps (regional downloads for big countries) are praised. Downloads are large and slow over Wi-Fi, and heatmap routes are thin outside cities and parks — [Android Central](https://androidcentral.com/wearables/suunto-race-review); [Triathlete/Women's Running](https://www.womensrunning.com/gear/tech-wearables/suunto-race-smartwatch-review?scope=anon)
- Suunto navigation setup "takes a long time" at the start — [Coach](https://coachweb.com/gear/fitness-trackers/suunto-race-review)
- Suunto voice guidance doesn't announce upcoming turns (Race 2, Oct 2025) — [Road Trail Run](https://www.roadtrailrun.com/2025/10/suunto-race-2-sports-smartwatch-review.html?amp=1)
- Suunto Race 3S maps now add contour lines and place names (Oct 2026) — [Road Trail Run](https://www.roadtrailrun.com/2026/10/suunto-race-3s-gps-sportswatch-review.html)
- Suunto 7 (Wear OS based, older): follow your tracks back to the start, and a heatmap where more popular routes "glow" brighter — [Suunto: 4 ways to navigate with Suunto 7](https://us.suunto.com/blogs/blog/4-ways-to-navigate-like-a-pro-with-a-suunto-7)
- Coros Nomad: clear turn-by-turn colour maps and back-to-start are praised, but navigation prompts block zoom when they pop up — [Live for the Outdoors](https://www.livefortheoutdoors.com/reviews/accessories/best-gps-watches/)
- Komoot Wear OS addresses battery with a simplified map when the display dims (always-on). No figures given — [BikeRadar](https://www.bikeradar.com/news/komoot-extends-its-phone-free-tech-to-wear-os-devices); [BIKE Magazin](https://www.bike-magazin.de/en/workshop/bike-computer/komoot-on-your-smartwatch-new-app-for-wear-os-android/)
- Locus Wear (2018): map tiles loading over Bluetooth were slow, and a user asked for caching (older) — [Locus blog](https://www.locusmap.app/?p=11122)

### Inferences
- Modal turn prompts should not block map interaction (the Coros complaint). Prefer a banner plus haptic that auto-dismisses.
- Map download size and time are a real UX cost. OM's per-region MWM model is an advantage, but the watch needs clear size info and transfer progress.
- A dimmed or always-on simplified map mode (komoot) is a concrete battery pattern to copy.

### Gaps
- No battery numbers for map navigation on Garmin, Suunto or Coros were retrieved.
- "Screen too small" complaints were not found in retrieved sources. That likely matters more for Wear OS and Apple Watch than for Garmin buttons-plus-MIP displays, but this is unverified.

## 6. Wear OS specifics: tiles, complications, ongoing activity, rotary input, offline maps, phone dependence; what OsmAnd/Locus Wear OS can and cannot do, and user reception

### Takeaway
As of late 2026, komoot is the clear standalone offline-navigation benchmark on Wear OS (Oct 2026 app: offline zoomable maps, haptic turn-by-turn, offline rerouting, deferred uploads). Google Maps on Wear OS syncs offline maps downloaded on the phone (since 2024). Strava's Wear OS app gained route following in late Nov 2026, but it is subscriber-only and needs an Android phone. We found no dedicated OsmAnd Wear OS map app; OsmAnd only mirrors navigation info to the watch. Locus's Wear add-on has historically been a phone-dependent remote screen.

### Cited Findings
- Komoot Wear OS (BIKE Magazin dated 24 Oct 2026): "high-resolution, sport-specific offline maps", zoom/pan, POIs, vibration before each turn, offline reroute back to the route, works without signal or a paired phone, routes planned in komoot first, recorded rides uploaded later. Watches: Galaxy Watch, Pixel Watch, OnePlus Watch. Missing for now: Live Sync, live location sharing, nearby place suggestions, climb previews — [BIKE Magazin](https://www.bike-magazin.de/en/workshop/bike-computer/komoot-on-your-smartwatch-new-app-for-wear-os-android/); [BikeRadar](https://www.bikeradar.com/news/komoot-extends-its-phone-free-tech-to-wear-os-devices); [TOUR Magazin](https://www.tour-magazin.de/en/buying-advice/electronics/bike-computers-sat-navs-trackers/komoot-for-wear-os-new-smartwatch-app-provides-navigation-without-a-smartphone/)
- Google Maps Wear OS: maps are downloaded on the phone via Offline maps > "Select your own map" and synced to the watch automatically. They work without the phone or internet. A redesigned tile shows your surroundings, plus voice destination search (Sept 2024, older) — [Android Authority](https://www.androidauthority.com/wear-os-offline-maps-3477456/); [Google support: Maps on Wear OS](https://support.google.com/wearos/answer/6056852?hl=en)
- Strava Wear OS (30 Nov 2026): follow saved routes "on a live map", swap or clear a route mid-activity, Live Segments, auto-pause, live elevation. Routes sync from the phone. Activities record without the phone. Navigation is subscriber-only. Needs Wear OS 3.0+ and an Android phone, and it "still does not work with an iPhone". Wear OS tracks only one workout at a time. Offline map status wasn't stated — [the5krunner, 2026-11-30](https://the5krunner.com/2026/11/30/quick-read-strava-wear-os/)
- OSM wiki Wear OS table: Locus Map Watch (map yes, turn-by-turn yes, offline yes, without phone **no**); komoot (map no, offline yes, without phone no; table looks outdated given the Oct 2026 app); Strava (map partial, where "only the current position is displayed, moving the map is not possible"; turn-by-turn no; without phone yes; also outdated) — [OSM wiki: Wear OS](https://wiki.openstreetmap.org/wiki/Wear_OS)
- Locus Wear (Jan 2018, older): "not standalone". Locus must run on the phone, and the add-on is installed on both devices. Map view, track recording (activity type, pause, waypoint, stats), and turn-by-turn with next-turn shape and distance. Map shifting and hardware button control came later, and configurable screens were planned. Tiles over Bluetooth were slow — [Locus blog](https://www.locusmap.app/?p=11122); [Locus German post](https://www.locusmap.app/de/?p=12913)
- OsmAnd: an Android 2.5-era release made it "friendlier" to Android Wear, showing next turn, distance and ETA as notifications (older). A GitHub discussion on a smartwatch module notes layouts are not optimized for Wear OS displays. No OsmAnd standalone Wear OS app was found in the 2025 or 2026 roadmap posts that were retrieved — [OsmAnd blog: Android 2.5](https://docs.osmand.net/blog/osmand-android-2-5-released); [GitHub discussion #18502](https://www.github.com/osmandapp/OsmAnd/discussions/18502); [OsmAnd 2025 resolutions](https://osmand.net/blog/ny-resolutions-2025); [OsmAnd 2026 resolutions](https://docs.osmand.net/blog/ny-resolutions-2026)
- OpenWatch (F-Droid) can follow CoMaps (OM fork) navigation on the wrist — [F-Droid: OpenWatch](https://f-droid.org/he/packages/tech.mmarca.openwatch/)
- Other standalone Wear OS map apps: WristNav (offline maps, GPX routes, GPS recording); VirtualMaze Offline Map Navigation (Wear OS), whose setup starts navigation on the phone — [WristNav guide](https://boothy91.github.io/wrist-nav-site/guide.html); [APKMirror: Offline Map Navigation (Wear OS)](https://www.apkmirror.com/apk/virtualmaze/offline-map-navigation-wear-os)

### Inferences
- The bar for a Wear OS port in 2027 is komoot's Oct 2026 app: standalone offline maps, haptic turn-by-turn, offline rerouting, a battery-saving dim map. OM can differentiate with on-watch search and routing to arbitrary destinations or bookmarks, Up Ahead POIs, climb info, loop generation, and no subscription. Komoot and Strava lack most of these on Wear OS.
- Phone dependence (Locus, early OsmAnd) was the main weakness of earlier OSM-based watch apps. Standalone offline data on the watch is a must.
- Wear OS platform hooks (Ongoing Activity API for the running navigation session, a tile with surroundings like Google Maps, complications for next turn or ETA, rotary crown zoom) are the expected integration points. See gaps.

### Gaps
- Not researched in retrieved sources: how komoot, Strava or Google Maps use Ongoing Activity, tiles, complications and rotary input. Only Google Maps' "redesigned tile" is sourced. The Android developer docs (Ongoing Activity, Tiles) should be checked separately.
- No Play Store review ratings or quotes for the komoot, Locus or Strava Wear OS apps were retrieved.
- The current (2026) Locus Map Watch status (whether a newer standalone version exists) isn't confirmed. The OSM wiki says "works without phone: no".
- The komoot and Strava Wear OS dates (Oct and Nov 2026) come from the articles' own dates as returned by the fetch tool. One search summary flagged the komoot date as worth verifying.
- Garmin map management on device (downloading map regions over Wi-Fi on Fenix 8/Epix, map themes) and course creation on the watch vs in Garmin Connect were not covered by retrieved sources.
- "Navigation prompts" tones and vibrations on Garmin: only the forum mention of a configurable turn-alert display time was found. No manual page was retrieved.
