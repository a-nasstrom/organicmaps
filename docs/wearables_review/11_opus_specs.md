# 11. Specifications for the implementing sessions

Written 2026-12-19 after reading README, 09, 10, parts of 02 and 05, and `libs/wearable/workout_events.cpp`,
`workout_route.cpp`, `workout_metrics.cpp`, `power_policy.cpp`. Nothing was built or run. Platform API names are from
memory: check each against the vendor's documentation before using it.

Trust order: `09` > this file > `10` > `01`-`08`. Where this file and 10 differ on order, this file wins.

## 1. Direction: the journal is the source of truth

10 treats the recovery journal (A3), the field log (A6) and the golden replay (A8) as three items. They are one file.

- **Write inputs only:** fixes (t, lat, lon, altitude, horizontal accuracy, Doppler speed and its accuracy), heart
  rate, pressure, user events (start, lap, manual pause, mark). Never write derived state.
- **Recovery** replays the journal through the same core `WorkoutSession`; the state after the replay is the state
  before the crash.
- **Parity tests** use the same file as a fixture: one journal must give the same summary on both platforms.
- **Format:** length-prefixed records behind a versioned header (kind, start, route id). The reader stops at the
  first incomplete record: a torn tail after a crash is expected, not corruption, so no checksums or repair.
- **Cadence:** flush every 30 s and on each user or pause event.
- **Size:** 8 h at 1 Hz is about 29k fixes, under 1 MB without delta coding.
- **Time:** a monotonic clock plus one wall-clock anchor in the header. Not checked by the reviews: a time sync from
  the phone mid-hike may break pauses and laps. Find which clock each app uses today before designing.

So `WorkoutSession` in the core is built together with the journal, not after it.

## 2. Formulas

### Auto-pause (V-05, V-28)
The false pause comes only from `AutoPause::Tick`: 15 s of silence is shorter than the time between fixes with a
20 m filter. The resume rule needs no change.

```
silent = max(base, 1.5 * D / v_stop)      // D: the PowerPlan's distance filter, meters
```

With D = 20 m and v_stop = 0.5 m/s this is 60 s. Date the pause at the last fix, not at `now`. `AutoPause` returns
the event together with that effective time; the Kotlin `SILENT_MS` copy goes away. Re-arm when the plan changes.
Test: Saving mode, a 1 m/s walk, no pause.

### Distance (V-10)
```
a step counts when |p - p_last| >= max(3 m, 0.5 * A)     // A: the fix's horizontal accuracy
while paused: add nothing
on resume: add `away` (from the pause anchor); move the resume time back by away / max(v, 2 * v_stop),
           capped at the time since the previous fix
```

### Current speed and pace (V-12)
The Doppler speed, smoothed by time and not by sample count:

```
v <- v + (1 - exp(-dt / tau)) * (v_fix - v)      // tau = 5 s on foot, 3 s by bike
```

- Use a fix's speed only when its speed accuracy is known and <= 1 m/s.
- Evaluate on the 1 s tick. With no fix for longer than `max(3 s, 2 * D / v)`: no value.
- Without Doppler: `(d_last - d(now - 30 s)) / 30 s`, which decays to zero at a stop by itself.
- Average speed, never pace. Pace = 1000 / v; no value below 0.3 m/s.

### Altitude and ascent (V-11)
Ascent comes from the barometer only.

```
dh = 29.27 * T_K * ln(p_ref / p)                 // about 8434 m * ln(p_ref / p) at 15 C
```

- Pressure: a median of 5 samples, then a 2 m dead band. DEM series keep 5 m. GPS heights never feed the ascent.
- Shown altitude = h_baro + b. The first b is the median of (h_DEM - h_baro) over the first 30 s with A <= 15 m.
- Weather drift (about 8 m/h): `b <- b + k * (h_DEM - h_baro - b)` with a 20-30 min time constant and the weight
  `1 / (sigma0^2 + (tan(slope) * A)^2)`, so that DEM hardly counts on a steep slope.
- The dead band becomes a parameter of `GetClimbs`, chosen by source.
- Without a barometer: DEM along the route for the whole workout; never splice sources within one series.
- To check in the docs: `CMAltimeter` on watchOS; `Location.getMslAltitudeMeters()` (API 34+) for the Wear
  ellipsoid offset; writing the ascent to Health with `HKMetadataKeyElevationAscended`.

### Arrival and sunset (V-31)
```
rho = (rho0 * T0 + T_paused) / (T0 + T_moving)   // rho0 = 0.10, T0 = 1 h
arrival = now + (ETA + approach) * (1 + rho)
warn when arrival > sunset - max(20 min, 0.1 * T_left)
```

The approach time is always included, also at the start check and on Wear.

### Ascent along a route (ALG-08)
One `cumAscent[i]` array in `ElevationProfile` at full resolution, filtered once.
`GetAscentBetween(from, to) = cum(to) - cum(from)` with interpolation; ascent left = total - cum(passed). Delete the
Swift and Kotlin copies and the raw sums.

### Heading
Circular mean `atan2(sum(w * sin), sum(w * cos))`. Course to compass with hysteresis: 1.0 m/s up, 0.5 m/s down.

### Battery forecast (05 §7.2)
The Gamma-Poisson scheme stands, with two changes:

- `beta0 = 0.25 h` is too weak, the estimate jumps after 15 minutes. Use 0.5-1 h.
- Add forgetting with a 30-45 min half-life (`alpha <- lambda * alpha + n`, `beta <- lambda * beta + t`), or the
  estimate never notices that the screen is used more.

## 3. Where this differs from the reviews

- **V-08.** 09 proposes two `RouteBuilder`s, which is two loaded graphs in a watch's memory. Cheaper: take the
  position matching off the router's queue (it is geometry, it needs no router) and let a reroute pre-empt a loop
  search. This path was not read in code: verify before building on it.
- **V-04.** The one-line guard in both bridges is right, but the fix belongs in the core: `guidance.cpp` must not
  drop the approach on a failed rebuild. Otherwise it is written twice again.

## 4. Order and model

| Step | What | Model |
|---|---|---|
| 1 | V-02, V-03, V-04, V-06, V-07, V-09: small, one branch each group | Opus |
| 2 | Headers of `ActivityJournal` + `WorkoutSession` (signatures, record format), about 150 lines | Fable |
| 3 | Implementation of step 2 with the formulas above; tests replay a journal | Opus |
| 4 | Barometer, arrival, `cumAscent` | Opus |
| 5 | Power log, then V-13, V-14, V-33; tuning only on measurements | Opus |
| 6 | `NavigationSession` as a state machine | Fable for the header, Opus for the code |

Steps 3 and 4 touch the same core files and run one after the other.
