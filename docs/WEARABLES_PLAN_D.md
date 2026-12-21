# Wearables: the work plan for section D

Written 2026-12-21, after section C. The same way of working as [WEARABLES_PLAN_C.md](WEARABLES_PLAN_C.md): its
roles, rules, lanes and gate hold here unchanged (core first, both watches from one spec, strings only in
`strings.txt`, one smoke check per coder on the smallest watches, a review of each wave's diff, the verifier's
verdict). Branch: `wearables-integration-4`, cut from `wearables`; `wearables` only on the owner's word.

The one full run on the devices is made at the very end of all the stages (the owner, 2026-12-21), not after D.

The formulas are in [wearables_review/11_opus_specs.md](wearables_review/11_opus_specs.md). Every new input (pressure) goes through the workout journal, so a replay gives the same numbers, and gets a fixture in the parity
harness (`libs/wearable/wearable_tests/README.md`). D1 (`cumAscent`) was built in C.

## Dropped by the owner (2026-12-21)

The charge to the finish (D5, and with it step 14 "Battery in sight" of [WEARABLES_PLAN.md](WEARABLES_PLAN.md)): no
drain estimate, no forecast, no field and no warning. The watch shows its battery itself and the user judges. Nothing
of it was built.

## Wave D1: when do I arrive

| Task | Lane for this wave | What |
|---|---|---|
| **D-A. Arrival with the rests** | core `guidance`, `personal_pace`, `route_ahead`, `daylight`; both navigators only to pass what the core gives | The time left and the arrival count the user's rests: the rest ratio ρ = (ρ0·T0 + T_paused) / (T0 + T_moving) as specified, so a hike with stops gets an arrival that holds. The sunset warning when the arrival is after sunset − max(20 min, 0.1·T_left). Ahead's times use the same. |

## Wave D2: height and heading

| Task | Lane | What |
|---|---|---|
| **D-C. The barometric height** | core `workout_session`, `activity_journal`, `workout_metrics`, a new `barometer.*`; the workout bridges; the altimeter of each platform | Δh = 29.27·T·ln(p_ref / p), a 2 m dead band, the offset tied to the terrain with a slow correction; the height and the climb in a recording without a route ("Height —" today). Pressure is a journaled input. Only a real watch can show it: the emulators have no sensor. |
| **D-D. A calm heading** | core `position_mark` and what turns the map; `MapModel.*` | The heading as a circular mean with the 1.0 / 0.5 m/s hysteresis, for the map's turn and the compass triangle. |

## After D: the order set by the owner (2026-12-22)

1. ~~A carried load for walks.~~ Built and then removed by the owner (2026-12-22): both platforms measure a
   workout's energy mainly from the heart rate, so a pack already shows in their own figure; a setting would change
   only a fallback. If it returns, it is as a forecast before the outing (the route's time and arrival with a
   pack), not as calories.
2. **Fixes and discomforts of the screens**, whatever is found while using the apps: collected as a list first, then
   built by lane as in section C.
3. **The full run and fixing.** Every scenario on the smallest and the largest watch of each platform, the parity
   table, each owed row of C0 and C9 and of [WEARABLES_PLAN_C.md](WEARABLES_PLAN_C.md) closed or carried over by
   name; what it finds is fixed and only those paths are rerun.
4. **Saving the battery: the way between GPS fixes by the sensors.** The GPS asked less often, the position and the
   track between its fixes from the steps, the heading and the motion, each fix a correction. The study exists:
   [wearables_research/gps_between_fixes.md](wearables_research/gps_between_fixes.md), stage I of
   [WEARABLES_PLAN.md](WEARABLES_PLAN.md) and its references. A plan by waves and lanes is written before any coder
   starts; much of it only a real watch can settle.
5. **The rest, stage H first (the owner, 2026-12-22):** stage H (the Neon Blue and Roadster views,
   [wearables_research/neon_side.md](wearables_research/neon_side.md)), then steps 13 and W6 (the watch face, tiles),
   17 (safety without a server), the upstream merge, step 18, W7. Steps 15, 16 and the phones' part of 19 are to be
   confirmed or dropped by the owner; step 14 is dropped with the battery forecast.
