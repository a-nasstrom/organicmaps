# 10. Debate, blind spots, unified roadmap, questions for Fable

Author: devil's advocate / strategist. Inputs: reviews 01-08 in this folder (IDs CORE, ALG, IOS, WEAR, PWR, UX, PROD,
ENG). Spot-checked only facts the strategy depends on (marked **[V]**): no barometer read anywhere (`grep CMAltimeter|
TYPE_PRESSURE|ELEVATION_GAIN` over both apps: empty); upstream `android/wear` had 69 files at `328293b3`
(`git ls-tree`); plan steps 13-19 and W6-W7 are "left" (`docs/WEARABLES_STATUS.md`); W5.1/W5.2 are done; the
owner's rule is "parity first, then cut both apps alike" (project memory); the Wear manifest sets no
`allowBackup`/`dataExtractionRules` (Android default: backup on). Written 2026-12-19. Month 0 = this date.

> Written in parallel with `09_verified_issues.md`. Where they differ, 09 wins: CORE-01 is refuted there, ENG-01..03
> are release gates (P1), not runtime P0s. A10 and question 5 below were adjusted after 09 landed.

## 0. The one-paragraph verdict

The branch has ~400 commits in ~2 weeks by one author with LLM help, two feature-rich apps on one good C++ core,
and **zero** runs on a real watch, **zero** CI runs, **zero** Swift tests, **zero** battery numbers. Output is not
the bottleneck; verification and review are. Every review independently reached the same conclusion from a
different angle: stop adding features, make what exists true on devices, and remove the duplication that makes
every fix cost twice. The parity principle is right, but "parity" must now mean *same numbers from the same
code*, not *same screens*: the 2026-12-18 parity check compared screens and missed at least 9 metric divergences
(ALG §3).

## 1. Cross-review map (same problem, several IDs: fix once)

| Theme | IDs | Resolved severity | One fix |
|---|---|---|---|
| Workout lost on crash/kill/dead battery | IOS-01 (P0), WEAR-03 (P1), PWR-06 (P1) | **P0** (the product promise is "record the hike") | Core `ActivityJournal` + platform recovery |
| Broken/truncated `.mwm` kills app at every launch | CORE-20 (P2), WEAR-02 (P0), WEAR-17, IOS-07 | **P0** (phone-sent maps get no size/hash check on either platform) | try/catch in `RegisterMap` + size/hash on phone transfer |
| Car/transit written to Health as workout | PROD-02, IOS-03, PWR-05, PROD-11 | P1 | Core activity-kind table; no session collection for car |
| ~30 policies + bridges written twice | CORE-02/03, PROD-14, IOS-12, WEAR-23, ALG-08/20, PWR-14 | P1 (root cause of the drift) | `WorkoutSession`, `NavigationSession` in core |
| Auto-pause timestamps, flapping in Saving GPS | CORE-04, ALG-06, PWR-01, PWR-08 | P1 | `AutoPause` returns effective time; silence aware of filter |
| Distance: jitter, paused metres, two sources | ALG-02, ALG-16, IOS-14, IOS-26 | P1 | One source per workout, gate in `WorkoutRouteFilter` |
| Guidance stalls behind long jobs | CORE-10, CORE-11, IOS-05 | P1 | Two queues/builders; 60 s loop budget |
| Wear ambient keeps screens alive; endless marquee | PWR-04, WEAR-10, WEAR-11, IOS-19, UX-03 | P1 | No `Screens` in ambient; finite marquee; numbers out of marquee |
| Wear power plan blind to Saver/thermal; GPS 1 s always | PWR-02/03, WEAR-16, ALG-25 | P1 | Listeners now; request tuning after measurement |
| Release identity (IDs, team, brand, maps CDN) | PROD-05, ENG-02, ENG-04, IOS-21 | P0 at first external build | `fork.xcconfig` + own `applicationId` |
| Store assets (icon, privacy manifest, declarations) | PROD-06/07, ENG-03, UX-25 | P1 now, P0 at submission | — |
| Free space / download robustness | PROD-08, UX-20, WEAR-05, IOS-06/07, PWR-18 | P1 | Shared download state machine spec |
| Upstream conflict surface | CORE-14/16/26, ENG-07/08 | P2 now, P1 before the split | Own Wear module; upstream routing edits |
| Link protocol versioning | IOS-15, WEAR-14, CORE-18, ENG-15 | P2 | min/max version + golden-byte tests |
| No tests where bugs live | IOS-10, ENG-09, CORE-21, WEAR-31, ENG-01 | P0 (process) | CI first, then golden replay tests |
| Turn row size / thresholds differ | IOS-09, UX-11, WEAR Guide.kt | P2 | Core `TurnNotice{full,compact,hidden}` |
| Density/Type/touch targets | WEAR-13, UX-04/05/08/12/16 | P2 (a11y) | Scale layout, not text/targets |

