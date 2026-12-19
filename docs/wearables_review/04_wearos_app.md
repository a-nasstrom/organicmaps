# 04. Wear OS app and the Android phone side of the link

Review of branch `wearables` (head 8f941b8e), 2026-12-18/19, read-only. Scope: `android/wear/` (Kotlin/Compose,
JNI in `src/main/cpp`, manifest, gradle), `android/sdk/wear/{core,gms}`, `android/libs/wear-protocol(-gms)`, the
watch parts of `android/app/src` and `android/sdk/src`. Method: docs first (`docs/WEARABLES_WEAROS.md`), then the code.
Two sub-reviews were run (Compose UI layer; JNI/native bridge). Their main claims were spot-checked; one was refuted
(see "Checked and refuted"). In the tables, "V" means verified in code and "I" means inferred from platform behaviour
or not reproduced. Nothing was built or run. APK numbers come from the existing `android/wear/build/outputs`.

Path prefixes used below: `W/` = `android/wear/src/main/java/app/organicmaps/wear/`,
`C/` = `android/wear/src/main/cpp/app/organicmaps/wear/core/`, `G/` = `android/sdk/wear/gms/src/main/java/app/organicmaps/sdk/wear/gms/`.

## Snapshot

| What | Fact |
|---|---|
| Size | About 14.5k lines of Kotlin in `W/` (95 files), 3.3k lines of C++ JNI in `C/`, about 1.1k in the phone-side `sdk/wear` + protocol. Largest: `MapRenderer.kt` 845, `MapModel.kt` 827, `Navigator.kt` 688, `RouteScreens.kt` 637, `WearApp.kt` 527, `WearRouter.cpp` 523, `WearMap.cpp` 553, `AppState.kt` 471 |
| Architecture | No ViewModel. A process singleton `AppSession` (`W/AppSession.kt:35`) owns the renderer, model, navigator, sensors and the `AppState` god object. Compose reads `mutableStateOf` fields on these classes directly. One activity (`MapActivity`) plus `SwipeDismissableNavHost` |
| Threads | Main (UI, location callbacks, Health Services callbacks, Data Layer callbacks). Map render thread (`MapRenderer`, own Looper, owns `WearMap`). Router single-thread executor (`RouterThread`, owns `WearRouter`). WorkManager threads (downloads, catalog). Native search threads (call back into Java) |
| Services | `NavigationService` (FGS `location\|health`, START_NOT_STICKY). WorkManager `SystemForegroundService` (`dataSync`). No `WearableListenerService` on the watch |
| SDKs | minSdk 30, target 36, compile 37. Wear Compose M3 1.7.2, Health Services 1.1.0, play-services-wearable 19.0.0, WorkManager 2.10.5 |
| APK (beta, arm64 only) | 53.6 MB: dex 31.6 MB (3 files, **no R8**), `.so` 8.0 MB, `packed_polygons.bin` 5.6 MB, `resources.arsc` 3.8 MB, ICU 1.3 MB. `res/drawable` is 93 vector XMLs, 376 KB of source: **not** a size problem |
| Tests | 19 JVM unit test files in `android/wear/src/test` (pure Kotlin logic: camera, place, trail, workout clock/history, phone-route state, codecs). Robolectric and unit tests in `sdk/wear` and `wear-protocol-gms`. **No `androidTest`**, no tests of the services, Health Services, FGS, Data Layer on the watch, or of the C++ bridge. CI builds `:wear:assembleGoogleDebug` and runs the unit tests (`.github/workflows/android-check.yaml:147,181`) |
| Checked where | Emulators only (Wear OS 6/7.1, arm64). Per the docs, the 32-bit userspace that real watches run, battery, the rest detector and real device speed are all unmeasured (`docs/WEARABLES_WEAROS.md:95-103,191,300-301`) |

## Top issues (fix order)

| ID | Sev | Title | Conf |
|---|---|---|---|
| WEAR-01 | P0 | The location FGS starts without the location permission. Recording or navigating after refusing location crashes on Wear OS 5+ | med-high |
| WEAR-02 | P0 | A broken or truncated `.mwm` kills the app on every start. The core's `RegisterMap` is unguarded, and phone-sent maps get no size/hash check | high |
| WEAR-03 | P1 | Process death loses the running workout and navigation. The Health Services exercise keeps running until the next workout | high |
| WEAR-04 | P1 | The phone's route is put inline in the state DataItem (100 KB cap). A long route fails the whole item, including the NAVIGATION mode | high |
| WEAR-05 | P1 | Map downloads fall back to the Bluetooth proxy. There is no resume, no free-space check, and `unregisterNetworkCallback` may be called twice | high/low |
| WEAR-06 | P1 | Global catalog lock held during the BLAKE3 hash of a whole map, which stalls the render thread | high |
| WEAR-07 | P1 | Main thread blocks: a latch on `surfaceChanged` and a 2 s `awaitTermination` in `onDestroy` | high |
| WEAR-08 | P1 | Use-after-free risk: WearMap/DataSource can be destroyed while router work is still running | medium |
| WEAR-09 | P1 | No R8 (31.6 MB dex). JNI up-call keep rules are needed before turning it on | high |
| WEAR-10 | P1 | Ambient draws an overlay over live screens, which keep recomposing every second | high |
| WEAR-11 | P1 | `basicMarquee(iterations = Int.MAX_VALUE)` on every overflowing label | high |
| WEAR-12 | P1 | Access notes tear down the NavHost and the map surface in the middle of a session | high |
| WEAR-13 | P1 | The global density override shrinks 48 dp targets to about 41 dp and overrides the user's font scale on 192 dp watches | high |
| WEAR-14 | P1 | Phone link exists only in Google debug/beta phone builds. A protocol version mismatch fails silently | high |

