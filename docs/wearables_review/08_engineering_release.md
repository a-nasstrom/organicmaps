# 08. Engineering process, quality gates, release readiness (`wearables`)

Reviewer scope: git history and branch model, drift from upstream and the cost of syncing, CI, test inventory,
build reproducibility, localization pipeline, style/lint gates, dependencies and licenses, data accidentally
committed, docs accuracy. Snapshot: `wearables` = `fork/wearables` = `8f941b8e` (2026-12-18 20:08), repo is a
**shallow clone** grafted at `5ebf4f9b` (2026-12-02), so upstream history before that is invisible.

Legend: **[V]** verified by running a command or reading the code; **[I]** inferred. Severity: P0 release
blocker / data loss / wrong guidance, P1 big cost or wrong result, P2 quality/maintainability, P3 nit.

## 1. Facts (all [V])

| Item | Value |
|---|---|
| Merge base with `origin/master` | `328293b3` (2026-12-17). Local `master` is stale (`5ebf4f9b`, 2026-12-02); `git merge-base wearables master` gives `5ebf4f9b`, not `328293b3` as the brief says |
| Behind `origin/master` | 9 commits (kml/coding fixes, iOS iPad panels, `[strings] Regenerated`) |
| Ahead | 401 commits: 362 non-merge + 39 merges (4 upstream merges: 12-08, 12-14, 12-16, 12-18) |
| Diff vs base | 961 files, +306 505 / -1 118 (incl. ~120 k lines of generated strings/drawables) |
| New code | `libs/wearable` 7.2 k lines C++ (23 .cpp) + tests 4.5 k; `libs/cpu_render`; watchOS Swift 11.3 k + ObjC++ bridge 4.0 k; Wear OS Kotlin 17.2 k (96 files) + JNI C++ 17 files |
| Commit subsystems | `[ios]` 136, `[strings]` 92 (79 "Regenerated"), `[wearables]` 56, `[docs]` 40, `[android]` 27, `[routing]` 4, `[platform]` 2, `[cpu_render]` 2, `[base]`, `[wearable]`, `[watch]` 1 each |
| Signed-off-by | 362/362. Subjects > 80 chars: 0. Co-Authored-By Claude: 362/362. Single author |
| First-parent history | 275 linear commits up to 12-14 (the `wearables-spike-watchos` fast-forward), then only `--no-ff` merges of `wearables-<platform>-<topic>` branches, as `docs/WEARABLES.md:333-365` prescribes. Topic branches are deleted after merge (none left locally or on `fork`) |
| Fork on GitHub | `a-nasstrom/organicmaps`, **public**, default branch `master`; **GitHub Actions disabled** (`gh api .../actions/permissions` → `enabled:false`); `gh run list` empty; no PRs on the fork |
| Upstream PR from this work | organicmaps#14523 "[routing] Slow walkers down on graded trails" (OPEN since 12-09), branch `routing-trail-difficulty-time` |

## 2. Findings

### ENG-01 P0 — No CI ever ran on any watch code [V, high]
Evidence: fork Actions disabled (`{"enabled":false}`), `gh run list -R a-nasstrom/organicmaps` returns nothing; every
workflow triggers only on `push: branches: [master]` or `pull_request` (`.github/workflows/android-check.yaml:4-6`,
`build-cmake.yaml:6-7`, `ios-check.yaml:5-6`, `code-style-check*.yaml:5`, `strings-check.yaml:5-6`). `wearables` is
never `master` and no PRs are opened, so nothing runs even after Actions are turned on.
Why: all quality claims rest on local runs on one Mac. Linux GCC/Clang, Linux ARM and **Windows MSVC**
(`build-cmake.yaml` matrix includes `windows-2025-vs2026`) have never compiled `libs/wearable`/`libs/cpu_render`
(7 k+ lines of new C++ with C++23 features); the gates in ENG-05/ENG-06 already fail today.
Good news: upstream's workflows already cover most of it once enabled — `android-check.yaml:143-147` builds
`:wear:assembleGoogleDebug` and `:178-183` runs `:wear:testGoogleDebugUnitTest :sdk:wear:*`; `build-cmake` runs
`ctest -L omim-test`, which includes `wearable_tests` and `cpu_render_tests` (registered via `omim_add_test`,
not in the exclude list `CMakePresets.json:168-169`); `ios-check` builds scheme `OMaps`, which now depends on and
embeds `OMapsWatch` (`iphone/Maps/Maps.xcodeproj/project.pbxproj:4360,4367`).
Fix: enable Actions on the fork; add `wearables` to `on.push.branches` of build-cmake, android-check, ios-check,
code-style-check(-swift/-kotlin), detekt-check, strings-check (one-line edits, low merge risk) **or** open
`wearables-*` topic branches as PRs into `wearables` on the fork. Add `iphone/Watch/**` to ios-check paths if missing.
Add a cheap job: `xcodebuild -scheme OMapsWatch -destination 'generic/platform=watchOS Simulator' build`.

