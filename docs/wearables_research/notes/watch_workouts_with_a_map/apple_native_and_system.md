# Apple's native watchOS outdoor/workout features and system integration points for a third-party offline map + workout app

Scope note: as of December 2026 the current release is **watchOS 27** (announced at WWDC, June 2026). watchOS 26 shipped in September 2025. The notes cover watchOS 10, 11, 26 and what is known about 27. Items marked **[unsure]** or **[from memory]** were not confirmed by a fetched source in this pass.

## 1. Apple Workout app: custom workouts, intervals, pacer, race route, splits, views, Workout Buddy, summary, reception

### Takeaway
Apple's Workout app already has structured workouts, Pacer, Race Route, custom metric views and (since watchOS 26) corner buttons plus the AI voice "Workout Buddy". It still has **no map or route following inside the workout**, and reviewers and users name this gap most often. watchOS 27 added battery modes (Extended / Max Extended Workout) and an offline-capable Workout Buddy, but nothing for maps or navigation.

### Cited Findings
- watchOS 26: Workout app gets "its biggest layout and navigation update since launch". Four corner buttons give quick access to Workout Views, Custom Workout, Pacer, Race Route and more. — [Apple Newsroom, watchOS 26](https://www.apple.com/newsroom/2025/06/watchos-26-delivers-more-personalized-ways-to-stay-active-and-connected/)
- watchOS 26: music or podcasts can start automatically with a workout. Apple Music can pick a playlist based on workout type. — [Apple Newsroom, watchOS 26](https://www.apple.com/newsroom/2025/06/watchos-26-delivers-more-personalized-ways-to-stay-active-and-connected/)
- Pacer: set a target pace or time for a run or outdoor cycle. A graph shows whether you are ahead of or behind it. — [Apple Support, Customize a workout](https://support.apple.com/guide/iphone/customize-a-workout-iphbcd56be45/ios)
- Race Route: compete against your own previous times on a route. A guide says the route must have been run at least twice. — [Apple Newsroom watchOS 26 search summary](https://www.apple.com/newsroom/2025/06/watchos-26-delivers-more-personalized-ways-to-stay-active-and-connected/); [runandgrow.com](https://www.runandgrow.com/blog/best-apple-watch-running-apps) (secondary source)
- Custom workouts can be built on iPhone (Fitness app) and sync to the watch. Custom workouts made on iPhone need watchOS 26 or later. Steps can be time, distance or calorie based. — [Apple Support, Customize a workout](https://support.apple.com/guide/iphone/customize-a-workout-iphbcd56be45/ios)
- Third parties can push structured workouts into Apple's Workout app via **WorkoutKit**. In watchOS 11, pool swimming was added to the Custom Workouts API, plus the `distanceWithTime` goal and a `displayName` for Work/Recovery/Warmup/Cooldown steps. — [WWDC24 "What's new in watchOS 11"](https://developer.apple.com/videos/play/wwdc2024/10205/)
- Workout Buddy (watchOS 26, Apple Intelligence) gives spoken motivation from heart rate, pace, distance, rings and milestones. It gives a pre-workout pep talk, announces splits and milestones, and recaps the workout afterward. Launch requirements: Bluetooth headphones, an Apple Intelligence iPhone nearby (iPhone 15 Pro or later), English only. It supports Outdoor/Indoor Run, Outdoor/Indoor Walk, Outdoor Cycle, HIIT, and Functional/Traditional Strength. — [Apple Newsroom, watchOS 26](https://www.apple.com/newsroom/2025/06/watchos-26-delivers-more-personalized-ways-to-stay-active-and-connected/)
- watchOS 27: Workout Buddy adds progress insights for pace, distance and duration. It works without the paired iPhone over Wi-Fi or cellular, and adds Spanish. — [Apple Support, What's new in watchOS 27](https://support.apple.com/guide/watch/whats-new-in-watchos-27-apdb93ea3872/watchos); DC Rainmaker notes it still needs an internet connection — [DC Rainmaker watchOS 27](https://www.dcrainmaker.com/2026/06/apple-watchos27-new-features-detailed.html)
- watchOS 27 battery modes: **Extended Workout** turns on Low Power Mode for the workout, and some running metrics become unavailable. **Max Extended Workout** applies to Outdoor Walk, Outdoor Run and Hiking, and some metrics and splits become unavailable. — [Apple Support, What's new in watchOS 27](https://support.apple.com/guide/watch/whats-new-in-watchos-27-apdb93ea3872/watchos)
- watchOS 27 also adds more precise route maps in the Fitness app after the workout. Sources disagree on details: interactive satellite/standard views are reported only by a less reliable source. — [MacRumors watchOS 27](https://www.macrumors.com/2026/06/08/watchos-27-workout-buddy-upgrades-better-sleep-tracking/); [Geeky Gadgets](https://www.geeky-gadgets.com/watchos-27-new-features-2/)
- Reception of Workout Buddy: a Tom's Guide tester ran 15 miles with it. It stayed silent during a custom tempo workout, and its tone felt too upbeat. — [Tom's Guide](https://www.tomsguide.com/wellness/fitness/i-ran-15-miles-with-the-apple-watchs-new-workout-buddy-heres-my-verdict). Yahoo first called it a "hype man" and later revised that view upward. — [Yahoo Tech](https://tech.yahoo.com/wearables/articles/underestimated-workout-buddy-apples-playing-173600647.html). Another reviewer: it won't tell you to speed up unless you set Pacer goals. — [Yahoo/Tested watchOS 26](https://tech.yahoo.com/wearables/articles/tested-apple-watchos-26-beta-173308873.html)
- DC Rainmaker on watchOS 27 called the update low-key: "anyone waiting for a big watchOS release" will likely be disappointed. His readers listed missing items: navigation and route features in the Workout app, map-based route display, and HR broadcast. — [DC Rainmaker watchOS 27](https://www.dcrainmaker.com/2026/06/apple-watchos27-new-features-detailed.html)
- A hiker's offline-map test on the Ultra was surprised that the watch had no map, given how much of the Ultra launch was about hiking. — [Medium, Offline map test on Apple Watch Ultra](https://jooonas.medium.com/offline-map-test-on-apple-watch-ultra-3b73541cec52). Users still have to leave Workout, open Maps, then switch back to see metrics. — [TechRadar](https://www.techradar.com/health-fitness/smartwatches/i-love-the-apple-watchs-new-offline-maps-tools-but-it-wont-replace-my-garmin) (headline/summary only; body not retrieved); [Tom's Guide hiking apps](https://www.tomsguide.com/wellness/smartwatches/ive-hiked-hundreds-of-miles-and-these-are-the-3-apple-watch-apps-i-use-to-keep-from-getting-lost)

### Inferences
- The biggest native gap is still "map plus metrics in one workout screen, offline, without the phone". Apple has not closed it through watchOS 27. WorkOutDoors and AllTrails fill it today (see the search summary of [Tom's Guide](https://www.tomsguide.com/wellness/smartwatches/ive-hiked-hundreds-of-miles-and-these-are-the-3-apple-watch-apps-i-use-to-keep-from-getting-lost)). This is the clearest opening for an Organic Maps watch app.
- Conventions users already know and expect to see copied: corner buttons on the workout screen (watchOS 26), swiping between metric pages, swiping right for controls (Pause/End/Lock/Check In, and muting Workout Buddy), a summary at the end, and per-km or per-mile split announcements.
- Max Extended Workout (watchOS 27) signals that Apple considers battery the main constraint for long hikes. A third-party app should offer a matching "low GPS/low redraw" mode.

### Gaps
- Introduction versions of Custom Workouts, Pacer, Race Route, Heart Rate Zones and Multisport are, **[from memory]**, watchOS 9 (2022). The fetched sources did not confirm this.
- Auto-pause, auto laps/splits behavior and segment marking (double tap or screen tap during a workout) were not verified in this pass.
- No direct Reddit quotes were retrieved. The search engine did not surface Reddit threads.
- Device requirements for watchOS 27 Max Extended Workout were not listed by Apple's page.

## 2. Apple Maps on watch: offline maps, topo, hikes, custom routes, turn-by-turn, reception

### Takeaway
watchOS 10 (2023) brought US topographic maps, trailheads and offline maps that work only with the iPhone nearby. watchOS 11 (2024) added downloadable US national-park hikes and worldwide custom hiking/walking routes synced to the watch. The current guide (watchOS 26/27) describes "Sync with Apple Watch", which stores offline maps on the watch itself, with turn-by-turn and ETA offline. Coverage is regional, the map is separate from the Workout app, and reviewers still prefer Garmin for serious navigation.

### Cited Findings
- watchOS 10: topo maps with contour lines, hill shading, elevation details and POIs, US only at first. Trail and trailhead search shows length, type and difficulty. — [BGR](https://bgr.com/tech/watchos-10s-new-hiking-features-are-great-but-they-wont-replace-alltrails-yet); [Advnture](https://advnture.com/news/apple-watch-better-hiking)
- watchOS 10: offline maps on the watch worked only while the paired iPhone (which holds the download) was in range, or when the watch had its own connection. Garmin, Suunto and COROS store maps on the watch. — [DC Rainmaker topo hands-on](https://dcrainmaker.com/2023/07/apple-watch-topographic.html); [Apple Newsroom, watchOS 10 available](https://www.apple.com/newsroom/2023/09/watchos-10-is-available-today/)
- watchOS 11 / iOS 18 (September 2024): browse thousands of hikes in US national parks on iPhone, iPad, Mac and Apple Watch, and download them for offline use. Create custom hiking/walking routes worldwide, usable offline when synced to Apple Watch. Topographic maps on iPhone and Apple Watch for the US. — [Apple Newsroom, Apple Maps Sept 2024](https://www.apple.com/newsroom/2024/09/apple-maps-introduces-new-ways-to-explore-the-world/)
- Current Apple Watch guide (watchOS 27 version): offline maps are available on the watch when the iPhone is within Bluetooth range (about 10 m). With **Sync with Apple Watch** on (iPhone Maps > profile > Offline Maps), maps listed "On This Watch" work without the iPhone. Offline features: place cards, turn-by-turn directions for hiking, driving, walking, cycling and transit, and ETA. Regions are limited, and each download covers only its region. — [Apple Support, Use offline maps on Apple Watch](https://support.apple.com/guide/watch/use-offline-maps-apd0111bf788/watchos)
- Hikes and walking routes saved on iPhone can be viewed on the watch without Wi-Fi or cellular. — [Apple Support, offline maps](https://support.apple.com/guide/watch/use-offline-maps-apd0111bf788/watchos)
- The watchOS 26 press release does not mention Maps. — [Apple Newsroom, watchOS 26](https://www.apple.com/newsroom/2025/06/watchos-26-delivers-more-personalized-ways-to-stay-active-and-connected/). Apple's watchOS 27 "What's new" lists no Maps or Compass changes. — [Apple Support watchOS 27](https://support.apple.com/guide/watch/whats-new-in-watchos-27-apdb93ea3872/watchos)
- Reception: BGR said watchOS 10 hiking features are great but won't replace AllTrails yet. — [BGR](https://bgr.com/tech/watchos-10s-new-hiking-features-are-great-but-they-wont-replace-alltrails-yet). TechRadar's headline: loves the offline maps tools, but they "won't replace my Garmin". — [TechRadar](https://www.techradar.com/health-fitness/smartwatches/i-love-the-apple-watchs-new-offline-maps-tools-but-it-wont-replace-my-garmin). Coach magazine: "What Apple needs to learn from Garmin's map features". — [Coach](https://www.coachweb.com/gear/fitness-trackers/heres-what-apple-needs-to-learn-from-garmins-map-features)

### Inferences
- Apple's mental model, which users learn: plan and download on iPhone, sync to watch, follow on watch with turn haptics. An Organic Maps watch app should follow the same "prepare on phone, mirror to watch" flow and wording ("Offline Maps", "Sync with Apple Watch").
- Apple's offline maps are region-limited and its topo/hikes are US-centric. Worldwide OSM coverage with contours and hiking paths is a concrete advantage.
- Apple Maps does not show the route inside a running workout, so the combined experience is still unclaimed.

### Gaps
- The exact watchOS version that introduced on-watch storage ("Sync with Apple Watch" / "On This Watch") could not be confirmed. It appears in the watchOS 27 guide, and the watchOS 26 guide page was truncated. **[unsure]** whether it arrived in 11, 26 or 27.
- Turn-by-turn haptic patterns (distinct taps for left and right turns) are **[from memory]** a long-standing Maps behavior on watch. No source was fetched for them.
- Which regions have Apple offline maps and topo outside the US was not checked.

## 3. Compass app: Backtrack, waypoints, elevation alerts, auto waypoints

### Takeaway
Compass (redesigned in watchOS 9, auto-waypoints in watchOS 10) is Apple's off-grid safety-navigation tool. It offers manual waypoints, Backtrack breadcrumbs, elevation alerts, and automatic "last cellular connection" and "last Emergency SOS available" waypoints. In watchOS 26, Smart Stack proactively suggests Backtrack when there is no connectivity.

### Cited Findings
- watchOS 9: Compass waypoints and route tracking to retrace steps, on Apple Watch SE and Series 6 or later. — [Apple Support, Compass (watchOS 9)](https://support.apple.com/en-asia/guide/watch/apd1cd7aad2c/9.0/watchos)
- watchOS 10: two automatic waypoints in Elevation view, one for the last cellular connection and one for where Emergency SOS was last available. Cellular waypoints need an iPhone with a cellular plan on iOS 17 or later. Emergency-call waypoints exist only in the US, Canada and Australia. — [Apple Support, Compass waypoints (watchOS 10)](https://support.apple.com/en-kg/guide/watch/apd4d10b939e/10.0/watchos)
- Elevation alerts: set a target elevation and get an alert when you exceed it. Waypoints, elevation alerts and Backtrack are not supported on Series 5. — [Apple Support, Compass on Ultra](https://support.apple.com/en-ae/guide/watch-ultra/apd1cd7aad2c/watchos); [Apple Support 105073](https://support.apple.com/en-ca/105073)
- Backtrack: start manually (Compass > Backtrack > Record Path), or with the Action button on Ultra. It shows a path back to the start (white dot) and is meant for remote areas. It doesn't account for elevation changes or obstacles. — [Apple Support, Use Backtrack](https://support.apple.com/guide/watch/use-backtrack-to-retrace-your-steps-apd25bfcec3f/watchos)
- watchOS 26 Smart Stack hints include "a Backtrack hint in areas without connectivity". — [Apple Newsroom, watchOS 26](https://www.apple.com/newsroom/2025/06/watchos-26-delivers-more-personalized-ways-to-stay-active-and-connected/)

### Inferences
- Users know "Backtrack" as the term for retracing a path. A third-party "return to start" feature should use similar wording and placement, such as an Action button option.
- The automatic "last cell signal" waypoint is a cheap, high-value safety idea to mirror on a map: show where you last had signal.

### Gaps
- Exact rules for automatic Backtrack (Apple says it may start on its own when you are far from Wi-Fi) were not confirmed in this pass. **[from memory]**
- Waypoint symbols and colors, and whether Compass waypoints sync to Maps, were not checked.

## 4. Safety: Fall detection, Crash detection, Check In, ETA sharing, Emergency SOS, Siren, satellite

### Takeaway
Check In moved to the watch in watchOS 11 and works with workouts (notify a friend when a workout ends). Apple Watch Ultra 3 (watchOS 26, September 2025) adds Emergency SOS, Find My location and Messages via satellite. Fall detection, Crash detection and the Ultra Siren are older system features that third-party apps cannot drive directly.

### Cited Findings
- Check In (watchOS 11) notifies a friend when you arrive, when a workout session completes, or after a timer. In the Workout app, swipe right and tap Check In. Both people need watchOS 11 or later or iOS 17 or later. — [Apple Support, Check In](https://support.apple.com/guide/watch/apd7f329202c); [MacRumors](https://www.macrumors.com/2024/06/19/watchos-11-supports-workout-check-in/)
- Ultra 3 satellite (watchOS 26): Messages via satellite (texts, emoji, Tapbacks; end-to-end encrypted; no media or groups; for casual use, not emergencies), Find My location every 15 minutes, and Emergency SOS via satellite. Free for 2 years. Messages via satellite is available in the US, Canada, Mexico and Japan. Find My and Messages need a network plan. — [Apple Support 125127](https://support.apple.com/en-au/125127); [Apple Newsroom Ultra 3](https://www.apple.com/au/newsroom/2025/09/apple-introduces-apple-watch-ultra-3/); [Engadget](https://www.engadget.com/wearables/apple-watch-ultra-3-a-closer-look-at-its-satellite-communications-tools-120012387.html)
- Emergency SOS via satellite in Mexico requires watchOS 26.0.1, and in Andorra and Iceland watchOS 26.4. — [Apple Support 125127 search summary](https://support.apple.com/en-au/125127)

### Inferences
- A third-party workout app does not need its own SOS. It should not hide or block system safety surfaces. Checking whether Check In reacts to third-party HealthKit workout sessions would decide whether "End workout" in our app triggers the friend notification. **[unsure]**

### Gaps
- Fall detection (Series 4+, on by default during workouts for some ages), Crash detection (Series 8/Ultra, 2022), the Ultra 86 dB Siren and "Share ETA" on watch are **[from memory]** only. No source was fetched in this pass.
- Whether Check In works with third-party workout sessions: no source found.

## 5. System surfaces for third-party apps (API names and constraints)

### Takeaway
A third-party watch app can reach the watch face (WidgetKit complications), the Smart Stack (relevant widgets via `RelevantContext`/RelevanceKit, Live Activities from the iPhone app since watchOS 11), Control Center and the Ultra Action button (Controls, watchOS 26), double tap (`handGestureShortcut(.primaryAction)`, watchOS 11), and Smart Stack workout suggestions (HealthKit workouts with routes, watchOS 26). Independent watch apps also get MapKit search and routing (watchOS 26).

### Cited Findings
**Complications / widgets**
- Widgets can get APNs push updates starting with watchOS 26 (all WidgetKit platforms). Apple recommends moving ClockKit complications to WidgetKit. — [WWDC25 What's new in watchOS 26](https://developer.apple.com/videos/play/wwdc2025/334/)
- Interactive widgets (watchOS 11): Buttons and Toggles in all watchOS widget families, `perform()` on the intent, and `requestConfirmation()` with `.lowConfidenceSource`. `AccessoryWidgetGroup` in `accessoryRectangular` holds a Label plus up to 3 views. — [WWDC24 What's new in watchOS 11](https://developer.apple.com/videos/play/wwdc2024/10205/)

**Smart Stack relevance**
- watchOS 11: implement `relevances()` in the TimelineProvider, returning `WidgetRelevances` of `WidgetRelevanceEntry(RelevantContext)`. Contexts: date, inferred/precise location, sleep, fitness (for example `.activityRingsIncomplete`). Call `invalidateRelevances` when data changes. A widget is not guaranteed to appear. — [WWDC24 10205](https://developer.apple.com/videos/play/wwdc2024/10205/)
- watchOS 26 RelevanceKit adds point-of-interest categories (`RelevantContext.location(category:)`, which returns nil if the category is unsupported). `RelevanceConfiguration` "relevant widgets" appear only in the Smart Stack and can show several views. Use `.associatedKind(...)` to avoid duplicating a timeline widget. Return an empty `recommendations()` to make widgets user-configurable on watchOS 26. Location relevance requires the user's location permission. — [WWDC25 334](https://developer.apple.com/videos/play/wwdc2025/334/); [Apple Newsroom watchOS 26](https://www.apple.com/newsroom/2025/06/watchos-26-delivers-more-personalized-ways-to-stay-active-and-connected/)
- **Workout suggestions in Smart Stack (watchOS 26):** HealthKit-recording apps can be suggested. Requirements: correct `HKWorkoutActivityType`, accurate start and end times, and route data via `HKWorkoutRouteBuilder` during the workout. — [WWDC25 334](https://developer.apple.com/videos/play/wwdc2025/334/)

**Live Activities**
- watchOS 11: Live Activities from the iOS app appear in the watch Smart Stack with no watch app needed, using the Dynamic Island leading/trailing views. Add `.supplementalActivityFamilies([.small])` to the `ActivityConfiguration` for a custom watch layout, and read `activityFamily` from the environment. — [WWDC24 10205](https://developer.apple.com/videos/play/wwdc2024/10205/)
- watchOS 26: the Smart Stack holds Controls, Widgets and Live Activities. Apple's guidance: Live Activity for events with a clear start and end. — [WWDC25 334](https://developer.apple.com/videos/play/wwdc2025/334/)

**Controls (Control Center, Smart Stack, Action button) — watchOS 26**
- Built with WidgetKit `ControlWidget`, with a symbol, title and tint. iOS controls appear on the watch even without a watch app and run on the iPhone. Controls that foreground the iPhone app are not shown. Watch-app controls run on the watch. Configurable via `AppIntentControlConfiguration` + `AppIntentControlValueProvider` + `.promptsForUserConfiguration()`. — [WWDC25 334](https://developer.apple.com/videos/play/wwdc2025/334/); [Apple Newsroom watchOS 26](https://www.apple.com/newsroom/2025/06/watchos-26-delivers-more-personalized-ways-to-stay-active-and-connected/)

**Double tap / gestures**
- Double tap since watchOS 10.1 (Series 9/Ultra 2). — [Apple Newsroom Oct 2023](https://apple.com/pt/newsroom/2023/10/apple-watch-double-tap-gesture-now-available-with-watchos-10-1)
- watchOS 11: `.handGestureShortcut(.primaryAction)` on a Button or Toggle. Only one primary action at a time. If the control is off-screen, the system scrolls instead of triggering it. Don't combine with scroll views that already use double-tap scrolling. List, ScrollView and vertical TabView scroll automatically. — [WWDC24 10205](https://developer.apple.com/videos/play/wwdc2024/10205/); [Apple docs, Enabling double tap](https://developer.apple.com/documentation/watchos-apps/enabling-double-tap)
- watchOS 26 wrist flick (Series 9/10, Ultra 2) dismisses notifications and calls and returns to the watch face. It is a system gesture; no app API was described. — [Apple Newsroom watchOS 26](https://www.apple.com/newsroom/2025/06/watchos-26-delivers-more-personalized-ways-to-stay-active-and-connected/)
- watchOS 27: a single tap selects a widget in the Smart Stack, and the app grid becomes dynamic with Siri-suggested apps. — [Apple Support watchOS 27](https://support.apple.com/guide/watch/whats-new-in-watchos-27-apdb93ea3872/watchos)

**HealthKit workout sessions and mirroring**
- watchOS 10 / iOS 17: start a workout on iPhone to launch the watch app with a configuration. Call `startMirroringToCompanionDevice` on the watch after starting the primary `HKWorkoutSession`. HealthKit launches the iPhone app in the background and gives it ~10 s to start a Live Activity and set the mirroring handler. Two-way data exchange is supported. Sample: "Building a multidevice workout app". — [WWDC23 10023](https://developer.apple.com/la/videos/play/wwdc2023/10023/); [Apple sample](https://developer.apple.com/tutorials/data/documentation/healthkit/building-a-multidevice-workout-app.md)
- In iOS 17, the iPhone could not own a primary session; the watch was primary. — [Apple Developer Forums 740630](https://developer.apple.com/forums/thread/740630). WWDC25 session 322 covers workouts on iOS/iPadOS 26 (**[from memory]**: iPhone can now run its own `HKWorkoutSession`) — [WWDC25 322](https://developer.apple.com/videos/play/wwdc2025/322/)
- watchOS 27 adds a Workout Zones API (HealthKit). — [DC Rainmaker watchOS 27](https://www.dcrainmaker.com/2026/06/apple-watchos27-new-features-detailed.html); [WWDC26 watchOS Group Lab](https://developer.apple.com/videos/play/wwdc2026/8014/)

**MapKit on watch**
- watchOS 26: independent watch apps get MapKit local search, routes (driving, walking, cycling) and SwiftUI route overlays. — [WWDC25 334](https://developer.apple.com/videos/play/wwdc2025/334/)

**Platform changes**
- watchOS 26: Series 9+ and Ultra 2 run arm64. Use "Standard Architectures". Watch Float/Int/pointer math differences. — [WWDC25 334](https://developer.apple.com/videos/play/wwdc2025/334/)
- watchOS 26 runs on Series 6+, SE 2 and all Ultras, with iPhone 11+ on iOS 26. — [Apple Newsroom watchOS 26](https://www.apple.com/newsroom/2025/06/watchos-26-delivers-more-personalized-ways-to-stay-active-and-connected/). watchOS 27 drops Ultra 1, Series 8 and SE 2. — [DC Rainmaker watchOS 27](https://www.dcrainmaker.com/2026/06/apple-watchos27-new-features-detailed.html)

### Inferences
- Priority surfaces for an offline-map workout app:
  1. `HKWorkoutSession` + `HKWorkoutRouteBuilder` with the correct activity type, which also makes the app eligible for Smart Stack workout suggestions.
  2. An Action button / Control Center `ControlWidget`, such as "Start hike" or "Mark waypoint".
  3. `handGestureShortcut(.primaryAction)` for lap/waypoint or pause.
  4. A small Live Activity from the iPhone app for phone-started navigation, with a watch-specific `.small` layout.
  5. A RelevanceKit widget (location relevance near the saved route start).
  6. WidgetKit complications in place of ClockKit.
- MapKit on watchOS 26 offers online search and routing only. For true offline use we must render our own map (Organic Maps core) rather than use MapKit.

### Gaps
- Not verified with fetched sources in this pass (all **[from memory]**):
  - Action button configuration for third-party workout apps (Ultra; App Intents `StartWorkoutIntent`, watchOS 9+).
  - `WKHapticType` values (`.notification`, `.directionUp`/`.directionDown`, `.success`, `.failure`, `.retry`, `.start`, `.stop`, `.click`, `.navigationLeftTurn`/`.navigationRightTurn`/`.navigationGenericManeuver`, added in watchOS 7 **[unsure]**).
  - Always On via `@Environment(\.isLuminanceReduced)` and `TimelineView` (watchOS 8+). In Always On the app updates about once per second at most.
  - Water Lock (no API to enable it; system-managed for swimming workouts).
  - Low Power Mode (watchOS 9; GPS and HR sampling reduced during workouts).
  - Siri / App Intents / Shortcuts on watch.
  - `WKExtendedRuntimeSession`.
- Whether third-party apps can offer "Extended / Max Extended Workout"-like modes through an API (watchOS 27) is unknown.

## 6. Apple HIG for watchOS: workouts, navigation, maps, haptics, onboarding

### Takeaway
The workout HIG asks for glanceable, relevant metrics during the session, easy-to-tap controls, clear start/stop feedback, honest messages when a sensor is unavailable, and a summary at the end. Very short sessions should be dropped or confirmed.

### Cited Findings
- "Use workout sessions to provide useful data and relevant controls." Avoid distracting people with irrelevant information. The watch keeps showing your app between wrist raises, so show the data people care about most. — [Apple HIG, Workouts](https://developer.apple.com/design/human-interface-guidelines/workouts)
- Show elapsed or remaining time, calories and distance, with controls such as lap or interval markers. Use large fonts, high contrast, and put the most important information first. Use a distinct look for an active workout. — [Apple HIG, Workouts](https://developer.apple.com/design/human-interface-guidelines/workouts)
- "Provide workout controls that are easy to find and tap." Give clear feedback when a session starts or stops. If a sensor is unavailable (for example, water blocking heart rate), explain what is still recorded, in language like the system Workout app. — [Apple HIG, Workouts](https://developer.apple.com/design/human-interface-guidelines/workouts)
- "Provide a summary at the end of a session." Consider Activity rings on the summary. Discard very short sessions automatically or ask whether to save them. Use Activity rings only for their documented purpose. — [Apple HIG, Workouts](https://developer.apple.com/design/human-interface-guidelines/workouts)
- watchOS 26 design: Liquid Glass. Toolbars and controls update automatically for apps built for watchOS 10+. Audit custom styles for legibility. — [WWDC25 334](https://developer.apple.com/videos/play/wwdc2025/334/)

### Inferences
- Copy the system Workout app's patterns: metric pages, swipe-right controls, a summary, and the system's wording for sensor states. This lowers learning cost.
- Keep the map page glanceable: few labels, high contrast, a large heading/route line, the next turn and distance.

### Gaps
- HIG pages on Maps, Haptics, Onboarding, Always On and watchOS layout were not fetched; the HIG site loads with JavaScript, and only the Workouts JSON was retrieved. The usual principles **[from memory]**:
  - Haptics: use them sparingly and consistently, matched to meaning.
  - Onboarding: keep it minimal and defer setup to iPhone, where possible.
  - Always On: hide sensitive data and reduce update frequency.
  - Maps: a watch map should show a small area around the user and keep interaction simple.
- Re-check against the live HIG pages before quoting.
