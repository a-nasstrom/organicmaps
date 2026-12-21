# Wearables: the work plan for section D

Written 2026-12-21, after section C. The same way of working as [WEARABLES_PLAN_C.md](WEARABLES_PLAN_C.md): its
roles, rules, lanes and gate hold here unchanged (core first, both watches from one spec, strings only in
`strings.txt`, one smoke check per coder on the smallest watches, a review of each wave's diff, the verifier's
verdict). Branch: `wearables-integration-4`, cut from `wearables`; `wearables` only on the owner's word.

The one full run on the devices is made at the very end of all the stages (the owner, 2026-12-21), not after D.

The formulas are in [wearables_review/11_opus_specs.md](wearables_review/11_opus_specs.md). Every new input (pressure,
battery level) goes through the workout journal, so a replay gives the same numbers, and gets a fixture in the parity
harness (`libs/wearable/wearable_tests/README.md`). D1 (`cumAscent`) was built in C.

## Wave D1: when do I arrive, and does the charge last

| Task | Lane for this wave | What |
|---|---|---|
| **D-A. Arrival with the rests** | core `guidance`, `personal_pace`, `route_ahead`, `daylight`; both navigators only to pass what the core gives | The time left and the arrival count the user's rests: the rest ratio ρ = (ρ0·T0 + T_paused) / (T0 + T_moving) as specified, so a hike with stops gets an arrival that holds. The sunset warning when the arrival is after sunset − max(20 min, 0.1·T_left). Ahead's times use the same. |
| **D-B. The charge to the finish** (D5 and step 14) | new core files `battery_forecast.*`; the power bridges (`MWMWatchPower.*`, a Wear twin); one field on the metric pages and the navigation screen | The drain estimated as specified (Gamma-Poisson with forgetting, half-life 30–45 min) from the battery level the platform reports; the forecast against the time left from D-A's number as an input; told as "lasts / does not last to the finish, about N h left", and a warning once when it will not. The level is journaled. |

D-B takes the time left as a plain input, so it does not wait for D-A. Neither touches the other's files; the shared
files (`MapModel.*`, `OrganicMapsWatchApp.swift`, `AppState.kt`, `WearApp.kt`) belong to D-B in this wave.

## Wave D2: height and heading

| Task | Lane | What |
|---|---|---|
| **D-C. The barometric height** | core `workout_session`, `activity_journal`, `workout_metrics`, a new `barometer.*`; the workout bridges; the altimeter of each platform | Δh = 29.27·T·ln(p_ref / p), a 2 m dead band, the offset tied to the terrain with a slow correction; the height and the climb in a recording without a route ("Height —" today). Pressure is a journaled input. Only a real watch can show it: the emulators have no sensor. |
| **D-D. A calm heading** | core `position_mark` and what turns the map; `MapModel.*` | The heading as a circular mean with the 1.0 / 0.5 m/s hysteresis, for the map's turn and the compass triangle. |

## After D

The owner goes through the remaining stages (E: steps 13–17, 19 on the phones; H: the Neon Blue and Roadster views;
the carried load for walks; the upstream merge) before any of them starts: several fit the hiking app less than
others.