Reviewer disagreements on facts: commit count 401 (PROD, ENG) vs "~450" (brief): use 401. Core size 6.5k (CORE) /
7.2k (ENG) / 12k incl. tests (PROD): counting differs, not a conflict. ALG-25 proposes `BALANCED_POWER` for browse,
PWR-03 says balanced is unusable off-phone and keeps HIGH_ACCURACY with a longer interval: take PWR-03 (Wear GNSS
without Wi-Fi/cell gives poor balanced fixes), confirm with `dumpsys location`. ALG-02 says use the core GPS
distance for parity, IOS-14 says prefer GPS-filtered over HK: see T4.

## 2. Tensions, argued both ways, resolved

### T1. "Full parity before anything" (owner) vs "feature freeze, devices first" (PROD, ENG)
- **For the owner's rule:** one platform behind makes every later change 2-3x the work; the planned cut into an
  own app is simpler from two equal apps; parity discipline already caught real gaps (12-18 check).
- **Against it as practised:** parity was checked by screens, so it passed while distance, energy, max-HR "Auto",
  altitude datum, pause start, laps, current speed, daylight-on-approach and Health types differ (ALG §3,
  CORE-02 "differ" rows). Parity by hand-duplication is the mechanism producing divergence (PROD-14). The
  remaining plan (13-19, W6-W7) adds *new* surface; every new step widens the unverified area while no line has
  run on hardware (PROD-01). Komoot/Strava already ship offline watch nav (PROD §2): the window is closing, and a
  release beats more features.
- **Resolution (recommend):** keep the principle, redefine it in three tiers. **Tier A, parity by construction:**
  every policy, threshold and number comes from `libs/wearable`, proven by a *golden replay* test (one recorded fix
  stream → identical summary/guidance events in core, plus one thin smoke per app). **Tier B, feature parity:**
  what exists today; frozen; changes only symmetric. **Tier C, new features:** only after Tier A and the device
  lab, built core-first with two thin UIs. Re-slot the plan: step 14 (battery) core part → months 1-3; step 13/W6
  minimal glanceable → month 3; 19 → month 5-6 if it reads on device; 15, 16, 18 → after v1; 17 → hints only. The
  owner's "cut alike" rule still holds and gets cheaper: a cut becomes "delete in two thin UIs", not "delete two
  implementations".

### T2. Move policies/bridges to C++ (CORE-02/03) vs ship sooner; order vs bug fixes
- **For moving first:** each P1 in ALG/PWR (CORE-04, ALG-02/06/07/08/20, PWR-01, IOS-04, IOS-09) lives in a
  duplicated policy; fixing them in place means fixing twice and testing in two languages, one of which has no
  tests (IOS-10). The split needs the core anyway (CORE-03 is "the biggest obstacle").
- **For shipping first:** a refactor before any device run risks polishing an architecture that real hardware may
  reshape (Canvas speed on 32-bit, memory kills, Fused/HK delivery). A refactor without Swift tests has no safety
  net. CORE-03 (bridges, ~2.5k lines) carries few known bugs.
- **Resolution:** "fix by moving", in vertical slices, with characterization first. Order: (1) week 1-2: CI on
  (ENG-01/05/06) and the crash/data-loss fixes that are local anyway (WEAR-01, WEAR-02/CORE-20, IOS-04 one-line
  guard, CORE-13, ALG-16 metrics reset, IOS-03 car). (2) Device lab starts in parallel (no code dependency).
  (3) Record 6-10 fixture traces (walk with stops, Saving-mode walk, out-and-back, off-road reroute, bike, car) and
  snapshot today's outputs per platform. (4) Move policies only where a bug is due: `WorkoutSession` (auto-pause
  time, distance gate, current speed, laps source, summary, short workout, stored max HR) then `NavigationSession`
  (reroute backoff incl. after "successful" rebuilds, approach, banner/turn thresholds, remaining ascent,
  daylight). Each slice deletes the Swift and Kotlin copies in the same branch. (5) Bridges (CORE-03) last, folded
  into the perf work (CORE-07) once a profile exists. Never move a policy without a bug or a test reason.

### T3. Battery: measure first (PWR-07) vs fix known issues first (PWR-01..04)
- **Measure first:** without a baseline, no claim of "saved X %/h" is possible; budgets differ ~2x between SE 40
  and Ultra; some "fixes" (light vs dark map, 30 Hz glide, GPS intervals) are trade-offs, not bugs.