### ENG-02 P0 — iOS release identity: upstream team, bundle IDs, fastlane unaware of the watch [V, high]
Evidence: `iphone/Watch/Watch.xcodeproj/project.pbxproj:2046,2089` `DEVELOPMENT_TEAM = 9Z6432XD7L` (= upstream's
team, also `xcode/fastlane/Fastfile:124,133`); `:2069` `app.organicmaps.debug.watchkitapp`, `:2112`
`app.organicmaps.watchkitapp`; `Fastfile:63-93` lists profiles only for `app.organicmaps` and
`app.organicmaps.widgetextension`; `Info.plist` `CFBundleDisplayName` = "Organic Maps".
Why: TestFlight upload signs every embedded target; no profile for `*.watchkitapp` → export fails. The owner
cannot sign with upstream's team nor publish under `app.organicmaps`/"Organic Maps" (trademark), and the product
plan is a separately branded app anyway.
Fix: one xcconfig (e.g. `xcode/fork.xcconfig`) with `DEVELOPMENT_TEAM`, `BUNDLE_ID_PREFIX`, display name; derive
iPhone, widget and watch IDs from it (`$(BUNDLE_ID_PREFIX).watchkitapp`, `IPHONE_APP_BUNDLE_ID`); add the watch
identifier + HealthKit capability to the Fastfile `match`/`sigh` lists.

### ENG-03 P0 — watchOS app has no app icon and no privacy manifest [V, high for icon, medium for manifest]
Evidence: `iphone/Watch/WatchApp/Images.xcassets` holds only 4 imagesets, no `AppIcon.appiconset`; no
`ASSETCATALOG_COMPILER_APPICON_NAME` in `Watch.xcodeproj`; `find iphone -name PrivacyInfo.xcprivacy` → only
`iphone/Maps/PrivacyInfo.xcprivacy`.
Why: App Store Connect rejects a watch app without an icon at upload; the watch uses UserDefaults/file-timestamp
"required reason" APIs (core `platform`), so a separate executable needs its own manifest.
Fix: add AppIcon (single 1024 px watchOS icon) and a `PrivacyInfo.xcprivacy` in the watch target (copy reasons
from the iPhone one, add HealthKit/location data types).

### ENG-04 P1 — Android release identity and Play readiness [V, high]
Evidence: `android/wear/build.gradle:17-21` `applicationId rootProject.ext.appId` (= `app.organicmaps`),
signing via `android/groovy/application-signing.gradle:22-31` (`app/secure.properties`, not present);
no `minifyEnabled`/R8 for wear in any build type (`common-config.gradle:14-20` defines empty types) → the
2026-12-16 beta APK is 53.5 MB with 31.6 MB of dex (`unzip -l .../wear-google-beta.apk`); wear has no
`registerCheckApkPermissionsTasks` (only `android/app/build.gradle:320`) while it adds 17 permissions incl.
`BODY_SENSORS`, `health.READ_HEART_RATE`, `FOREGROUND_SERVICE_{LOCATION,HEALTH,DATA_SYNC}`
(`android/wear/src/main/AndroidManifest.xml`); the phone side of the link (`:sdk:wear:gms`, Health Connect
writes) is included only in `googleDebug`/`googleBeta` (`android/app/build.gradle:218-219`, upstream's
gating, unchanged) — **a googleRelease phone build has no watch link at all**.
Fix: own `applicationId`/key for the fork's product (phone and watch must share both for the Data Layer);
R8 + `shrinkResources` + baseline profile for wear release; apply the permission checker to `:wear`; decide
whether release ships `:sdk:wear:gms` (needs Play Health Connect declaration + foreground-service-type forms).