## Findings

### Lifecycle, services, permissions

**WEAR-01 · P0 · FGS type `location` started without a location permission** (path V, platform rule I)
- `W/route/NavigationService.kt:21,29-33` always includes `FOREGROUND_SERVICE_TYPE_LOCATION`.
- It is started from `Navigator.onActiveChanged` (`W/AppSession.kt:118-123`).
- `Navigator.startWorkout` (`W/route/Navigator.kt:224-231`) checks no permission. STEM_2 or a long STEM_1 reaches it (`W/MapActivity.kt:99-110`, `W/AppSession.kt:161-168`). So does navigating from a start picked on the map (`planningStart`, `Navigator.kt:197`).
- Location access is only tracked in `MapModel.hasLocationAccess` (`W/map/MapModel.kt:322,702`).
- On API 34+ (Wear OS 5+) `startForeground` with type location and no runtime location grant throws `SecurityException`, so the app crashes.
- **Fix:** compute the FGS types from the granted permissions. Without location, either refuse to start a recording (show the access note) or run without the location type. Add a Robolectric test of `types()`.

**WEAR-03 · P1 · No recovery from process death mid-workout or mid-navigation** (V)
- `Workout`/`Recorder` live only in memory (`W/route/Workout.kt:39-41`, `W/route/Recorder.kt:14-27`). The service is `START_NOT_STICKY` and stops itself when `AppSession.current` is null (`NavigationService.kt:18-23`).
- An LMK kill, a crash (WEAR-01/02/08) or an update during a 3-hour hike loses the whole track, its history entry and the Health Connect export.
- Our Health Services exercise outlives the process. It is only ended when the *next* workout starts (`W/route/WorkoutSensors.kt:96-97`), so the HR/step sensors run until the user records again (battery).
- **Fix:**
  - Checkpoint the workout (samples, way, clock and pauses, type, route ids) to a small file every N samples. On `AppSession` creation, offer "Resume / Save / Discard".
  - At app start call `getCurrentExerciseInfoAsync` and end or adopt `OWNED_EXERCISE_IN_PROGRESS`.
  - Consider `START_STICKY` plus restoring from the checkpoint.

**WEAR-25 · P2 · Recreation and config-change gaps** (V)
- `MapActivity.onDestroy` → `AppSession.releaseIfIdle()` with no `isChangingConfigurations` check (`W/MapActivity.kt:144-147`). A locale or font change while idle tears down the renderer and the selection.
- After recreation, NavHost restores routes whose state is gone and draws an empty screen:
  - `Screen.PLACE` (`W/ui/WearApp.kt:144`, `state.selection?.let`)
  - `TRAIL` (`:274`)
  - `SUMMARY`: `:358` needs `history.items`, which only `WorkoutsScreen` loads.
- **Fix:** skip the release on config change. Pop to MAP when the required state is null. Load the history in SUMMARY.

**WEAR-38 · P2 · Notification/OngoingActivity churn** (V)
- `NavigationTask.build` (`W/route/NavigationTask.kt:87-118`) creates the channel and a new `OngoingActivity` on every update (at most every 5 s). The library expects `OngoingActivity.update(context, status)`.
- The channel title is `prefs_group_route`. Live Updates for Wear OS 7 are still to do (docs W3.5).
- **Fix:** build once and call `update()`. Create the channel once.

### Phone link (Data Layer)

**WEAR-04 · P1 · Route inline in the state DataItem** (V)
- The phone simplifies the route to 1 m (`android/app/src/main/java/app/organicmaps/routing/WatchRoute.kt:24-35`) and puts it as a `FloatArray` into the same item as the mode (`android/libs/wear-protocol-gms/.../WearNavigationDataMapCodec.kt:15`; `G/GmsWearNavigationPublisher.kt:128-137`).
- A DataItem is capped at 100 KB, about 12.8k points. A long car or bicycle route exceeds it, `putDataItem` fails (only logged), and the watch also misses `mode = NAVIGATION`.
- The Douglas–Peucker also runs on the phone's main thread, in Kotlin. The core already has DP.
- **Fix:** route as an `Asset`, or raise the tolerance until it fits under N points. Keep the mode in a separate tiny item. Use the core's simplification through JNI.

**WEAR-14 · P1 (product) · Link only in phone debug/beta; silent version mismatch** (V)
- `android/app/build.gradle:213-219` keeps `:sdk:wear:gms` (publisher, workouts to Health Connect, maps and lists for the watch) out of Google release. This is documented in `G/WearBridgeInitProvider.kt:12-16`.
- Every protocol (`WearNavigationData.VERSION`, `WearMaps`, `WearBookmarks`, `WearHealthData`) compares versions for equality and returns null on mismatch (`.../WearMapsCodec.kt:47`, `WearNavigationDataMapCodec.kt:22,35`). The user sees "phone not connected" instead of "update the phone app". The docs list this as left (`WEARABLES_WEAROS.md:354`).
- **Fix:** before any release, decide the release variant. Add a `min_version`/`version` capability or message so each side can say "update X".