- **Fix first:** PWR-01 is a correctness bug (pause/resume haptic every ~17 s in Saving mode), PWR-06 is data loss,
  PWR-02 and PWR-04 are plain waste with obvious fixes; none needs a number to justify it.
- **Resolution:** split by kind. *Correctness and data-loss* (PWR-01, 06) and *obvious waste* (PWR-02, 04/WEAR-10,
  08, 09, 12, finite marquee) land now. The power log (PWR-07 §6.1) lands **first in the same sprint** (2-3 days)
  so one baseline run (arms A, B, F on two devices) precedes the waste fixes: that buys honest before/after for the
  store page. All *tuning* (PWR-03 intervals, 10, 11, 13, 15, 16, dead reckoning) waits for numbers. Step 14's
  estimator (PWR §7) is core-only and testable now, but its priors come from the log.

### T4. Algorithms: barometer, Doppler speed, Kalman vs keep it simple
- **Sophistication:** hikers judge an outdoor app by ascent, current pace and ETA; GPS-altitude ascent with a 5 m
  band tuned for DEM overcounts heavily, and Wear mixes ellipsoid and MSL heights (ALG-01).
- **Simplicity (CLAUDE.md):** each sensor is platform code twice, a permission and battery; Kalman/dead reckoning
  is UX polish; platform-fused values exist (HK distance, HS elevation).
- **Resolution, ranked by value to a hiker per unit of work:**

| # | Change | IDs | Verdict |
|---|---|---|---|
| 1 | Pause timestamps from core; filter-aware silence | ALG-06, PWR-01 | Do now (core, tests exist) |
| 2 | Current speed: time window evaluated at `now`, Doppler EMA | ALG-07 | Do now |
| 3 | Distance jitter gate, no distance while paused, one source per workout | ALG-02/16, IOS-14 | Do now. watchOS: HK if authorized for the whole workout (matches Fitness), else core; Wear: core. Laps/splits/samples always from the chosen source. Compare HK vs gated core on 10 outings; if within 2 %, use core on both |
| 4 | One cumulative ascent in `ElevationProfile` | ALG-08 | Do now (deletes 3 copies) |
| 5 | Barometric relative altitude, one source per workout, offset anchored to DEM | ALG-01 | Do in month 1-2: top hiker metric. iOS `CMAltimeter` (Motion permission already asked); Wear `TYPE_PRESSURE` (no permission) or HS `ELEVATION_GAIN` |
| 6 | ETA with learned stop ratio; sunset margin; approach included | ALG-05 | Do (safety; small) |
| 7 | Course/compass hysteresis 1.0/0.5 m/s; circular EMA for heading | ALG-10/11 | Do (trivial, in core) |
| 8 | Wear "Calories" → "Total calories"; Max HR "Auto" → Tanaka from a birth year | ALG-03/04 | Do (labels, honest) |
| 9 | On-route tolerance cap on foot | ALG-09 | Only with field logs (shared upstream code path) |
| 10 | Ride difficulty scale | ALG-12 | Cheap interim: hide grade for bike loops; real scale after v1 |
| 11 | Map-matching σ/off-road, round-trip DEM steering | ALG-13/14 | After v1 |
| 12 | Kalman/dead-reckoning glide; Pandolf/power energy models | ALG-18/22 | **Do not** before v1 |

  Prerequisite for 9-11: a debug "field log" (raw fixes with accuracy, Doppler, baro, course) exported with the
  power log; algorithm tuning without it is guesswork.

### T5. Design: platform conventions vs one shared design; owner's taste vs guidelines
- **Shared:** owner wants identical apps; one model (D1-D14 in UX §2) is already coherent.
- **Native:** watchOS users expect Dynamic Type and Workout-like pages; Wear expects 48 dp targets, numeral styles,
  `VerticalPager`; store reviewers check these.
- **Resolution:** share the *information architecture and tokens* (screens, priorities, colors, haptic vocabulary,
  thresholds from core); render with *native components and type systems*. Owner's taste is kept; conflicts named:

| Owner choice | Conflicts with | Keep, but |
|---|---|---|
| Small rim buttons (D9) | HIG 44 pt, Wear 48 dp (UX-08) | visual circle stays small, hit area 44 pt/48 dp |
| Labels never wrap, marquee (D5) | glance (UX-03), battery (IOS-19/WEAR-11) | numbers never inside a marquee; 2-3 rounds; never in AOD |
| Thin top row (D2) | glance in motion (UX-11) | grow to 2 lines only inside the turn lead seconds |
| 40 mm look on 192 dp via density × 0.85 | Wear quality, user font scale (WEAR-13) | scale layout constants only |
| Fixed type sizes | HIG Dynamic Type (UX-04) | `@ScaledMetric` capped at accessibility2 |
| Dot + beam (D13) | dot and route same blue (UX-18) | add dark halo |
| Workout-like menu | menu leads with Layers (UX-29) | start actions first |
| Settings off the nav screen (D10) | off-route cue silenced by "turn taps" (UX-10) | separate "Alerts" from "Turn taps" |
| Auto light map by day | OLED cost (PWR-16/UX-26) | dark in Saving/low battery; decide default on numbers |

  Port Wear's better details back to watchOS first (UX-01/02/11): Wear is ahead on contrast and progressive turns.

### T6. Keep syncing upstream vs hard fork now
- **Sync:** maps come from OM's servers, which keep only the current data version (`WEARABLES_STATUS.md`); the
  app must read whatever `.mwm`/`.twm` format OM ships next, so tracking upstream is not optional while hosting is
  theirs. Upstream fixes (routing, search, kml) are free.
- **Fork:** the branch replaced upstream's 69-file `android/wear` (ENG-07 row 1: modify/delete conflicts on every
  upstream wear change; upstream plans its own companion), edits phone routing behaviour (CORE-16), compiles
  `drape_frontend`/`map` sources (CORE-14); the product will be a separate brand.
- **Resolution:** soft fork with a narrow waist until the map-hosting decision. Now: move the fork's app to its own
  module (`android/watch`) and restore upstream `android/wear` untouched (one isolated commit); upstream or
  flag-gate the routing edits (PR #14523 + a `RoutePreferences` PR; run routing integration/quality suites on
  Carinthia first); upstream seams 1 and 9. Merge upstream monthly into `wearables-upstream-<date>`. **Hard-fork
  trigger:** own map pipeline live *and* phone-app fork (option C) started; then pin and cherry-pick.

### T7. Target user: hiking-first vs keep cycling/car/transit
- **Broad:** parity rule says do not drop on one platform; city walking and transit come free with the core.
- **Narrow:** hiking is where the app beats everyone (offline routing + Ahead + personal pace + sunset);
  car on a watch is a Health-data bug (PROD-02) and a battery cost (PWR-05); the owner already said the own app has
  no car mode.
- **Resolution:** position hiking-first, walking second, cycling "works, not tuned", trail running next (cheap
  run type, PROD-11). Now: car never writes a workout (bug). In the next symmetric cut (both apps, one branch):
  remove car/transit/subway/3D buildings from the watch UI; keep the code until the split.

### T8. Distribution: watch-only (B), own phone app (C), or upstream (A)
- B is fastest, but loses on iOS the phone link (lists, maps from phone) and on Wear the Health Connect export,
  which goes *through the phone app* (`G/WatchWorkouts.kt`). C is the long-term product and the most
  conflict-prone. A gives hosting and reach but upstream plans only a companion.
- **Resolution:** decide by end of January together with map hosting (P0 decision: without hosting there is no
  product). Lean B for v1 only if Fable Q9 confirms `WKWatchOnly` works and Wear can live without Health Connect
  export at launch; ask OM about hosting regardless of option.

## 3. Blind spots no review covered

1. **Process capacity.** One author, ~29 commits/day with agents; nobody reviews. Set WIP ≤ 2 topic branches; a
   merge needs its device checklist items logged; LLM-written code must hit CI before merge. Budget Fable for
   design questions (section 5), not for re-reading.