### ENG-05 P1 — strings-check gate fails today [V, high]
Evidence: `python3 tools/python/validate_translation_keys.py` → exit 1: "4 translation keys no longer used":
`watch_mark_place`, `watch_workout_walk`, `watch_workout_drive` (false positives: used as App Intents literals,
`iphone/Watch/WatchApp/WatchIntents.swift:12,14,66`, which the validator's regexes `tools/python/validate_translation_keys.py:46-60`
do not know) and `watch_start_workout` (really dead: only in generated `.strings`, translated in ~59 languages).
Fix: delete `watch_start_workout` from `data/strings/strings.txt` (+ `[strings] Regenerated`); teach the validator
`LocalizedStringResource = "key"`, `DisplayRepresentation(title: "key"`, `TypeDisplayRepresentation = "key"`, or
wrap those literals so an existing pattern matches.

### ENG-06 P2 — clang-format gate fails on 3 files; pre-commit hook not installed [V, high]
Evidence: `clang-format --dry-run --Werror` (v23.1.8, repo config) over the 145 added/modified C++/ObjC/Java
files: fails `libs/wearable/route_builder.hpp:69-70` (comment > 120 cols),
`iphone/Watch/WatchApp/Watch-Bridging-Header.h:3-6` (include order),
`android/app/src/main/java/app/organicmaps/bookmarks/BookmarksListFragment.java:1432` (line length).
`git config core.hooksPath` is empty, so `tools/hooks` (CLAUDE.md "Pre-commit hook") never ran.
Swift: `swiftformat --lint` on the 21 changed Swift files → 0 need formatting [V]. ktlint/detekt: not run
(binaries not installed); `:wear:ktlintCheck`/`:wear:detektCheck` exist (`android/groovy/common-config.gradle:45,65`).
Fix: `clang-format -i` those 3 files; `git config core.hooksPath tools/hooks`; run `tools/unix/ktlint_format.sh`.

### ENG-07 P1 — Upstream-sync and upstreaming risk: shared code edited outside the watch dirs [V, high]
Files edited that upstream owns (excluding pure generated strings). "Conflict" = chance an upstream merge
conflicts; "behaviour" = the edit changes the phone app too.

