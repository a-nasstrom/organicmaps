# Garmin / Firstbeat workout and terrain metrics: what is published, what is proprietary, what an Apple Watch app could reuse

Scope: Firstbeat-based metrics (Training Effect, EPOC, Recovery, Performance Condition, VO2max incl. walking, Body Battery, Endurance Score, Hill Score), MTB Grit and Flow, ClimbPro climb score/categories, Trailforks difficulty, overlap with HealthKit. Research date: 2026-12-14.

Legend: **[PUBLISHED]** method or numbers given in a primary source; **[PARTIAL]** inputs/scale published, model not; **[PROPRIETARY]** only marketing description.

## 1. Grit and Flow (Garmin MTB dynamics): how they are computed, scale, what "hard" means

### Takeaway
Garmin published only inputs and direction of the scale: Grit = rider-independent trail difficulty from GPS + elevation + accelerometer; Flow = rider-dependent smoothness (lower is better, roughly 0-20+). No formula, no units, no "hard" threshold for Grit, no validation study. **[PROPRIETARY]**

### Cited Findings
- Launched with Edge 530/830 on 2019-04-24; Garmin's press release describes Grit as rating ride difficulty "using GPS, elevation and accelerometer data" and Flow as measuring "how smoothly a cyclist descends a trail" — [Garmin press release 2019](https://www.garmin.com/en-US/newsroom/press-release/sports-fitness/2019-introducing-the-edge-530-and-edge-830-gps-cycling-computers-from-garmin-with-advanced-mapping-safety-features-and-dynamic-performance-insights/); also [Pinkbike first look](https://m.pinkbike.com/news/first-look-garmins-new-edge-530-and-830-cycling-computers.html)
- Garmin data-field definitions (device manuals): Grit = difficulty measure based on elevation, gradient and rapid changes in direction; Flow = how consistently you maintain speed and smoothness through turns in the current activity — [Garmin Forerunner 945 manual, Data Fields](https://www8.garmin.com/manuals/webhelp/forerunner945/EN-US/GUID-5176B6E4-F272-4437-BDA7-85B31231CB3E.html); [Edge 530 manual, Data Fields](https://www8.garmin.com/manuals-apac/webhelp/edge530/EN-SG/GUID-1BA097B2-70A1-4A42-B79C-EA754ED9444E-9038.html) (wording relayed by search summary; same text appears across Edge/Forerunner/Enduro manuals)
- Grit is meant to be rider-independent: "If two riders ride the same exact trail, they should get the same Grit score"; "The higher the number the harder the course." Flow: "A lower number is a better score"; braking hurts it; two riders on the same route can get very different Flow — [DC Rainmaker Edge 830 review](https://www.dcrainmaker.com/2019/04/garmin-cycling-depth-review.html)
- Flow shown on a 0-20+ scale, lower = smoother; Grit described as independent of rider ability and using altitude, GPS track and acceleration values — [bike-magazin.de](https://www.bike-magazin.de/en/bike-computer/garmin-relaunches-popular-edge-gps-computers/); [Bike-Discount review](https://news.bike-discount.de/en/garmin-edge-830-gps-bike-computer-review/)
- Grit/Flow available as activity and per-lap fields; Garmin Connect colors them on the map and charts; the MTB package also counts jumps (distance, hang time) — [DC Rainmaker](https://www.dcrainmaker.com/2019/04/garmin-cycling-depth-review.html); [Velo review](https://velo.outsideonline.com/road/road-racing/reviewed-garmin-edge-830/?scope=anon)
- User reports (not official): Grit driven by elevation gain and twists/turns, "little if anything to do with roughness"; Flow uses accelerometer to detect unnecessary braking; metrics only appear when the bike profile type is MTB — [Garmin forum thread](https://forums.garmin.com/sports-fitness/cycling/f/edge-530/164768/grit---community-sourcing-feature)
- DCR gives no numeric Grit examples or difficulty equivalents and no information on how Garmin developed/validated the scores — [DC Rainmaker](https://www.dcrainmaker.com/2019/04/garmin-cycling-depth-review.html)

### Inferences
- Grit is essentially "climb + curvature + vibration" accumulated over distance, unbounded (grows with ride length), so it is a *ride* load number, not a trail grade comparable to IMBA/British Cycling colours. Its rider-independence claim conflicts with the accelerometer input (speed changes vibration), which suggests the accelerometer term is minor.
- A route-only analogue (no ride needed) is possible from map data the app already has: elevation profile + polyline curvature + surface/`mtb:scale` tags. This is closer to the app's existing British Cycling grade than to Grit, and would not need a new number on screen.
- Flow could be reimplemented roughly from GPS speed variance in descents plus wrist accelerometer braking spikes, but a wrist IMU is decoupled from the bike (handlebar-mounted Edge vs. wrist), so a wrist Flow would be noisier. Low value for a hiking/road-focused watch app.

### Gaps
- No Garmin formula, unit, typical range or "hard" threshold for Grit found; no validation study for either metric.
- Not verified whether the accelerometer is the Edge's internal IMU only (handlebar) or also watch-based on Fenix/Epix MTB profiles.

## 2. Hill Score and Endurance Score: inputs, method, what they say about a person on hills

### Takeaway
Both are 2023 Garmin/Firstbeat composites of VO2max + training history; bands are published, models and weightings are not **[PARTIAL]**. Hill Score is the only Garmin metric explicitly about hill capacity: it uses uphill segments >= 2% grade from outdoor run/walk/hike, split into hill strength (short hard climbs) and hill endurance (long steady climbs).

### Cited Findings
- Hill Score: "current capacity for uphill running based on your training history and a VO2 max. estimate from the last two months"; watch detects uphill segments with 2% grade or more during outdoor running, walking or hiking; shows hill endurance, hill strength and trend — [Garmin epix Gen 2 manual, Hill Score](https://www8.garmin.com/manuals/webhelp/GUID-E5C62F3F-DCE3-4197-8CA5-E419B2A55D12/EN-GB/GUID-A805A45B-D4A6-468B-A2E4-77325B876F52.html); same in [fenix 9 manual](https://www8.garmin.com/manuals-apac/webhelp/fenix9/EN-SG/GUID-183E1504-A154-45C0-A583-23A95BE367C2-5966.html)
- Hill Score bands: Recreational 1-24, Challenger 25-49, Trained 50-69, Skilled 70-84, Expert 85-94, Elite 95-100 — [Garmin manual](https://www8.garmin.com/manuals/webhelp/GUID-E5C62F3F-DCE3-4197-8CA5-E419B2A55D12/EN-GB/GUID-A805A45B-D4A6-468B-A2E4-77325B876F52.html)
- Third-party detail: hill endurance built from time climbing and elevation gain at low intensity (walking uphill counts); hill strength from hard high-intensity uphill efforts judged by effort, not pace; treadmill incline excluded; bands relative to same age/sex; weighting unpublished; no validation study; launched May 2023; limited to flagship/Forerunner 9xx devices — [the5krunner Hill Score](https://the5krunner.com/garmin-features/performance/hill-score/)
- Endurance Score inputs: VO2max (running and power-meter cycling; estimated from age/sex/BMI/activity if missing), training history over ~2-3 months and ~2 weeks, longest activities weighted, only HR-recorded activities count, sport weighting undisclosed — [the5krunner Endurance Score](https://the5krunner.com/garmin-features/performance/endurance-score/)
- Endurance Score bands (age 21-39): men Recreational < 5,099 ... Elite >= 8,800; women Recreational < 4,699 ... Elite >= 7,300; seven bands (Recreational, Intermediate, Trained, Well Trained, Expert, Superior, Elite); age/sex-specific tables in the manual; Garmin told DCR pro Ironman athletes score ~11,000 — [the5krunner](https://the5krunner.com/garmin-features/performance/endurance-score/); [Garmin manual, Endurance Score Ratings](https://www8.garmin.com/manuals/webhelp/GUID-C144B465-A0C8-4FE9-AFE6-41A3FE3F1D9A/EN-US/GUID-573861DC-64B1-4120-847F-A944BA683DBA.html)
- No validation of the composite; VO2max input itself had 7.05% MAPE for Fenix 6 (Carrier et al., Sensors 2025, as reported) — [the5krunner](https://the5krunner.com/garmin-features/performance/endurance-score/)
- Related published load numbers: acute load is a weighted sum of EPOC over recent days; load ratio = acute/chronic: < 0.8 low, 0.8-1.4 optimal, 1.5-1.9 high, >= 2.0 very high — [Garmin Descent Mk3 manual, Acute Load](https://www8.garmin.com/manuals-apac/webhelp/descentmk3series/EN-SG/GUID-4717F6BA-B325-4EF0-B70E-215E9C0C3490-8538.html); [fenix 9 Acute Load](https://www8.garmin.com/manuals-apac/webhelp/fenix9/EN-SG/GUID-2D2CEC9E-ABEB-4C94-94D0-F20CE555F634-3187.html)

### Inferences
- What Hill Score "says about a person on hills" is mostly VO2max plus how much and how hard they climbed recently. The app could show a transparent, per-workout version without a model: time and ascent on >= 2% grades, vertical speed (VAM, m/h) on climbs, and HR on climbs. These are derivable from GPS + barometric altitude + HR on Apple Watch and fit the existing elevation section; a 1-100 score would add clutter and an unvalidated number.
- Endurance Score duplicates conceptually Apple's training load / VO2max and needs months of history; not a fit for a maps app.

### Gaps
- Garmin's own explanation of how hill strength vs hill endurance are computed (beyond "short hard" vs "long steady") not found in a primary source.

## 3. Firstbeat white papers: Training Effect, EPOC, Recovery, Performance Condition, VO2max (incl. walking)

### Takeaway
Firstbeat published model structure, inputs, scales and validation numbers, but not the actual equations/coefficients; key steps are patented. EPOC -> Training Effect scale and VO2max-from-HR-speed are documented well enough to build a *similar* (not identical) algorithm from public physiology; Body Battery, Recovery Time and Performance Condition are described only at the input level. **[PARTIAL]** throughout.

### Cited Findings
**EPOC (2005 white paper)**
- Model: EPOC(t) = f(EPOC(t-1), exercise_intensity(t), Δt) (Saalasti 2003); intensity is %VO2max derived from HR-derived information (HR, HRmax, respiration rate); built from a meta-analysis of 48 exercise settings, 158 subjects, durations 2-180 min, intensities 18-108% VO2max; accumulation is a combination of fitted "upslope" and "downslope" formulas (shown only as figures) — [Firstbeat EPOC white paper 2005 (third-party mirror)](https://www.wanarun.net/blog/wp-content/uploads/2013/07/EPOC_white_paper.pdf); official download page [firstbeat.com](https://www.firstbeat.com/en/download-epoc-excess-post-exercise-oxygen-consumption/)
- EPOC barely accumulates below ~30-40% VO2max and accumulates continuously above ~50% — same source
- Validation (Rusko et al. 2003): 32 adults, cycle ergometer; r² = 0.79 vs measured EPOC; MAE 9.4 / 14.0 / 16.9 ml/kg at 40% / 70% / maximal; pooled MAE 13.7 ml/kg; r² = 0.79 vs blood lactate — same source
- Patent covering the approach: US 7,805,186 "System for monitoring and predicting physiological state under physical exercise" — [USPTO](https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/7805186)

**Training Effect (2017 white paper)**
- Aerobic TE "is defined by the peak EPOC achieved during the session", scaled to the user's fitness level/training history; Anaerobic TE from detection of high-intensity intervals above VO2max intensity (from heartbeat dynamics, optionally speed/power) and modeling anaerobic work — [Firstbeat Aerobic and Anaerobic TE white paper 2017](https://www.firstbeat.com/wp-content/uploads/2015/10/FFW609US05-171.pdf)
- Aerobic TE scale: 0.0-0.9 No effect; 1.0-1.9 Minor (e.g. 30 min at 60-70% HRmax); 2.0-2.9 Maintaining (60 min at 70-75% HRmax); 3.0-3.9 Improving (75-85% HRmax); 4.0-4.9 Highly improving (85-95% HRmax intervals); 5.0 Overreaching — same source
- Anaerobic TE uses the same 0-5 bands — same source
- The EPOC -> TE mapping per fitness level (the lookup table) is not given in either paper — [EPOC WP](https://www.wanarun.net/blog/wp-content/uploads/2013/07/EPOC_white_paper.pdf), [TE WP](https://www.firstbeat.com/wp-content/uploads/2015/10/FFW609US05-171.pdf)

**VO2max (2014/2017 white paper)**
- Steps: log age (minimum); record HR + speed; segment data by HR range and compute reliability per segment; fit linear or nonlinear HR-speed dependency on reliable segments; excluded: soft ground, steep downhill, stops with elevated HR, cardiovascular drift; the reliability detection is "Firstbeat patented technology" — [Firstbeat VO2max white paper](https://www.firstbeat.com/wp-content/uploads/2017/06/white_paper_VO2max_30.6.2017.pdf)
- Accuracy: running MAPE ~5% (2,690 runs, 79 runners); 75% of runs got an estimate after 2 km; cycling (power + HR, 29 cyclists) MAPE ~5%; **walking (42 walks, 32 persons) MAPE ~6%**; uses age-based HRmax: 15 bpm too low -> ~9% error, 15 bpm too high -> ~7% — same source
- Walking test (Firstbeat Life): 30-min self-paced brisk walk using HR, walking speed, HRV and acceleration; JMIR Cardio study n = 74: mean diff -0.1, MAE 3.1 ml/kg/min (10.4%), ICC 0.88 — [Firstbeat fitness level page](https://www.firstbeat.com/en/science-and-physiology/fitness-level/)
- Garmin: VO2max estimated from outdoor running with GPS or cycling with a power meter, using HR; analysis "provided with permission from The Cooper Institute"; indoor runs excluded — [Garmin Forerunner 965 manual, Performance Measurements](https://www8.garmin.com/manuals-apac/webhelp/forerunner965/EN-SG/GUID-B1488BAE-8665-4AED-B686-28F8C85D2699-8828.html); [Garmin Training Status page](https://www8.garmin.com/manuals-apac/webhelp/descentg2/EN-SG/GUID-4FEB1152-C786-4DA8-B09F-4A98B5164F0A-2952.html)

**Performance Condition**
- Compares real-time pace, HR and HRV with average fitness, as % deviation from baseline VO2max; range -20 to +20; shown after the first 6-20 min — [Garmin FR965 manual](https://www8.garmin.com/manuals-apac/webhelp/forerunner965/EN-SG/GUID-B1488BAE-8665-4AED-B686-28F8C85D2699-8828.html)

**Recovery Time, Body Battery**
- Recovery time = time remaining before fully recovered for the next hard workout — [Garmin FR245 manual](https://www8.garmin.com/manuals/webhelp/forerunner245/EN-US/GUID-F5BF67CE-C94E-4842-AE96-A7A05C85B732.html)
- Firstbeat 24-h stress/recovery method classifies periods into stress, recovery and physical activity from long-term HRV; Body Battery builds on it — [Firstbeat Stress and recovery white paper](https://www.firstbeat.com/wp-content/uploads/2015/10/Stress-and-recovery_white-paper_20145.pdf); separate [Firstbeat Recovery white paper](https://www.firstbeat.com/wp-content/uploads/2015/10/Recovery-white-paper_15.6.20153.pdf)

### Inferences
- Reimplementable "in spirit" from public info: (a) a per-workout aerobic load from %HRR/%VO2max over time (TRIMP or an EPOC-like integrator) mapped to the published 0-5 TE labels; (b) VO2max from HR-speed regression on flat, steady walking/running segments. Exact Firstbeat equivalence is not possible: the upslope/downslope coefficients, the fitness-scaled EPOC->TE table and the reliability detector are unpublished and patented.
- Recovery Time and Body Battery require 24/7 HRV and sleep data and proprietary models; not a maps-app concern.

### Gaps
- Exact EPOC equations and EPOC->TE thresholds per fitness level: not in public papers (likely in Saalasti 2003 PhD thesis, University of Jyväskylä; not fetched).
- Recovery Time model (EPOC-based?) not documented in any source found; Body Battery formula/scale not verified from a primary page in this session.
- Whether current Garmin watches estimate VO2max from walking/hiking (Firstbeat supports walking) not confirmed; the FR965 manual names running and cycling only.

## 4. Garmin/Trailforks terrain and route difficulty scores vs NPS and British Cycling

### Takeaway
Garmin's only published route-difficulty formula is ClimbPro's climb score = average grade (%) × length (m), with categories HC/1/2/3/4/uncategorized **[PUBLISHED]**. Trail difficulty on Garmin MTB units comes from Trailforks ratings (IMBA green/blue/black/double-black or UK/European scale), which are human-assigned, not computed.

### Cited Findings
- ClimbPro: climb score "calculated using the grade multiplied by the length of the climb"; a climb must be >= 500 m long with >= 3% average grade; categories: HC > 80,000 (dark red), Cat 1 > 64,000 (red), Cat 2 > 32,000 (orange), Cat 3 > 16,000 (yellow), Cat 4 > 8,000 (green), Uncategorized > 1,500 (green) — [Garmin Edge 840 manual, Using ClimbPro](https://www8.garmin.com/manuals/webhelp/GUID-16B12CFE-F96E-4DE9-9F5F-8C4A5936D3B9/EN-US/GUID-EBAEC138-B55A-4730-8C10-DF21A40302A9.html)
- Older filter settings: all climbs >= 1,500; medium-to-large >= 3,500; only large >= 8,000 — [Garmin Edge 830 manual, Using ClimbPro](https://www8.garmin.com/manuals/webhelp/edge830/EN-US/GUID-EBAEC138-B55A-4730-8C10-DF21A40302A9.html) (relayed by search summary)
- Newer units: Climb Detection by category, mode "When Navigating" or "Always" (free-ride), terrain type selection; climbs colored by score based on length and gradient — [Garmin Edge 850 manual](https://www8.garmin.com/manuals-apac/webhelp/edge850/EN-SG/GUID-58124EDF-D611-4609-9A05-5BAC9C56730A-5313.html); free-ride on Edge 1040 needs an extra map layer — [the5krunner ClimbPro](https://the5krunner.com/garmin-features/navigation/climbpro/)
- ClimbPro screen shows remaining distance, remaining average gradient, current gradient, remaining ascent; Climb Explore sorts by distance, ascent, length, grade — [Garmin Edge 840 manual](https://www8.garmin.com/manuals/webhelp/GUID-16B12CFE-F96E-4DE9-9F5F-8C4A5936D3B9/EN-US/GUID-EBAEC138-B55A-4730-8C10-DF21A40302A9.html)
- Edge 830 ships with Trailforks data (~130,000 trails with ratings); ForkSight shows difficulty grades/distances at forks — [DC Rainmaker](https://www.dcrainmaker.com/2019/04/garmin-cycling-depth-review.html)
- Trailforks stores difficulty as numbered codes; IMBA scale (green circle, blue square, black diamond, double black) or UK/European scale, selectable per region — [Trailforks help](https://help.trailforks.com/hc/en-us/articles/5446886918167-How-to-Change-the-Rating-System-of-a-Region); [Trailforks metadata](https://www.trailforks.com/about/metadata/)
- OSM mapping of IMBA: 0 easiest (white), 1 easy (green), 2 more difficult (blue), 3 very difficult (black), 4 extremely difficult (double black) — [OSM wiki mtb:scale:imba](https://wiki.openstreetmap.org/wiki/Key:mtb:scale:imba)
- IMBA ratings are only locally consistent ("a black diamond in one region may be a blue square in another") and not fully objective — [IMBA Canada](https://imbacanada.com/trail-difficulty-rating-system/)

### Inferences
- Climb score (grade% × m) equals 100 × (ascent proxy) roughly: 3% × 500 m = 1,500 = 15 m of gain × 100. So Cat 4 ≈ 80 m, Cat 3 ≈ 160 m, Cat 2 ≈ 320 m, Cat 1 ≈ 640 m, HC ≈ 800+ m of climb gain (for constant grade). It is a pure geometry score, trivially computable from the app's elevation profile, and maps directly to the existing 3/6/9/12% bike slope bands. Of everything here, it is the cheapest, most transparent, offline-friendly addition (route preview: "2 climbs: Cat 3, Cat 4").
- Comparison: NPS hiking rating (sqrt(gain_ft × 2 × miles)) and British Cycling grades rate a whole route; ClimbPro rates individual climbs; Grit rates a ride after the fact; IMBA/Trailforks rates technical trail features by human judgement. They are complementary, not substitutes. OSM's `mtb:scale:imba` tag can supply the IMBA/Trailforks-type grade offline without Trailforks.

### Gaps
- No Garmin-computed hiking or trail-running difficulty score found (Garmin relies on ClimbPro for climbs and Trailforks for MTB).
- IMBA's official numeric criteria (tread width, grade, obstacle height) not verified from the primary chart.

## 5. What works with Apple Watch sensors / HealthKit, and what duplicates HealthKit

### Takeaway
Apple already provides VO2max (Cardio Fitness, from outdoor walk/run/hike) and workout effort scores; reproducing Firstbeat VO2max, Training Effect or Endurance Score would duplicate or compete with them. Terrain-derived metrics (climb categories, time/ascent on >= 2% grades, Grit-like route difficulty from map data) need only GPS + barometer + map and do not duplicate HealthKit.

### Cited Findings
- Apple Cardio Fitness (VO2max): estimated only from Outdoor Walk, Outdoor Run and Hiking workouts in the Workout app; range 14-65 ml/kg/min; uses age, sex, weight, height, HR-affecting medications; classifications for age 20+; Series 3 or later; needs 24 h wear and several qualifying workouts; no accuracy figures published by Apple — [Apple Support: Cardio Fitness](https://support.apple.com/en-us/108790)
- HealthKit effort: system creates `.estimatedWorkoutEffortScore` for walking, running, hiking and cycling; third-party apps must write their own `.workoutEffortScore` sample and relate it to a workout; developers report delays and sparse documentation — [Apple Developer Forums 764884](https://developer.apple.com/forums/thread/764884); [Apple Developer Forums 772319](https://developer.apple.com/forums/thread/772319)
- Firstbeat VO2max needs HR + speed and age-based HRmax; error rises to ~7-9% with a ±15 bpm HRmax error — [Firstbeat VO2max white paper](https://www.firstbeat.com/wp-content/uploads/2017/06/white_paper_VO2max_30.6.2017.pdf)
- Grit uses an accelerometer (on Edge: bike-mounted) plus GPS/elevation — [Garmin press release](https://www.garmin.com/en-US/newsroom/press-release/sports-fitness/2019-introducing-the-edge-530-and-edge-830-gps-cycling-computers-from-garmin-with-advanced-mapping-safety-features-and-dynamic-performance-insights/)

### Inferences (classification for the app)
- **Duplicates HealthKit / Apple, skip:** VO2max estimation (Apple Cardio Fitness covers walk/run/hike, the app's main activities); Endurance Score and acute/chronic load (Apple Training Load in watchOS 11+ is the analogue; not verified in a primary source this session); Body Battery, Recovery Time, HRV status (need 24/7 HRV + sleep; Apple Vitals/sleep cover this space).
- **Possible with Apple Watch data, low priority:** Aerobic Training Effect 0-5 label from an EPOC-like or TRIMP integrator over HR (HR available live); overlaps conceptually with Apple effort score (1-10). If added, write it as `.workoutEffortScore` rather than inventing a new scale. Performance Condition needs a stable personal VO2max baseline (could read Apple's VO2max from HealthKit) plus speed on flat ground; noisy on trails.
- **Terrain metrics with no HealthKit equivalent, best fit for a maps app:** ClimbPro-style climb score and categories (route preview and summary); per-workout climb stats (time and ascent on >= 2% grades, VAM, HR on climbs), i.e. the transparent pieces behind Hill Score; route-level technical difficulty from OSM `mtb:scale`/`mtb:scale:imba`/`sac_scale` tags instead of Grit.
- **Needs Garmin-specific hardware/data, skip:** Flow (bike-mounted IMU, MTB dynamics), jump metrics, Trailforks proprietary ratings, cycling VO2max from power meter.

### Gaps
- No public Apple documentation of the Cardio Fitness algorithm or its accuracy; HealthKit identifier `HKQuantityTypeIdentifier.vo2Max` and Apple Training Load availability to third parties not verified from primary docs in this session.
- No source found comparing Garmin Hill Score with any Apple metric.
