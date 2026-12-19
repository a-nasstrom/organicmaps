# Wearables review for Fable: start here

A multi-agent review of the `wearables` branch (Apple Watch + Wear OS apps on the Organic Maps core), written
2026-12-19 at `8f941b8e` so that a later session can find and fix problems **without re-reading the repository**.
Nothing was built, run or measured on a device; every claim is from reading code, git and the project's docs.

## How to use this folder (token budget)

1. Read this README, then `09_verified_issues.md` (170 lines). That is enough for most fix tasks.
2. For planning, read `10_debate_and_roadmap.md` §2 (tensions), §4 (backlog) and §5 (12 ready prompts).
3. Open a topic file (01-08) only for the question at hand, and only the cited IDs. Open repository files only at the
   `path:line` the finding names.
4. **Trust order:** `09` > `10` > `01`-`08` > `docs/WEARABLES_*.md`. 09 re-checked every P0/P1 in code and refuted
   or corrected some (its §3 lists the claims to skip). The project's own docs are partly stale (ENG-13).

## Files

| File | Lines | What it answers | IDs |
|---|---|---|---|
| [09_verified_issues.md](09_verified_issues.md) | 170 | Every P0/P1 merged by root cause, re-checked: verdict, final severity, evidence, one-line fix, effort | V-01…V-48 |
| [10_debate_and_roadmap.md](10_debate_and_roadmap.md) | 350 | Conflicts between reviews argued and resolved, blind spots, backlog 0-3/3-5/5-6 months, prompts for Fable | A/B/C items |
| [01_core_architecture.md](01_core_architecture.md) | 464 | `libs/wearable`, `cpu_render`, bridges: layering, duplication Swift/Kotlin/ObjC++/JNI, threads, perf, tests | CORE-01…27 |
| [02_algorithms_formulas_metrics.md](02_algorithms_formulas_metrics.md) | 420 | Table of 50 metrics with formulas and sources; altitude, distance, pace, auto-pause, ETA, difficulty, HR, energy; 10 cross-platform mismatches | ALG-01…28 |
| [03_watchos_app.md](03_watchos_app.md) | 420 | Swift app, HealthKit, WatchConnectivity, lifecycle, downloads, parity gaps vs Wear OS | IOS-01…26 |
| [04_wearos_app.md](04_wearos_app.md) | 380 | Kotlin/Compose app, FGS, Health Services, Data Layer, JNI, APK size, ambient | WEAR-01…40 |
| [05_battery_power.md](05_battery_power.md) | 417 | State × consumer matrix, docs vs code, measurement protocol, %/h budget model, step 14 battery forecast design | PWR-01…19 |
| [06_design_ux.md](06_design_ux.md) | 362 | Per-screen table, contrast, type, targets, haptics, states, a11y, i18n; design principles D1-D14 to keep | UX-01…30 |
| [07_product_roadmap.md](07_product_roadmap.md) | 416 | Target user, competitor gaps, store readiness, KPIs, the split into the owner's own app (licences, hosting), roadmap | PROD-01…16 |
| [08_engineering_release.md](08_engineering_release.md) | 294 | CI, style/strings gates, upstream drift, signing/IDs, tests inventory, release checklist | ENG-01…15 |

Path shorthands used in 09: `W/` = `android/wear/src/main/java/app/organicmaps/wear/`,
`C/` = `android/wear/src/main/cpp/app/organicmaps/wear/core/`.

## Facts to know before anything

- Base of the branch: `328293b3` = `git merge-base wearables origin/master` (local `master` is stale; do not use it).
  401 commits on top (362 non-merge), all from 2026-12-03 to 12-17. Shallow clone.
- Size: `libs/wearable` 7.2k lines + 4.5k tests (165 `UNIT_TEST`s); Wear Kotlin 17.2k in 96 files; watchOS Swift +
  ObjC++ ~15k with **0 tests**.
- **Never run on a real watch**, never in CI (Actions are off on the fork), no %/h battery number exists.
- Branch rules: `wearables` is the fork's master; each change goes in `wearables-<platform>-<topic>` cut from it and
  merged back with `--no-ff`. Commit format and DCO per `CLAUDE.md`.