**WEAR-15 · P2 · Stale "active watch UI" capability after watch process death** (V/I)
- `W/ActiveWearUiCapabilityOwner.kt:67` says local capabilities survive process death. `advertised` starts false in a new process, and nothing removes the capability at startup.
- While the phone navigates, it then sends details every 2 s (`G/WearNavigationDeliveryState.kt:123`) to a watch with no listener, which costs Bluetooth on both sides.
- **Fix:** `removeLocalCapability` once at process start (Application or first `AppSession`).

**WEAR-17 · P2 · Maps from the phone** (V)
- `W/maps/PhoneMaps.kt:31-43` accepts any file that closed normally: no size check against `WearPhoneMap.sizeBytes`, no hash (this feeds WEAR-02).
- The channel callback is registered only while `AppSession` lives (`AppSession.kt:191` stops it), so closing the app drops a transfer that takes many minutes. `pending` is in memory only, and there is no progress.
- The phone opens one channel per map concurrently (`G/WatchMaps.kt:41`).
- The id from the channel path becomes a file name unchecked (`PhoneMaps.kt:25`). The phone is trusted (same signing key), so this is P3.
- **Fix:** send the size and BLAKE3 in the request answer and check them before `install`. Queue the transfers serially. Receive in a `WearableListenerService` (`CHANNEL_EVENT`) so the transfer survives the app closing. Show progress from the file length.

**WEAR-39 · P3 · Health Connect hand-off details** (V)
- Records carry `clientRecordId` (`G/HealthRecords.kt:52`): good, idempotent.
- Workout items wait forever when the phone is older than Android 14 or never allows (`G/WatchWorkouts.kt:42`). The phone deletes the watch-owned item after the write (`:72`). Open question Q6.
- Route coordinates are float32 (`WearWorkoutDataMapCodec.kt` route lat/lons). The comment "within half a meter" holds only for |deg| < 64; at longitudes of 64–180 it is 0.85–1.7 m.

**WEAR-37 · P3 · The "gms split" is phone-only** (V)
- On the phone, `sdk/wear/core` (interface + no-op) / `sdk/wear/gms` is a real seam.
- The watch app depends directly on `wear-protocol-gms`, play-services-wearable and location (`android/wear/build.gradle:84-87`). The only fallback without Play services is `PlatformGps` (`W/map/LocationSource.kt:39-46`).
- This is fine for Wear OS, but matters for the planned standalone app: keep the Data Layer behind one `PhoneLink` interface on the watch too (today `PhoneLink`, `PhoneRoute`, `PhoneMaps`, `PhoneLists` and `HealthLink` each call `Wearable.*` directly).

### Map downloads

**WEAR-05 · P1 · Download robustness** (V; the double-unregister crash I/low)
- `FastNetwork` (`W/maps/MapDownloadWorker.kt:156-186`) waits 10 s for Wi-Fi or cellular, then `network = null` makes `url.openConnection()` use the default network.
  - On a phone-tethered watch that is the Bluetooth proxy (about 4 KB/s per the docs), so a 100 MB map takes hours under a foreground service.
  - The docs promise "send the user to the Wi-Fi settings when none comes" (`WEARABLES_WEAROS.md:149`). The code does not.
- No HTTP Range resume: `temp` is deleted in `finally` (`:63-65`), so a failure at 95% restarts from zero. `Result.failure()` is returned with no `retry()`/backoff.
- No free-space check before writing 50–500 MB.
- Low confidence: after the `requestNetwork(..., timeout)` path calls `onUnavailable`, the framework unregisters the callback. `release()` (`:186`) then calls `unregisterNetworkCallback` again, which can throw `IllegalArgumentException` from `finally` and turn a success into a failure. Check on an emulator with Wi-Fi off.
- `ExistingWorkPolicy.REPLACE` (`W/maps/MapDownloads.kt:67`) is guarded by `states`, so this is OK.
- **Fix:** no fast network → fail fast with a "Connect to Wi-Fi" state and a settings intent. Resume with `Range`. Check `StatFs`. Retry with backoff. Wrap `release()`.

### Native bridge, threading, memory (from the JNI sub-review; key paths re-checked)

**WEAR-02 · P0 · Unguarded map registration** (V)
- `libs/wearable/wearable_framework.cpp:89-93`: `m_dataSource->RegisterMap(...)` has no try/catch. The phone guards the same call (`libs/map/features_fetcher.cpp:58-62`, `catch (RootException)` → `BadFile`).
- No JNI function in `C/WearMapJni.cpp` catches. An exception crossing JNI calls `std::terminate`.
- The startup scan registers every file in `files/maps` (`W/map/MapRenderer.kt:~159`). One bad file therefore means a crash loop, and the user cannot delete the map from the UI.
- CLAUDE.md requires registration to survive broken files. The iOS bridge (`MWMWatchMap.mm`) has the same gap.
- **Fix:** catch `RootException` in `WearableFramework::RegisterMap`, log it, return false. Add a `wearable_tests` case with a truncated mwm.
- Also: `C/WearLibraryJni.cpp:116` catches only `DeserializeException`, so a `Reader` exception from bad KML sent by the phone terminates the app (P2).