2. **Device matrix (concrete).** Apple: SE 2 40 mm (arm64_32), Ultra 1 (arm64_32), one arm64 Series (9+), Ultra 2/3;
   LTE and non-LTE; phone left at home. Wear: the oldest Galaxy Watch you support (1.5 GB RAM, 32-bit userspace),
   a current Galaxy (Samsung's own battery manager kills FGS apps more aggressively than Pixel), Pixel Watch
   1 (slow SoC) and 3, one non-Google/non-Samsung (TicWatch dual display). Tests: cold, gloves, rain, wrist down
   1 h, app update during navigation, watch reboot during navigation.
3. **Backups and data-at-rest.** Wear manifest has no `allowBackup`/`dataExtractionRules` [V]: Android defaults
   to backing up `files/` (workout history with positions; maps blow the 25 MB quota so backup may silently stop
   entirely). Decide rules: exclude `maps/`, `terrain/`, include settings/history explicitly or disable. iOS: decide
   file protection class for workout files; IOS-24 logs spoken street names `.public` (visible in sysdiagnoses).
4. **Health data law.** Heart rate and routes are GDPR Art. 9 health data. No server keeps the developer mostly
   out of processing, but: opt-in stats (PROD-13), "Send report" and power/field logs must be user-initiated,
   positions-free or clearly disclosed; privacy policy must say what the store crash pipelines get. Add a
   non-medical disclaimer for HR zones/energy.
5. **Navigation liability.** Trails with `sac_scale` difficult/expert are routed (pedestrian model edits); add a
   terms/disclaimer, a "hiking difficulty" hint on such routes, and "routes may be unsafe/closed" in onboarding.
6. **Safety without server, beyond step 17.** A one-tap "My position" screen in rescue formats (coordinates exist
   on the place card, `PlaceScreen.swift:234`; make it reachable in 1 tap from the menu and AOD-safe), "share my
   plan" via the phone share sheet before leaving, emergency call shortcut to the system SOS. No server needed.
7. **Offline data budget.** Nobody sized maps + terrain per hiking region against watch storage (Galaxy 16 GB
   class, shared with music). Measure `.mwm` + `.twm` for 5 target regions (Alps, Pyrenees, Scotland, Tatras,
   Norway) and show the total before download.
8. **Map update cadence and version skew.** OM ships data roughly monthly and drops old versions; watch maps,
   phone-sent maps (IOS Q6) and World/terrain can disagree; cross-version routing untested. Need a policy:
   prompt to update after N weeks, update on charger + Wi-Fi only, never mid-trip.
9. **Persistence migration.** Once v1 ships, today's per-platform formats (CORE-05) and UserDefaults/DataStore keys
   are frozen into users' watches; define versioned schemas before the first public build.
10. **i18n QA.** 139 keys × ~59 languages machine-made (ENG-11); no RTL check of marquee direction, mirrored turn
    arrows and rim layout (Arabic, Hebrew, Farsi): grep finds no RTL handling in either app [V]. Native review for
    the top 10 store languages; RTL screenshots on one size.
11. **Accessibility audit.** UX-15 lists gaps, but no one ran VoiceOver/TalkBack end-to-end; add an audit pass
    with a checklist (labels, announcements, contrast, Reduce Motion, font scale 1.3).
12. **Support and ops.** FAQ, issue tracker, store-review responses, release notes in 10 languages, a crash triage
    routine from Xcode Organizer / Play vitals; one person cannot do this in-season without a plan.
13. **Business model and hosting cost.** A free app pulling 100-300 MB regions monthly from a CDN has a running
    cost; nobody estimated bandwidth or chose a model (free/donation/one-off). Required for the hosting decision.
14. **OS calendar.** WWDC June 2027 and Wear OS 7 Live Updates may change workout/AOD APIs; Play target-API bump
    each August; plan a compatibility week per year.
15. **Field-data loop.** No way to get real traces back for tuning (ALG-09/14, PWR rest rules). The user-exported
    field log (T4) is the substitute for telemetry; design it once for both apps.

## 4. Unified prioritized backlog

### Months 0-3 (to mid-March 2027): "Make it true"
| # | Item | Source IDs | Why now | Exit criterion |
|---|---|---|---|---|
| A1 | CI on for `wearables` (Actions on, branch triggers, `OMapsWatch` job); fix strings/clang-format gates | ENG-01/05/06 | everything else needs a safety net; Windows/Linux never compiled the core | all workflows green incl. Windows MSVC and `wearable_tests` |
| A2 | Crash fixes: FGS types from grants; `RegisterMap` try/catch; size+hash for phone-sent maps; `WearCore.init` in `Application`; KML reader catch | WEAR-01/02/17/21, CORE-20, IOS-07 | crash loops are unrecoverable by users | truncated-mwm test; Robolectric FGS test; deny-location run on AVD |
| A3 | Activity journal + recovery + auto-save at 5 % | IOS-01/02, WEAR-03, PWR-06 | data loss on long hikes | kill -9 / battery drain mid-workout → resume or saved summary + Health on both |
| A4 | Health correctness: core activity-kind table, car never a workout, discard short workouts, session state handled | PROD-02/11, IOS-03/13/02, PWR-05 | wrong Health data = review risk | no HK/HC write for car; same type map both apps |
| A5 | Device lab + 10-check smoke list per platform; TestFlight/Play internal (needs A13 identity) | PROD-01, WEAR-31 | first contact with reality | 10 logged outings/platform, 32-bit Wear run |
| A6 | Power log + field log (one CSV schema, export via phone) and baseline runs | PWR-07, T4 | every later tuning needs it | %/h for arms A/B/F on 5 devices in docs |
| A7 | Obvious power waste | PWR-02/04/08/09/12, WEAR-10/11/16/38, IOS-19 | wasted battery with no trade-off | before/after numbers; Perfetto shows no 1 Hz frames in ambient |
| A8 | Core `WorkoutSession` slice (pause times, filter-aware silence, distance gate/source, current speed, laps, summary, stored max HR) | CORE-02/04/06, ALG-02/04/06/07/16/19, PWR-01, IOS-14/26 | fixes P1s once, deletes copies | golden replay: same trace → same summary in both apps; Swift/Kotlin copies deleted |
| A9 | Core `NavigationSession` slice (reroute incl. post-success backoff, approach fix, `TurnNotice`, cumulative ascent, daylight with approach + margin + stop ratio) | ALG-05/08/20, IOS-04/09, UX-11, PWR-14 | guidance is the product | replay of off-road and approach traces; identical events both apps |
| A10 | Router hygiene: split guidance/planning queues, loop budget, lifetimes (CORE-01 dropped: refuted in 09 §3) | CORE-10/11/19, IOS-05, WEAR-08 | stalls during navigation | loop search ≤ 60 s; no guidance gap during loop search |
| A11 | Barometric ascent, one altitude source per workout | ALG-01 | the hiker metric | ±5 % ascent on a known 500 m climb, both apps |
| A12 | Safety design pass: contrast, AOD sign, numbers out of marquee, GPS states, manual Pause, hit areas, alert taps | UX-01/02/03/06/07/08/10 | glance failures at the moments that matter | contrast ≥ 4.5:1; screenshots 3 sizes × 2 platforms |
| A13 | Decisions memo by 2027-01-31: distribution, map hosting (ask OM), name, upstream module move, phone-release variant; then own team/IDs/signing | PROD-05, ENG-02/04, WEAR-14, CORE-26 | beta cannot be signed without it | written in STATUS; TestFlight build uploads |
| A14 | Wear R8 + keep rules + 32-bit perf baseline | WEAR-09, W7 | APK 53 MB, unknown speed on real SoC | release APK size halved; tile p95 recorded |
| A15 | Step 14 estimator in core with tests; one banner | PWR §7, PROD-04 | battery is #1 complaint | unit tests of PWR §7.2 cases; banner on device |
| A16 | Minimal glanceable: one complication/Tile (start hike, next turn) | PROD-10, step 13/W6 | watch face is the entry point | starts a recording from the face on both |
| A17 | Persistence schemas in core (history, marks/tracks) with versions | CORE-05, ALG-21 | must precede public users | round-trip tests; old files migrated |

### Months 3-5 (to mid-May 2027): "Ship v1 before the season"
| # | Item | Source IDs | Why | Exit |
|---|---|---|---|---|
| B1 | Rebrand, icon, OSM attribution on map + About/licenses, privacy policy, support link | PROD-03/05/06/15, ENG-03, UX-25 | store and license duty | both stores accept the build |
| B2 | Store declarations (HealthKit, Health Connect, FGS videos, Data safety, privacy manifest) | PROD-07, ENG-04 | review blockers | approvals |
| B3 | Map hosting live (agreement or own pipeline) + update policy | PROD §4, blind spot 8/13 | no product without it | downloads from final URLs; update prompt rule |
| B4 | Onboarding 3 cards + download robustness (space, Wi-Fi prompt, resume, relaunch) | PROD-08/12, UX-20/23, WEAR-05, IOS-06, PWR-18 | activation event | first map + first outing < 15 min on device |
| B5 | Track export watch → phone/GPX | IOS-08, W5.1 parity | users' data must leave the watch | GPX of a recording on the phone, both platforms |
| B6 | Run/trail-run type + preset | PROD-11 | adjacent audience, cheap | Health type correct |
| B7 | Accessibility + type: Dynamic Type, numerals, labels, CVD-safe grades, density rework | UX-04/05/13/15/16, WEAR-13 | store quality, real users | audit checklist passes at font scale 1.3 |
| B8 | Native review of top 10 languages; RTL check; dead key removed | ENG-11, blind spot 10 | store listing quality | reviewed keys marked |
| B9 | Perf on measurements: bench, label placement on rotation, tile culling, catalog lock, main-thread latch | CORE-07/08/09/24, WEAR-06/07/30 | only where profiles show cost | frame/tile p95 within budget on oldest devices |
| B10 | Backups/data-at-rest/logging privacy | blind spots 3-4, IOS-24 | health data | backup rules set; no `.public` user text in logs |
| B11 | Public release, early May | PROD §5 | hiking season | crash-free ≥ 99.5 %, rating ≥ 4.3 |

### Months 5-6 (to end of June 2027): "Season and learn"
| # | Item | Source IDs | Exit |
|---|---|---|---|
| C1 | Two-week releases driven by vitals and user-shared logs | PROD-09/13 | release train runs |
| C2 | Field-tuned algorithms: on-route tolerance, rest rule, compass filter, map matching σ | ALG-09/11/14, PWR-15 | false off-route ≤ 0.5/10 km in logs |
| C3 | Battery tuning on numbers: Wear request intervals/batching, glide rate, dark style in Saving | PWR-03/10/11/13/16 | measured gain per change |
| C4 | Step 19 arrow, step 17 hints + "My position" screen | plan 17/19, blind spot 6 | reads at a glance on device |
| C5 | Map look for the watch: label exclusion zones, passed route grey, dot halo | UX-17/18/19 | screenshots on light/dark |
| C6 | Slim phone companion/planner (option C) and one link schema | IOS-15, WEAR-14/37, CORE-18 | route planned on phone reaches both watches |
| C7 | Upstream seams and layering before the split | CORE-14/15/16, ENG-07/08 | no `drape_frontend`/`map` sources compiled by the core |
| C8 | WWDC/Wear OS 7 review | blind spot 14 | written impact note |

### Do not do (until v1 ships, unless a device result forces it)
- Plan steps 15 (Live Activity), 16 (alongside other apps), 18 (analysis, TRIMP/CTL/readiness).
- Kalman/dead-reckoning glide, route-constrained GNSS duty cycling, Pandolf/power energy models, round-trip DEM steering.
- A separate watch MapCSS style; curved road names, shields, symbols along lines.
- Car, transit, subway layer, 3D buildings, transliteration work on the watch.
- Screen-by-screen pixel parity passes; parity is proven by replay tests instead.
- Big-bang refactors without a bug reason (`@Observable` migration, `AppState` split, FlatBuffers for JNI);
  golden-byte tests are enough for CORE-18.
- Hardening against on-disk corruption beyond map registration (CLAUDE.md error policy).
- Own server, live tracking, accounts.
- Hillshade caching (CORE-22) or `RouteFollower` windowing (CORE-23) before a profile shows them.
- New long narrative docs or research reports; STATUS stays a dated table.
- Upstreaming the whole watch app as a goal.

## 5. Questions for Fable (run in this order; each is a bounded read)

Common instruction for every prompt: "Read only the named files and `docs/wearables_review/<named review>.md`
sections. Do not re-verify other findings. Answer with: decision, API/patch plan (signatures, not full code), test
list, risks. Max ~150 lines."

1. **Activity journal and recovery (A3).** Design one core `ActivityJournal` (format, write cadence, size) and both
   recovery flows. Read: `iphone/Watch/WatchApp/OrganicMapsWatchApp.swift:20-60`, `WorkoutSession.swift:90-235,
   290-310`, `Navigator.swift:160-190,580-830`; `android/wear/.../route/Workout.kt`, `Recorder.kt`,
   `NavigationService.kt`, `WorkoutSensors.kt:85-145`, `AppSession.kt:60-200`. Reviews: IOS-01/02, WEAR-03, PWR-06.
2. **Map registration and transfers (A2).** Does `MwmSet::Register` throw on a truncated file; write the minimal
   guard and the phone-transfer size/hash checks. Read: `libs/wearable/wearable_framework.cpp:70-120`,
   `libs/indexer/mwm_set.cpp:57-110`, `libs/indexer/data_source.cpp:150-185`, `libs/map/features_fetcher.cpp:50-70`,
   `android/wear/.../maps/PhoneMaps.kt`, `iphone/Watch/WatchApp/PhoneLink.swift:140-165`. Reviews: WEAR-02/17, CORE-20.
3. **Core `WorkoutSession` (A8).** Propose the header replacing auto-pause/recorder/distance/current speed/laps/
   summary copies, incl. filter-aware silence and effective pause times. Read: `libs/wearable/workout_events.*`,
   `workout_route.*`, `workout_metrics.*`, `workout_analysis.hpp`; `Navigator.swift:600-700,790-830,960-1010`;
   `WorkoutSummary.swift:300-340`; `route/WorkoutEvents.kt`, `Workout.kt:110-180`, `WayDone.kt`. Reviews: CORE-02/04,
   ALG-02/06/07/16, PWR-01/08. Also settle the summary-distance rule (CORE open Q7) as a question to the owner.
4. **Core `NavigationSession` (A9).** Reroute/approach/turn-notice/daylight policy as a tick-driven state machine;
   include the IOS-04 bug and post-success backoff. Read: `Navigator.swift:1054-1380`, `route/Guide.kt`,
   `libs/wearable/guidance.*`, `route_follower.cpp:213-330`, `daylight.cpp`, `MWMWatchRouter.mm:640-700`,
   `android/wear/src/main/cpp/.../core/WearRouter.cpp:400-523`. Reviews: ALG-05/08/20, IOS-04/09, CORE-10.
5. **Guidance vs planning queues (A10).** CORE-01 (stale router) was refuted in `09_verified_issues.md` §3, so
   this question is about the shared serial queue: split guidance from route/loop builds and give loop search an
   overall budget. Read: `iphone/Watch/WatchCoreApi/MWMWatchRouter.mm` (queue setup), `W/route/RouterThread.kt:80-110`,
   `libs/wearable/route_generator.cpp`. Reviews: CORE-10/11, IOS-05, V-rows for them in 09.
6. **Power fixes and log schema (A6/A7).** Validate PWR-01/02/04 fixes and define one CSV schema for power + field
   logs. Read: `libs/wearable/power_policy.*`, `android/wear/.../map/MapModel.kt:660-810`, `PowerPlan.kt`,
   `LocationSource.kt`, `ui/WearApp.kt:30-60`, `ui/MetricTiles.kt:40-60`, `iphone/Watch/WatchApp/MapModel.swift:
   1360-1485`. Review: 05 sections 4, 6.
7. **Barometric altitude (A11).** Sources per platform, offset anchoring, thresholds per source; does
   `HKLiveWorkoutBuilder` give elevation for third-party hiking? Read: `Navigator.swift:980-1010`,
   `route/Workout.kt:235-250`, `libs/wearable/workout_metrics.cpp:200-235`, `workout_analysis.hpp`,
   `WorkoutSession.swift`. Review: ALG-01.
8. **Distribution feasibility (A13/T8).** Can the watchOS app ship `WKWatchOnly`; what breaks; can Wear export to
   Health Connect without the phone app? Read: `iphone/Watch/WatchApp/Info.plist`, `PhoneLink.swift`,
   `MapDownloader.swift`, `iphone/Maps/Core/Watch/WatchService.swift`, `iphone/Maps/Maps.xcodeproj` embed lines
   (ENG-07 row), `android/sdk/wear/gms/.../WatchWorkouts.kt`, `android/app/build.gradle:205-225`. Reviews: PROD §4, WEAR-14.
9. **Upstream module move (T6).** Plan moving the fork's Wear app to `android/watch` and restoring upstream
   `android/wear`; list Gradle/CI/manifest edits and merge risk. Read: `android/settings.gradle`,
   `android/wear/build.gradle`, `.github/workflows/android-check.yaml:140-185`, `git ls-tree 328293b3 android/wear`.
   Reviews: CORE-26, ENG-07.
10. **Glance design tokens (A12).** Exact color tokens (≥ 4.5:1), AOD colors, marquee split, near-turn grow rule
    using a core threshold. Read: `NavigationViews.swift:1-140,145-280,1440-1490,1730-1750`,
    `MapScreen.swift:210-260`, `ui/NavigationBars.kt:40-280`, `ui/AlwaysOnScreen.kt:120-240`. Reviews: UX-01/02/03/11.
11. **Battery forecast module (A15).** Review the PWR §7.2 Gamma-Poisson estimator, write the header and tests.
    Read: review 05 §7 only, `libs/wearable/power_policy.hpp`, `personal_pace.hpp`.
12. **JNI layout safety (CORE-18).** Golden-byte test design mirrored in Kotlin. Read:
    `android/wear/src/main/cpp/.../core/WearRouter.cpp:25-70`, `route/Navigation.kt:60-100`, `route/Ahead.kt:40-70`.

## 6. Summary of resolutions (6 lines)

1. Parity stays, redefined: same numbers from the same C++ code, proven by golden replay tests. The screens are
   frozen; new plan steps come only after device validation (step 14 core moves up; 15, 16 and 18 wait for v1).
2. Policies move to `libs/wearable` by "fix by moving": in vertical slices (WorkoutSession, then NavigationSession),
   each tied to a P1 bug, after CI and the crash/data-loss fixes. The bridges come last, together with the perf work.
3. Battery: fix the correctness and data-loss bugs and the obvious waste now; land the power log first for one
   baseline; tune only on numbers.
4. Algorithms: do pause times, current speed, the distance gate, one ascent, barometer, stop-aware ETA and
   honest labels. Wait on Kalman, energy models, round-trip steering and the tolerance changes until field logs exist.
5. Design: share the model, tokens and thresholds, but render natively. Keep the owner's taste, with hit areas,
   numbers out of marquees, Dynamic Type and finite marquees.
6. Soft fork with a narrow waist (own Wear module, upstream the routing edits) until map hosting is decided by
   2027-01-31. Hiking first, car never a workout, public v1 by early May 2027.