## The ten issues to fix first (all confirmed in code, see 09)

| # | Issue | Sev | Effort |
|---|---|---|---|
| V-01 | Workout/track/summary/Health record live only in memory: a crash, OS kill or dead battery loses the whole outing (both watches) | P0 | L |
| V-02 | Wear: FGS declares type `location` without a grant (STEM_2 recording, start picked on the map) → crash on API 34+ | P0 | S |
| V-03 | `WearableFramework::RegisterMap` has no try/catch; maps from the phone get no size/hash check → one bad `.mwm` crashes every start (CLAUDE.md requires survival here) | P0 | S |
| V-04 | Failed approach rebuild clears the approach in the core on both bridges → user rerouted to the finish, skipping the start | P1 | S |
| V-05 | Auto-pause flaps on every fix in GPS "Saving" (20 m) / Low Power (10 m) for slow walkers; ~20 % moving time lost | P1 | S |
| V-06 | iOS saves car navigation and "Drive" as `.other` workouts in Health, every walk as `.hiking` | P1 | S |
| V-07 | iOS ignores HKWorkoutSession state changes/failures | P1 | S |
| V-08 | Guidance shares one serial queue with loop/trail searches → turn taps freeze up to 30 s | P1 | M |
| V-09 | Wear: possible use-after-free of `WearMap` after the 2 s release timeout | P1 | S |
| V-10…12 | Metrics: Wear distance has no jitter gate and grows while paused; altitude splices GPS (ellipsoid) with DEM, no barometer; current pace stale at stops | P1 | M |

Then: the measurement and power batch (V-13, V-14, V-16), release gates (V-20…V-25), and moving each fixed policy into
`libs/wearable` as it is fixed (V-27), so that the fix exists once and not in both Swift and Kotlin.

## Decisions that belong to the owner (do not decide them in code)

1. **Parity definition.** The owner's rule is "full parity of iOS and Wear OS before anything else, then cut both
   apps alike". Review 10 T1 proposes redefining parity as "the same numbers from the same C++ code", proven by
   replaying one GPS trace through both apps, with screens frozen. Needs the owner's yes.
2. **Map hosting and distribution** for the planned own app (OM's servers and IDs are used today; ODbL attribution
   is missing on the watches). 10 T8 and 07 §4 suggest deciding by 2027-01-31.
3. **Summary distance rule:** HealthKit's fused distance on watchOS vs our own on both (10 §1, 01 open Q7).
4. **Committed screenshots** in `docs/wearables_research/` may show real workout data in a public repo (ENG-14).
5. **Target user:** the reviews recommend hiking first, cycling supported but untuned, car mode removed from the watch.

## Owner's design choices to keep (not bugs)

The position shown as a dot with a look beam (a small movement arrow planned, step 19); small map buttons near the
round rim (32 dp visual in a 48 dp target); a menu like Apple's Workout app; labels that never wrap (marquee: but
finite rounds, and numbers kept outside it, see V-36/V-45); no settings on the navigation screen (voice only in
settings); the turn panel only shortly before a turn (Wear does this, watchOS not yet: V-32). Full list: 06 D1-D14.

## Prompt template for Fable

> Read `docs/wearables_review/README.md` and `09_verified_issues.md`. Task: <V-NN or prompt N from 10 §5>.
> Read only the files named in that row and the cited sections of `<topic file>`. Do not re-verify other findings.
> Answer with: decision, patch plan (signatures, not full code), tests, risks. Max ~150 lines. Then implement on a
> `wearables-<platform>-<topic>` branch if I say go.

## Not covered or not verifiable here

Device behaviour (orphaned HK sessions, background URLSession relaunch, Double Tap, real GPS/barometer), every
battery %/h figure (hypotheses until 05 §5's protocol is run), store-review wording, ktlint/detekt (not installed;
not run). P2/P3 findings of 01-08 were not re-checked by 09.