**WEAR-06 · P1 · Catalog mutex held during the hash** (V)
- `C/WearCatalog.hpp:15-19` locks for the whole lambda, and `C/WearCatalogJni.cpp:145-151` runs `CheckDownloadedFile` (BLAKE3 of the whole file) inside it.
- The render thread takes the same lock in `WearMap::UpdateRegions` (`C/WearMap.cpp:527`) and `GetMissingMapAt` (`:539`, posted after every camera rest). Panning freezes for the length of the hash.
- **Fix:** read the expected size/hash under the lock, hash outside it. The same applies to terrain.

**WEAR-07 · P1 · Main-thread blocking** (V)
- `MapRenderer.kt:185-197` uses an unbounded `CountDownLatch.await()` for both `surfaceChanged` and `surfaceDestroyed` (`W/map/MapSurfaceView.kt:124,130`). The posted runnable composes a frame and rasterizes tiles in batches of up to 100 ms. At cold start it queues behind `WearCore.init`, map registration and the catalog load.
- `RouterThread.release` (`W/route/RouterThread.kt:85-92`) waits up to 2 s on main in `onDestroy`.
- Together these are an ANR or jank risk on a 32-bit A53 watch.
- **Fix:** only `surfaceDestroyed` should wait. Post tile rasterization. Release the router asynchronously, but see WEAR-08.

**WEAR-08 · P1 · Destruction order** (V path, frequency I)
- `AppSession.release` (`W/AppSession.kt:188-195`) calls `navigator.release()`, which gives up after 2 s, and then `renderer.release()`, which destroys `WearMap` and its DataSource.
- `WearRouter` holds a `DataSource &` (`C/WearRouter.hpp:123`). Long non-cancellable jobs (FindAhead/FindTrails/loops/composition) can still be running.
- `mapHandle` is never reset (`MapRenderer.kt:~101,438`).
- **Fix:** destroy `WearMap` from the router thread after `nativeDestroy`, or join without a timeout after cancel.

**WEAR-21 · P2 · JNI exceptions and init race** (V)
- No `ExceptionCheck` after up-calls: `C/WearMapJni.cpp:73` (text measure), `C/WearPlatform.cpp:167` (string lookup, also from search threads), `C/WearSearchJni.cpp:81`, `C/WearRouterJni.cpp:264`.
- `WearStrings.context` is a non-volatile `lateinit` written on the render thread (`W/core/WearStrings.kt:13`). Main-thread calls such as `nativeFormatDistance` can run before `WearCore.init`, which ends in an `UninitializedPropertyAccessException` pending inside JNI.
- The locale is fixed at first init (`W/core/WearCore.kt:15`).
- **Fix:** call `WearCore.init` in `Application.onCreate`. Add a `CallJava` helper that checks and clears exceptions.

**WEAR-22 · P2 · Data race on the TTS locale** (V)
- `RouterThread.recalculatingText`/`arrivedText` (`RouterThread.kt:66-69`) are called on main (`W/route/Guide.kt:181,227`), while `setVoiceLocale` replaces `m_getCurLang` on the router thread (`libs/routing/turns_tts_text.hpp:49`).
- The comment in `C/WearRouter.hpp:47-48` ("from any thread") is wrong.
- **Fix:** produce these texts on the router thread and cache them in Kotlin.

**WEAR-29 · P2 · Modified UTF-8 into the core** (I)
- Every `jstring` goes through `GetStringUTFChars` (for example `C/WearMapJni.cpp:30`, `C/WearSearchJni.cpp:33`), so emoji in bookmark names or queries arrive as CESU-8. The phone's `jni::ToNativeString` has the same issue (pre-existing).
- **Fix:** one helper with `GetStringChars` and UTF-16→UTF-8.

**WEAR-30 · P2 · Tile hot path** (V code, gain I)
- The tile path is DisplayList → `std::vector` with no `reserve` → `NewByteArray` copy → Kotlin parse → software Canvas on a 512² ARGB bitmap (`C/WearMap.cpp:84-119`, `W/map/TileRasterizer.kt:25-40`).
- Hillshade is pushed byte by byte. Visible tiles and the user frame are computed twice per compose (`MapRenderer.kt:633-660` vs `C/WearMap.cpp:364-366`).
- Rasterization runs on the vsync-drawing thread.
- The 24-tile LRU of 512² ARGB is about 24 MB of Java/bitmap heap on watches with a 48 MB heap guarantee (CDD). Consider RGB_565 for opaque tiles or 384 px.
- **Fix:** reuse direct buffers and dedupe the visible-tile computation. Later, rasterize on a worker once `RenderTile` is shown to be thread-safe (Q3).

**WEAR-34 · P3 · float32 coordinates** (V)
- Routes, tracks, highlights and loops cross JNI as float lat/lon (`C/WearRouter.cpp:44-53`, `C/WearRouterJni.cpp:106-116`, `C/WearLibraryJni.cpp:96`), and the phone route too (WEAR-04). That is 1–1.7 m quantization east of 64°, visible at zoom 18–19 as jagged lines.
- **Fix:** doubles or Mercator ints.