| File(s) | Change | Conflict | Phone behaviour change |
|---|---|---|---|
| `android/wear/**` (upstream's Wear companion, 69 files at base) | **Deleted** upstream `MainActivity.kt` (436 lines), `RemainingTimeFormatter.kt`, `MainActivityRobolectricTest.kt` (338 lines); rewrote `build.gradle` (+63), manifest (+58), minSdk 26→30 | **High** (modify/delete on every upstream wear change; upstream plans its companion, #12030) | Replaces upstream's watch app |
| `android/sdk/wear/{core,gms}`, `android/libs/wear-protocol{,-gms}` | +~250 lines: new keys, `WearBridge` sources, gms manifest +85 | Medium-high | Protocol additive & versioned |
| `libs/routing/edge_estimator.{c,h}pp`, `routing_options.{c,h}pp`, `index_router.cpp`, `fake_ending.cpp` | `RoutePreferences` (prefer flat ×3 climb, prefer paved ×2), settings read on every `CalculateRoute` (`index_router.cpp:476`), guides MWM guard, clamped fake ending | Medium | **Yes** for phone routes when settings set; fake-ending fix affects all |
| `libs/routing_common/pedestrian_model.cpp:141-146`, `vehicle_model.cpp:130-139` | sac_scale speed factors 0.3/0.13 (speed) and 0.65/0.4 (weight) on `highway-path-difficult/expert`; third-level type lookup | Medium (diverges from open PR #14523: same values, different comments) | **Yes**: phone pedestrian ETAs and route choice on graded trails |
| `libs/base/sunrise_sunset.*`, `libs/platform/platform_ios.mm`, `socket_apple.mm`, `platform_tests/distance_tests.cpp` | civil dusk; `WKInterfaceDevice` alias; sockets off on watch; region-independent test | Low | No |
| `android/sdk/.../RoutingController.java`, `android/libs/routing/.../NavigationService.java`, `android/app/.../MwmApplication.java`, `BookmarksListFragment.java`, `android/groovy/permission-checker.gradle`, `android/app/build.gradle`, `detekt.yml`, `.editorconfig` | route listener, wear details publishing (turn as `CarDirection.ordinal()`), registry, menu item, per-variant permissions, Composable naming | Low-medium | Phone publishes every route change/location |
| `iphone/Maps/Maps.xcodeproj/project.pbxproj`, `MapsAppDelegate.mm`, `MWMRoutingManager.mm`, `BookmarksListPresenter.swift`, `Bridging-Header.h` | embed + dependency on `OMapsWatch`, 1-3 line hooks | pbxproj **high** (upstream edits it constantly); `MapsAppDelegate.mm` is **already changed upstream** in the 9 pending commits (non-adjacent hunks → likely auto-merge) | iOS build now also builds the watch app + ~22 core libs for watchOS |
| `xcode/common.xcconfig`, `xcode/platform/platform.xcodeproj`, `xcode/omim.xcworkspace` | watchOS platforms, `ALLOW_TARGET_PLATFORM_SPECIALIZATION=YES` for every lib | Low | Every lib project now multi-platform |
| `data/strings/strings.txt` | 139 new keys × ~59 languages (+9.2 k lines) **and the `tags =` line of 157 existing keys** | Medium: any upstream edit of `en =`/comment of those 157 keys sits within git's 3-line context → conflict | No |
| `data/strings/types_strings.txt`, `android/sdk/.../types_strings.xml` (13 locales) | `type.psurface` en "Surface", 12 placeholder translations removed | Low | Phone shows "Surface" |
| `tools/unix/generate_localizations.sh` | 4 new outputs | Low | — |
| `CMakeLists.txt:273`, `libs/CMakeLists.txt` | `android/wear/src/main/cpp`, `cpu_render`, `wearable` | Low | — |

Why: the doc promise "our Wear OS code stays in our own directories so that upstream merges stay easy"
(`docs/WEARABLES_WEAROS.md:19-21`) is not what the code does (row 1). Routing edits change phone behaviour
without the routing integration/quality suites ever running (they are excluded from ctest, `CMakePresets.json:169`).
Fix: (a) move the fork's Wear app to its own module (`android/wearapp` or `android/watch`) and leave upstream's
`android/wear` untouched (or delete it in a single isolated commit and accept the modify/delete conflicts
consciously); (b) finish upstreaming the routing changes (PR #14523 + a `RoutePreferences` PR) so the fork carries
no diff there, and run `routing_integration_tests`/`routing_quality_tests` on the Carinthia maps before each
routing merge; (c) add the missing rows to the "seams" list (`docs/WEARABLES.md:302-331` lists 10 seams but
omits routing, routing_common, base, the Android phone files and the upstream wear module).

### ENG-08 P2 — Layering shortcuts compiled by path (seams 1 and 9 still open) [V, high]
Evidence: `libs/cpu_render/CMakeLists.txt:11-16` compiles `libs/drape_frontend/stylist.cpp` and
`relations_draw_info.cpp`; `libs/wearable/CMakeLists.txt:52-54` compiles `libs/map/relation_track.cpp`;
`libs/wearable/route_builder.cpp:3` includes `map/relation_track.hpp`; the same files are listed again in
`iphone/Watch/Watch.xcodeproj/project.pbxproj:619-620` and `iphone/Watch/scripts/run_core_tests.sh:14-15,27`.
`libs/wearable/README.md:9` says "Never on `map` or `drape`" — contradicted.
Why: (1) any binary that later links both `cpu_render` and `drape_frontend` (e.g. phone-rendered watch tiles,
desktop preview) gets duplicate symbols/ODR violations; (2) an upstream edit that makes `stylist.cpp` use drape
types breaks the watch build silently (no CI, ENG-01); (3) three build systems must be kept in sync by hand
(CMake, Watch.xcodeproj source list — all 23+5 .cpp present today [V] — and the test script).
Fix: do seam 1 (`indexer/feature_stylist.*`) and seam 9 (geometry part of `relation_track` into
`indexer` or `wearable`) as upstream PRs; generate the Xcode source list or add the libs as Xcode library
projects like the other core libs.

### ENG-09 P1 — Test inventory: app layers are untested [V, high]

| Layer | Code | Tests | Gaps |
|---|---|---|---|
| `libs/wearable` (C++) | 7.2 k lines | 165 `UNIT_TEST`s in 24 files, 4.5 k lines; real-map tests skipped without `OMIM_ROUTE_MAP`/`OMIM_LOOP_MAP`/`OMIM_SUBWAY_MAP` (silently pass) | guidance simulations with real maps never run in CI; no Windows/Linux compile |
| `libs/cpu_render` | renderer, placer, hillshade | 12 tests | no golden-image tests (`docs/WEARABLES.md:60` promises "Golden images in desktop tests and CI": absent) |
| Shared routing edits | — | `routing_preference_tests.cpp`, `fake_ending_test.cpp`, `vehicle_model_test.cpp` (+) | integration/quality suites not run |
| watchOS app Swift 11.3 k + `WatchCoreApi` ObjC++ 4.0 k | 0 test targets, no XCTest | `MapModel.swift` 1.6 k, `Navigator.swift` 1.4 k, `NavigationViews.swift` 2.0 k, `MWMWatchRouter.mm` 1.3 k lines all untested |
| iPhone side (`iphone/Maps/Core/Watch/*`) | WatchService.swift, MWMWatchDataSource.mm | 0 | protocol encode/decode (`iphone/Watch/Shared/WatchProtocol.swift`) untested |
| Wear OS Kotlin 17.2 k | 96 files | 19 files, 83 `@Test` (route 7, ui 5, map 2, library 2, root 3) | `maps/` (download worker with hash check, 503 lines) 0; `core/` JNI wrappers 0; JNI C++ (17 files) 0; no instrumented/Compose UI tests; upstream's Robolectric MainActivity test deleted |
| Android phone side | WatchRoute.kt, WatchBookmarksSource.kt, WatchMapsSource.kt | `WatchRouteTest.kt` (20 lines), sdk/wear tests | bookmarks/maps sources 0 |

Docs-to-tests link is honest: all 48 test names cited in `docs/WEARABLES*.md` exist [V].
Fix (cheapest value first): XCTest target for `WatchProtocol` round-trips and `MapModel` pure logic;
Kotlin tests for `MapDownloadWorker` (server fallback, size/hash rejection); a CI job with a small committed
real map (Carinthia extract) so the guidance simulations run, or keep `minsk-pass.mwm` scenarios as the gate;
a JNI smoke test (Robolectric can't load .so — use an instrumented test on the emulator job that already exists).

### ENG-10 P2 — Build reproducibility gaps [V/I]
- [V] Watch versions: `MARKETING_VERSION = 1.0`, `CURRENT_PROJECT_VERSION = 1` (`Watch.xcodeproj:2045,2059`) vs
  iPhone `2022.11.17`/`0`. Fastlane passes both as xcargs to all targets (`Fastfile:153-154`) so CI archives
  match; a local Xcode archive does not → "CFBundleVersion mismatch" at validation. Fix: inherit from a shared
  xcconfig.
- [V] Compose compiler plugin pinned by hand to the Kotlin AGP bundles (`android/gradle/libs.versions.toml:44`
  `kotlin-compose = "2.2.10"`, comment "goes with the Kotlin that AGP brings", AGP 9.4.1): an upstream AGP bump
  breaks `:wear` unless this is bumped too. Fix: add a comment-free check in CI (ENG-01) or derive it.
- [V] `iphone/Watch/scripts/run_core_tests.sh:7` defaults to "Apple Watch Series 12 (46mm)" — Xcode-version specific.
- [V] Wear assets are committed symlinks into `data/` (`android/wear/src/main/assets/*`), as upstream's phone app
  does; fine on macOS/Linux, breaks on Windows checkouts without `core.symlinks`.
- [I] Every iOS build (`OMaps`) now builds the watch target and ~22 core libs for watchOS
  (`docs/WEARABLES.md:295-296`), roughly doubling ios-check time and requiring the watchOS platform in Xcode for
  any iPhone contributor. Settle by running ios-check once (ENG-01).
- [V] Last local `wearable_tests` binary is from 2026-12-16 (`build-claude/wearable_tests`); this review did not
  rebuild (read-only brief), so the "tests pass" claims after 12-16 are unverified here.

### ENG-11 P2 — Localization pipeline: correct, but machine translations and size [V/I]
- [V] Every generated file (watch `Localizable.strings`/`InfoPlist.strings`/`LocalizableTypes.strings`, Wear
  `wear_strings.xml`) changed **only** in `[strings] Regenerated` commits (79), and regenerating with
  `twine_cli.py` from HEAD's `strings.txt` reproduces the committed iOS watch and Wear files byte for byte
  (`diff -rq` empty). `strings_validate_format.sh` passes. No hand edits. Good.
- [I] 139 new keys × ~59 languages were added in a few days by one author: almost certainly LLM translations, never
  reviewed by native speakers (CLAUDE.md glossary: метка/трек/мапа, ё, "…"). Spot checks of `ru` found no
  "закладка" and no "..." [V]. Fix: mark them for Weblate review before a public release; keep the CLAUDE.md
  glossary check in the review prompt.
- [V] Wear ships the full `types_strings.xml` for all locales (+1 518 lines in `values/` alone) and `categories.txt`
  (681 KB) — fine for search, but part of the APK size story (ENG-04).
- [V] `qt/translations/ast/organicmaps.ts:704` changed by an upstream merge, not by the fork — ignore.

### ENG-12 P2 — Commit granularity [V, high]
Largest non-generated commits: `8fc8fa88` +2 517 ("[ios] Add routes, bookmarks and the phone link"),
`b09b6420` +2 398, `6b86b3a5` +2 217, `7c8fe3b8` +2 049, `414699b8` +2 031, … 12 commits > 1 200 lines.
CLAUDE.md asks for small focused changes; such commits can neither be reviewed nor bisected, and cannot be
upstreamed. Subsystem tags are inconsistent (`[wearables]`, `[wearable]`, `[watch]`).
Fix: for future work cap a commit at "one behaviour + its test"; settle on `[wearables]` for core, `[ios]`/`[android]` for apps.

### ENG-13 P2 — Docs: accurate in detail, stale in places, expensive to read [V]
- Stale: `docs/WEARABLES_STATUS.md:3-4` "written 2026-12-15 … W4.4 on 2026-12-16" while it reports W5 done on 12-18;
  `:22-23` says `wearables-spike-watchos` is "kept as it is" — the branch exists neither locally nor on `fork`.
- Wrong: `docs/WEARABLES_WEAROS.md:19-21` (own directories, ENG-07); `libs/wearable/README.md:9` (never on `map`,
  ENG-08); `docs/WEARABLES.md:297-298` "tested on Linux and macOS CI" (ENG-01); `docs/WEARABLES.md:60` golden images.
- Incomplete: seams list (ENG-07); `libs/wearable/README.md` omits `map_matching`, `route_composition`,
  `workout_analysis`; `iphone/Watch/README.md` omits 8 of 16 Swift files by name (MapModel, MapScreen,
  ListScreens, MapDownloader, Marquee, VoiceGuide, WatchIntents, OrganicMapsWatchApp).
- Size: 3 179 lines in `docs/WEARABLES*.md` + READMEs, plus 3.0 MB `docs/wearables_research/` (28 files, Russian,
  2.3 MB of PNG). `iphone/Watch/README.md` is a 195-line prose wall (single bullets of 30+ lines) that duplicates
  `WEARABLES_FEATURES.md`. High maintenance cost; already drifting.
Fix: keep STATUS as a dated changelog + table; make READMEs file maps only (one line per file); move research PNGs
out of git (or to LFS); add a doc-lint step that every `libs/wearable/*.hpp` and `WatchApp/*.swift` is named in
its README.

### ENG-14 P3 — Data in a public repository [V, medium]
- `docs/wearables_research/screens/overview.png` (962 KB) shows a workout around Kreuzbergl, Klagenfurt with
  date "8 дек. 2026, 16:50–18:11", heart rate avg 100 / max 131, splits. STATUS calls the screens "design boards
  from the simulator", so the values are probably simulated, but the place matches the test area used throughout
  (`libs/wearable/wearable_tests/route_builder_tests.cpp:83,96`, `guidance_simulation_tests.cpp:361`, `power_policy_tests.cpp:146`).
  Owner should confirm these are not real workouts/home area.
- Real user screenshots are kept out by `.git/info/exclude:9` (`reports/`) — local only; a fresh clone or another
  machine would not ignore them. Fix: add `/reports/` to `.gitignore`.
- No secrets found: no keys/tokens/passwords/private keys in the diff; the only password-like values are upstream's
  public debug keystore (`application-signing.gradle:17-19`). Author email is a corporate address on a public fork — owner's call.

### ENG-15 P3 — Small protocol/process notes [V]
- Wear turn sent as `CarDirection.ordinal()` (`android/libs/routing/.../NavigationService.java` `wearTurn`) — couples
  the wire format to Java enum order; fine within one `VERSION` but add a test pinning the ordinals to the C++ enum.
- Protocol versions exist on both sides (`WearNavigationData.KEY_VERSION`, `WatchProtocol.swift:9` `version = 1`);
  new Wear details keys are optional, so old watches keep working. Good.
- `Platform::GetBatteryLevel()` on watchOS (`libs/platform/platform_ios.mm:190-205`) returns 100 always
  (battery monitoring never enabled on `WKInterfaceDevice`); unused by the watch today, but a trap for step 14
  "Battery in sight".
- 27 `@Suppress` in Wear Kotlin (15 `LongParameterList`, 5 `TooManyFunctions`); no detekt/lint baselines. OK.

## 3. Dependencies and licenses [V]
- No new `3party/` code, no SPM packages (`swiftpm/configuration` empty, no `Package.resolved`), no CocoaPods.
- Gradle (all AndroidX/Google, Apache-2.0): `androidx.wear 1.4.0`, `wear.compose{material3,foundation,navigation} 1.7.2`,
  `wear-input 1.2.0`, `wear-remote-interactions 1.2.0`, `wear-ongoing 1.1.1`, `health-services-client 1.1.0`,
  `activity-compose 1.13.0`, `compose ui/foundation 1.12.1`, Kotlin Compose plugin 2.2.10; plus existing
  `play-services-wearable`, `play-services-location` (proprietary Google SDK — Google flavor only, as upstream).
- Ferrostar/Valhalla: "ideas only"; constants cited (e.g. `edge_estimator.cpp` Valhalla factors) — MIT-compatible, attribution in `docs/WEARABLES_REFERENCES.md`.
- Open: provenance of 93 new Wear vector drawables (`android/wear/src/main/res/drawable/ic_*`). One code comment
  mimics an SF Symbols shape (`android/wear/.../ui/MapButtons.kt:102`); SF Symbols may not be redistributed on
  Android. Check that the paths are redrawn/Material, not traced.
- Map data/servers: both watches download from Organic Maps' servers via the meta server
  (`android/wear/.../maps/MapDownloadWorker.kt:28-60`, `libs/wearable/maps_catalog.cpp`). A separately branded app
  needs upstream's consent or its own mirror.

## 4. What is good — do not "fix"
- Branch model and merge discipline after 12-15: topic branches, `--no-ff`, regular upstream merges (only 9 behind).
- Commit hygiene: DCO on all 362, subjects ≤ 80, generated strings strictly separate and reproducible (ENG-11).
- `wearable` + `cpu_render` as plain CMake libraries reused by the Wear JNI library (`android/wear/src/main/cpp/CMakeLists.txt`)
  and compiled by Xcode for watchOS: one core, two apps.
- Per-variant permission whitelist extension (`android/groovy/permission-checker.gradle:73-93`) — minimal and upstreamable.
- Versioned, additive phone↔watch protocols on both platforms.
- Upstream-candidate fixes kept small and tested: `fake_ending` clamp (+`fake_ending_test.cpp`), region-independent
  `distance_tests`, civil dusk (+`sunrise_sunset_test.cpp`), watch guard in `index_router.cpp:755`.
- Swift formatting clean; Kotlin/Detekt config changes are the standard Composable exemptions.

## 5. Open questions (with the files to read)
1. Does `ios-check` (scheme OMaps, `generic/platform=iOS Simulator`) build with the embedded watch app on GitHub's
   `macos` runner, and how much slower? → run `.github/workflows/ios-check.yaml` once via `workflow_dispatch` on the fork.
2. Does `libs/wearable` compile with GCC 14 and MSVC (designated initializers, `std::ranges`, `<numbers>`)?
   → `cmake --preset ci` on Linux; read `libs/wearable/route_generator.cpp`, `workout_analysis.cpp` first (largest).
3. Is the phone's pedestrian ETA change on graded trails (`libs/routing_common/pedestrian_model.cpp:141-146`) wanted
   for the phone app, or only for the watch? If watch-only it belongs behind `RoutePreferences`.
4. `RoutePreferences::LoadFromSettings` on every `CalculateRoute` (`libs/routing/index_router.cpp:476`,
   `libs/routing/routing_options.cpp`): settings I/O on the routing thread per rebuild — measurable? (`settings::Get` reads a cached map, probably cheap.)
5. Should the release phone app ship `:sdk:wear:gms` (`android/app/build.gradle:218-219`)? Without it W5 features are dev-only.
6. Are the committed screenshot values real (ENG-14)?

## 6. Release checklist — before a TestFlight / Play internal-test build

Identity and signing
- [ ] Own Apple team + bundle IDs for iPhone, widget and watch from one xcconfig; `WKCompanionAppBundleIdentifier` follows (ENG-02).
- [ ] Fastlane: watch identifier in match/sigh, HealthKit capability on its App ID; versions passed to all targets.
- [ ] Own Android `applicationId` + release key shared by phone and watch; `secure.properties` outside git (ENG-04).
- [ ] Product name/icons not "Organic Maps" (trademark), or written permission.
Store requirements
- [ ] watchOS AppIcon, `PrivacyInfo.xcprivacy` for the watch target (ENG-03); HealthKit/location purpose strings localized (present).
- [ ] Play: Health Connect + Health Services data-type declaration, foreground-service-type justifications
      (location, health, dataSync), `BODY_SENSORS` rationale, Wear OS quality checklist (round screens, standalone flag present).
- [ ] Wear release: R8 + resource shrinking + baseline profile; both ABIs (`armeabi-v7a` for real watches, `arm64-v8a`);
      permission checker on `:wear`; APK size budget.
- [ ] Map download servers: consent or own mirror; meta-server URL configurable.
Quality gates (all on CI, ENG-01)
- [ ] Actions enabled; build-cmake (Linux/ARM/macOS/Windows) green incl. `wearable_tests`, `cpu_render_tests`.
- [ ] android-check green incl. `:wear` build/tests; ios-check green with the embedded watch app; `OMapsWatch` built alone.
- [ ] code-style (clang-format, swiftformat, ktlint), detekt, strings-check green (ENG-05, ENG-06).
- [ ] Guidance simulations on Carinthia maps (`OMIM_ROUTE_MAP`, `OMIM_LOOP_MAP`) and routing integration tests after the routing edits.
- [ ] Release-build smoke on real hardware: SE 40 mm, Series 46 mm, Ultra 49 mm; one 32-bit Wear watch; 1 h navigation battery measurement on each.
Content
- [ ] Native-speaker review of at least the top store languages for the 139 new keys (ENG-11); dead key removed.
- [ ] Store listing, screenshots (simulated data only), privacy policy covering location, heart rate, Health/Health Connect writes.
- [ ] `docs/WEARABLES_STATUS.md` re-dated and the stale/wrong statements of ENG-13 corrected.