**WEAR-35 · P3 · Native nits** (V)
- 2394 exported dynamic symbols, only 114 `Java_*`. Use `-Wl,--exclude-libs,ALL` plus a version script; this also shrinks the `.so`.
- `GetObjectClass` local ref leak (`C/WearRouterJni.cpp:260`).
- `NewByteArray` is not null-checked.
- `MapRenderer.setMarks` lacks the `map == 0L` guard (`:305-318`).
- Dead `GuiThread` stub that would dereference null (`C/WearPlatform.cpp:214-229`). `GetBatteryLevel() = 100` with a stale "W2" comment.
- Counts in `nativeSetHighlight`/`nativeSetTracks` are not ASSERTed against the point count (`C/WearRouterJni.cpp:451,478`).

### Compose UI (from the UI sub-review; F-numbers refer to it, key items re-checked)

**WEAR-10 · P1 · Ambient is an overlay** (V)
- `W/ui/WearApp.kt:36-41` keeps `Screens(state)` composed and draws `AlwaysOnScreen` over it. Only `MapScreen` stops in ambient (`W/ui/MapScreen.kt:83`).
- NavigationScreen's `MetricTiles` keeps a 1 s ticker (`W/ui/MetricTiles.kt:45-54`), marquees and HR/GPS-driven recompositions running under the black overlay. This defeats the once-a-minute AOD design.
- Dialogs (`StopDialog`, `MessageDialog`, `PointDialog`, all Wear M3 `AlertDialog`) are not gated on ambient (only `BackAtStartDialog` is, `WearApp.kt:100`). If they are separate windows, they stay bright on AOD (F9, medium confidence).
- **Fix:** when `ambient != null`, do not compose `Screens` (keep the NavController hoisted so the back stack survives). Gate every dialog and `rememberSecond` on a `LocalAmbient`.

**WEAR-11 · P1 · Infinite marquee** (V)
- `W/ui/ListRows.kt:58-59` `basicMarquee(iterations = Int.MAX_VALUE)` is used by list rows, metric tiles and turn/status panels (`W/ui/NavigationBars.kt:145,174`). Every overflowing label produces frames forever.
- The user chose "labels never wrap, marquee" (product decision); this keeps it.
- **Fix:** 2–3 iterations, restarted on tap, focus or text change. Never in ambient.

**WEAR-12 · P1 · Access notes replace the NavHost** (V)
- `W/ui/WearApp.kt:63-80` `return@AppScaffold` runs before `rememberSwipeDismissableNavController()`.
- The sensors note comes mid-session (`W/MapActivity.kt:162,175`). It drops the back stack, every `remember`ed screen state and the map `SurfaceView`, and the user returns to a fresh map.
- **Fix:** keep the NavHost always composed. Show notes as an overlay or as nav destinations.

**WEAR-13 · P1 · Density override** (V)
- `W/ui/WearApp.kt:52-56`: `Density(density * min(1, widthDp/227), fontScale)`.
- On 192 dp watches, the 48 dp targets (`MapButtons.kt`, `MapScreen.kt:296`, M3's minimum interactive size) become about 41 physical dp, failing Wear quality. Text is 15% below the user's chosen font scale.
- Code mixing `LocalConfiguration.screenHeightDp` (unscaled) with scaled dp is off by 15% (`W/ui/ListRows.kt:45`, and M3's responsive paddings).
- This implements the user's wish that the small watch should look like watchOS 40 mm. Keep the look, change the mechanism.
- **Fix:** a `LocalWatchScale` applied to the app's own layout constants and typography, with touch targets kept at 48 dp physical and never below the user's fontScale. Verify with screenshots on the 192 dp AVD.

**WEAR-18 · P2 · Blocking work on main** (V)
- `W/library/Library.kt:111-125` `store()` (AtomicFile + fsync) runs on heart taps, STEM marks and phone-list imports. `Library.load()` parses every list inside `AppSession` init, which is inside `MapActivity.onCreate` (`AppSession.kt:74-79`).
- `W/ui/SummaryScreens.kt:108` runs `summary.analysis()` (native over all samples) inside `remember` during composition, keyed on the whole `MapSettings`.
- **Fix:** a single IO executor (as `WorkoutHistory` already does, `W/route/WorkoutHistory.kt:23-47`). Analysis in a `LaunchedEffect` off main, keyed on `(id, splitMeters, maxHR)`.

**WEAR-24 · P2 · God classes** (V)
- `W/ui/AppState.kt` (471 lines, 10 constructor dependencies, `@Suppress("LongParameterList")`) mixes selection and hit-testing, pin, phone-route display, the missing-map debounce on a raw `Handler`, the marks layer, sharing, saving, permission flags and ambient. Every screen takes the whole `AppState`.
- `MapModel` (827) and `MapRenderer` (845) are large but cohesive.
- **Fix:** split out `SelectionState`, `MapMarks`, `PhoneRouteState` and `AccessState`. Keep `AppSession` as the documented state holder; no ViewModel is needed.

**WEAR-26 · P2 · Main-action (STEM / double pinch) registration** (V structure, timing I)
- `MainActions` is a LIFO (`W/ui/MainAction.kt:25-42`). It is registered from inside lazy items (`RouteScreens.kt:133`) and from a loop without `key` (`PlaceButtons.kt:33`).
- Scrolling, prefetch and the swipe-back transition (both screens composed) can leave the wrong action on top, so STEM acts on the screen underneath.
- **Fix:** one registration per `NavBackStackEntry`, active only while it is RESUMED.

**WEAR-28 · P2 · Compass-rate recomposition** (V)
- `state.north` is read in composition (`MapScreen.kt:271`, `MapButtons.kt:79` `Modifier.rotate`, `NavigationBars.kt:69`). It is published on every change of at least 1° (`W/map/MapModel.kt:~735`).
- **Fix:** pass `() -> Float` and read it in `graphicsLayer { rotationZ = … }`.

**WEAR-33 · P3 · Strings and a11y** (V)
- Hard-coded `"Z$it"` (`MetricTiles.kt:150`), `"♥ "`, `" /"+km` (`:204`), `"  ›"`, `"↗ "`, and the letters `"A"/"B"` (`AppState.kt:459-460`).
- Mixed `Locale.US`/`Locale.getDefault()` digits.
- The turn sign and AOD step have no spoken direction (`NavigationBars.kt:110,125,148`, `AlwaysOnScreen.kt:150`). Metric tiles are clickable no-ops (`MetricTiles.kt:91`).
- `DateFormat.getTimeFormat` is created every second, and `nativeArrivalLight` is called every second per tile (`MetricTiles.kt:120,168,176`).
- `RouteOptionsScreen` re-reads JNI during composition with a `changes` counter (`RouteScreens.kt:528-571`). `MISSING_MAPS` is navigated without `launchSingleTop` (`WearApp.kt:385`).

### Power and battery (Wear-side only; the whole-system view is in `05_battery_power.md`)

**WEAR-16 · P2 · The power plan is not re-evaluated on system changes** (V)
- `W/map/PowerPlan.kt:36-47` reads `isPowerSaveMode` and the thermal status only when `MapModel.updatePower()` runs (`MapModel.kt:~688`), which happens on app-state changes.
- No `ACTION_POWER_SAVE_MODE_CHANGED` receiver or `addThermalStatusListener` (grep: none). Battery Saver turned on mid-hike changes nothing until the next screen change.
- iOS subscribes to both (`iphone/Watch/WatchApp/MapModel.swift:412`), so this is a parity gap.
- The core gets no battery level (`C/WearPlatform.cpp` `GetBatteryLevel()=100`), and `PowerState` has no battery field (`libs/wearable/power_policy.hpp:32-48`).
- **Fix:** register both listeners → `updatePower()`. Consider a battery-low input to the core shared with watchOS.

**WEAR-40 · P2 · GPS signal state not surfaced** (V)
- The docs say the fused provider's `onLocationAvailability` is used (`WEARABLES_WEAROS.md:141`). `W/map/LocationSource.kt:68-73` only overrides `onLocationResult`.
- GPS loss under tree cover is detected only by staleness, if at all. Position callbacks run on the main Looper; this is acceptable.
- **Fix:** forward `onLocationAvailability(false)` into the model (show `--`, keep the last fix dimmed). Update the doc if staleness is the intended mechanism.

**WEAR-20 · P3 · Workout sampling** (V)
- Each kept sample copies the list (`samples + sample`, `W/route/Recorder.kt:24`). `nativeClimbs` runs over all samples on every kept sample (`W/route/Workout.kt:146,150`): at most 2000 doubles every 5 s, so cheap.
- The ascent is computed on the decimated list, so the total ascent shifts when samples are halved.
- **Fix:** a running ascent and descent in the core (`WorkoutRouteFilter` or similar); an `ArrayList` in `Recorder`.

### Build, APK, tests, docs

**WEAR-09 · P1 · No minification** (V)
- `android/wear/build.gradle` has no `buildTypes`. `groovy/common-config.gradle:14-19` declares debug/beta/release with no `minifyEnabled`. The beta APK has 31.6 MB of dex.
- Before enabling R8, keep everything native code looks up by name:
  - `WearStrings.localizedType`/`localizedString`/`numberSeparators` (looked up in `JNI_OnLoad`: if renamed, the library fails to load and the app does not start)
  - `WearMapNative$TextMeasurer.measure`, `SearchListener.onResults`, `RouterNative.Progress.onProgress`
  - all `external` functions
- Baseline and startup profiles are in docs W7, not done.
- **Fix:** add R8 for beta/release with a `proguard-rules.pro`, plus an instrumented smoke test that loads the library.

**WEAR-31 · P2 · Test gaps** (V)
- Not tested: `NavigationService` types (WEAR-01), workout begin/end with Health Services mocked, `MapDownloadWorker` (network fallback, hash failure), `PhoneMaps` install, `PhoneRoute` decoding of a large route, `AppSession` release order, and the C++ bridge (`C/*.cpp`: label throttle, turn mapping, KeepRoute, all untested).
- Everything was checked on emulators (arm64). Real watches run `armeabi-v7a` (`WEARABLES_WEAROS.md:95-101`), and no 32-bit run is recorded.
- **Fix:**
  - Robolectric tests for the service, the worker and `PhoneMaps`.
  - Move bridge logic into `libs/wearable` with `wearable_tests` (WEAR-23).
  - One instrumented smoke test (load the `.so`, render one tile, register a truncated mwm).
  - A device checklist for the 32-bit build.

**WEAR-23 · P2 · Logic duplicated with the Swift/ObjC++ bridge instead of the core** (V)
- Each item below exists in both bridges:

| Logic | Android | iOS |
|---|---|---|
| Label-placement throttle and shift | `C/WearMap.cpp:28,155-172,346-371` | `MWMWatchMap.mm:62-92,686-700` |
| `ToWatchTurn` table | `C/WearRouter.cpp:69-130` | `MWMWatchRouter.mm:78-95` |
| Pace profile in KeepRoute (1000 points) | `C/WearRouter.cpp:449-475` | (also in `MWMWatchRouter.mm`) |
| Composition "other > 90%" | `C/WearRouter.cpp:190` | `MWMWatchRouter.mm:843` |
| `kMaxTrails` 30, chart points 120 | `C/WearRouter.cpp:30,281` | `MWMWatchRouter.mm:48,778` |
| Search viewport 5 km | `C/WearSearchJni.cpp:23` | `MWMWatchSearch.mm:14` |

- Further copies in Kotlin:
  - guidance step priority `W/route/Guide.kt:75-96` (`CLOSE_TURN_M = 150`) vs `iphone/Watch/WatchApp/MapScreen.swift:217-250`
  - AOD refresh rule `W/ui/AlwaysOnScreen.kt:212-227`
  - pace/speed/elapsed formatting `W/ui/MetricTiles.kt:182-218`
  - the phone's route DP in Kotlin (WEAR-04)
- These drift silently, and the bridges have no tests.
- **Fix:**
  - `wearable::LabelPlacer`.
  - `wearable::RouteSession` (KeepRoute, pace, turn/result enums, composition rule).
  - `guidance::SelectStep(state, passing, lap, rerouting, daylight, nearAhead)` returning one enum both UIs render.
  - Formatting helpers next to `FormatDistance`.

**WEAR-32 · P2 · Docs vs code** (V)

| Doc claim | Code |
|---|---|
| W2: "send the user to the Wi-Fi settings when none comes" (`WEARABLES_WEAROS.md:149`) | Falls back to the default network (WEAR-05) |
| W1: `onLocationAvailability` (`:141`) | Not used (WEAR-40) |
| Parity table row W5 "Phone link" (`:422`) | Empty, though W5.1/W5.2 are marked done above. The phone side ships only in debug/beta (WEAR-14) |
| W3.5 done | Live Updates (Wear OS 7) left. Rest detector and battery not checked on a device (docs say so) |
| W4.3 done | "Telling that the phone is too old" left. Play Console data types left |
| W7 | Not started: R8, profiles, 32-bit speed, battery per hour |
| "Checked on the three emulators" | Emulator-only. No 32-bit, no real GPS, no motion sensor, no real Health Services |

## Checked and refuted (do not "fix")

- **UI sub-review claim:** "Kotlin shows the lap notice over rerouting or wrong way". This is false.
  - `W/ui/NavigationBars.kt:228-233` shows the lap only when `step == null` or the step is a `NextTurn` that is not close.
  - `Guide.step()` (`W/route/Guide.kt:75-96`) returns Rerouting, WrongWay or OffRoute first. Those block the lap, as on watchOS.
  - What remains is duplication, not a guidance bug.
  - One difference that may or may not matter: watchOS shows the daylight and near-ahead notices between the lap and the turn; check whether Kotlin's `step()` covers them (Q7).
- `res/drawable` "is large": 93 small vector XMLs (376 KB of source, largest 6 KB). This is not an APK factor. The real factors are the dex (WEAR-09), `packed_polygons.bin` 5.6 MB and `resources.arsc` 3.8 MB (50 languages of `types_strings.xml`, 1518 lines in `values/`).
- Health Connect duplicates on retry: prevented by `clientRecordId` (`G/HealthRecords.kt:52`).

## Good: keep as is

- **One core.** The watch uses the same `libs/wearable` + `cpu_render` as watchOS. The power plan, guidance, metrics, workout events, place info and catalog come from the core through JNI, not reimplemented (for example `W/map/PowerPlan.kt` is a thin mapper over `wearable::GetPowerPlan`).
- **Thread ownership.** One render thread owns `WearMap`, one router thread owns `WearRouter`, and every public method posts to its owner. Snapshot state is written on main only (sensors use `mainExecutor`; history posts to main). `Guide.update` drops fixes while one is still being processed (`isUpdating`). The router `WakeLock` has a 60 s timeout.
- **JNI basics.** `thread_local` env attachment with detach at thread exit (`C/WearPlatform.cpp:68-88`). Method IDs and global refs cached in `JNI_OnLoad`. Little-endian buffers with explicit `ByteOrder`. The search listener is swapped under a mutex, and stale results are dropped by `searchNumber`.
- **Downloads.** Hash-checked before an atomic rename. The old inode stays readable for the open mwm. Unique work per id. A `dataSync` FGS with progress.
- **Health Services usage.**
  - The app's own GPS is used with `isGpsEnabled=false`, so the track is the same with or without sensor access.
  - Another app's exercise is not ended by a navigation.
  - Our stale exercise is ended before a new one starts.
  - The FGS `health` type is added only with an access (`NavigationService.kt:28-33`).
- **Phone publisher** (`G/GmsWearNavigationPublisher.kt` + `WearNavigationDeliveryState`):
  - main-thread enforced
  - discovery tokens against late results
  - details sent only to watches that advertise an active UI, only while the source is fresh (30 s)
  - Robolectric-tested (372 lines)
- **Phone-side modules.** The `core` (no-op) / `gms` split is clean and keeps the phone app buildable without the watch link.
- **Lists and navigation.** Wear M3 `ScreenScaffold`/`TransformingLazyColumn` with rotary built in. Crown zoom with haptic ticks. `windowSwipeToDismiss=false` on the map theme. `BackHandler` steps back card → trail → route.
- **Always On.** Black screen, burn-in shift, a once-a-minute design and no map in AOD. The model is right; only WEAR-10 undermines it.
- **Navigation across activity recreation.** Navigation survives activity recreation through `AppSession` (keep that; fix WEAR-03 for process death).
- **Settings and decisions.** The access notes before the system dialogs (watchOS parity). `minSdk` 30, target 36. Standalone flag. The `KEYCODE_STEM_*` mapping.

## Open questions (with the files that settle them)

1. Does `MwmSet::Register` throw rather than return `BadFile` on a truncated mwm? Read `libs/indexer/mwm_set.cpp:57-90` and `libs/indexer/data_source.cpp` (`CreateInfo`). This decides WEAR-02's trigger. The phone's guard (`libs/map/features_fetcher.cpp:58`) implies it does.
2. Does `startForeground(type=LOCATION)` throw on API 34–36 without a runtime location grant? Check the Android 14 FGS-types docs, then run on the `OM_Wear_7` AVD: deny location, press STEM_2 (WEAR-01).
3. Is `WearableFramework::RenderTile` safe to call concurrently with overlay placement? Read `libs/wearable/wearable_framework.cpp` and `libs/cpu_render/tile_renderer.*`. This decides whether tiles can move off the draw thread (WEAR-30).
4. Do `LoopGenerator`, `FindAhead` and `FindTrails` honour `Cancel` quickly, and can they run past 2 s on 32-bit? Read `libs/wearable/route_generator.cpp:~247` and `C/WearRouter.cpp`. This sets the frequency of WEAR-08.
5. After a map is replaced at runtime (`W/ui/MapsState.kt:118-131`), does the router's `IndexRouter` keep stale `MwmHandle`s? Is the router told? Read `C/WearRouter.cpp` (`SetCountries`) and `W/route/RouterThread.kt:96-104`.
6. May the phone delete a DataItem the watch created (`G/WatchWorkouts.kt:72` `deleteDataItems(item.uri)`)? Check the play-services-wearable `DataClient.deleteDataItems` docs. If not, items pile up on the watch.
7. Does Kotlin's `Guide.step()` + `TopPanels` show the daylight (finish after sunset) and near-ahead notices with watchOS's priority? Compare `W/ui/MapScreen.kt:160-200` with `iphone/Watch/WatchApp/MapScreen.swift:217-252`.
8. Does Wear M3 1.7.2 `AlertDialog` open a separate window, so that it is not covered by the AOD overlay (WEAR-10)? Read `androidx.wear.compose.material3.Dialog`.
9. After `onUnavailable` from a `requestNetwork` with a timeout, does `unregisterNetworkCallback` throw `IllegalArgumentException` on API 34–36? Read `ConnectivityManager.CallbackHandler` (WEAR-05).

## Toward a finished product (3–6 months, Wear OS side)

- **Month 1, release blockers.**
  - WEAR-01/02/03 (crash and data-loss class).
  - R8 + profiles (WEAR-09).
  - A real 32-bit watch run with tile ms, frame time and battery per hour of navigation (Galaxy Watch 4/5 at 1.5 GB is the floor).
  - The phone-release variant decision (WEAR-14).
- **Month 2, reliability.**
  - Workout checkpointing with resume (WEAR-03).
  - Resumable downloads and a Wi-Fi prompt (WEAR-05).
  - Phone maps received in a listener service with size and hash (WEAR-17).
  - Version-mismatch UX.
  - Battery Saver and thermal listeners (WEAR-16).
- **Month 3, parity and glanceables.**
  - W6 Tile/Widget and complications.
  - Live Updates on Wear OS 7.
  - Step 19 (movement arrow), together with watchOS.
- **Months 4–6, toward the standalone outdoor app.**
  - Pull the duplicated bridge logic into `libs/wearable` (WEAR-23), so both watch UIs become thin.
  - A watch-side `PhoneLink` interface so the Data Layer can be swapped out (WEAR-37).
  - Split `AppState` (WEAR-24).
  - Instrumented smoke tests in CI on an emulator.
  - Fix the density/accessibility approach (WEAR-13).
  - Consider HR-based exercise auto-detection and Health Services' own `ExerciseRoute`/goals only if the product wants the system's workout tile integration.
