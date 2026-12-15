# Garmin outdoor watches: power, positioning and safety behaviors (vs Apple Watch)

Scope: how Garmin's GNSS modes, SatIQ, Power Manager, UltraTrac/Expedition, map display settings,
sunset/storm alerts, incident detection and assistance work, as published by Garmin and tested by
reviewers; plus what Apple Watch already provides. Research date: 2026-12-14. Garmin publishes very
few internal thresholds; where a number comes from a forum or reviewer, it is marked.

## 1. GNSS modes and SatIQ / AutoSelect

### Takeaway
Garmin offers GPS-only, All Systems (multi-constellation, single band), All Systems + Multi-band,
and Auto Select (SatIQ), which runs in the background and turns on multi-band only when the
environment needs it. Garmin's own test says multi-band was active only about 15% of an activity;
Garmin publishes no switching thresholds or latency. Multi-band costs roughly 40% of runtime vs All
Systems on older watches, but on fenix 8 the gap shrank to about 8-10%.

### Cited Findings
- Mode definitions: GPS-only uses one constellation and one band; All Satellite Systems adds other
  GNSS constellations on one band; Multi-band uses more than one frequency, "costs more energy but
  filters out errors" — [Garmin engineer Q&A, Aug 2022](https://www.garmin.com/en-US/blog/outdoor/garmin-engineer-talks-satiq-longer-battery-life-same-precise-tracking/)
- Environment rationale: in open sky GPS-only can match All Systems + Multi-band accuracy; in
  canyons, between tall buildings, under dense tree cover and near reflective cliffs single-frequency
  modes are more error-prone — [Garmin engineer Q&A](https://www.garmin.com/en-US/blog/outdoor/garmin-engineer-talks-satiq-longer-battery-life-same-precise-tracking/)
- SatIQ "works in the background to determine which satellite mode your environment calls for" and
  switches in real time; the user is not told which mode is active. In Garmin's "extensive testing"
  multi-band was used "only about 15% of the time during an activity", giving multi-band accuracy
  "nearly 100% of the time". No thresholds, sensors, latency or toggle rate are published —
  [Garmin engineer Q&A](https://www.garmin.com/en-US/blog/outdoor/garmin-engineer-talks-satiq-longer-battery-life-same-precise-tracking/)
- Published runtime trade-off, fenix 7X Solar Sapphire: GPS-only up to 89 h, All Systems up to 63 h,
  All Systems + Multi-band 36 h. No SatIQ number, only "minimal hit" vs All Systems —
  [Garmin engineer Q&A](https://www.garmin.com/en-US/blog/outdoor/garmin-engineer-talks-satiq-longer-battery-life-same-precise-tracking/)
- Current manual wording: "Auto Select" uses SatIQ to pick the best multi-band configuration,
  prioritizing battery; "All Systems + Multi-Band" gives "more consistent track logs" in difficult
  conditions; multiple systems drain the battery faster than GPS-only; "Demo Mode" disables
  satellites — [Garmin manual, Satellite Settings](https://www8.garmin.com/manuals/webhelp/GUID-8D90560B-85C8-4152-B6AB-6D738460D100/EN-US/GUID-5141B701-1530-4827-A4C3-DC21C014F645.html)
- On older/non-multi-band models the list is Off / Use Default / GPS Only / All Systems / UltraTrac;
  All Systems "improves performance in challenging environments and faster position acquisition" but
  drains faster — [Garmin fenix E manual, Activity Settings](https://www8.garmin.com/manuals-apac/webhelp/fenixe/EN-SG/GUID-812DADD4-0F3D-45D0-891C-5F89D5180498-9518.html)
- fenix 8 AMOLED 47 mm (gesture display): GPS-only 47 h, All Systems 38 h, All Systems + Multi-band
  (with SatIQ, footnote) 35 h; with Always-On: 37/30/28 h. 51 mm: 84/68/62 h gesture, 65/54/49 h AOD —
  [Garmin fenix 8 manual, Battery Information](https://www8.garmin.com/manuals/webhelp/GUID-EECCAC99-90D6-4AB1-9A3A-EC433D3365E2/EN-US/GUID-40B16F18-75A1-4B3E-8F1A-AB4919BC9E51.html)
- DC Rainmaker, fenix 8: SatIQ (AutoSelect) uses multi-band "as conditions warrant"; in SatIQ mode it
  "easily beat the claimed specs" even with navigation on; in a downtown test it beat Epix Pro and was
  roughly even with Apple Watch Ultra 2; in the Pyrenees SatIQ tracks of fenix 8 and Epix Pro were
  nearly identical while GPS-only Enduro 3 was "more free-form" —
  [DC Rainmaker fenix 8 review](https://www.dcrainmaker.com/2024/08/garmin-fenix-8-in-depth-review.html)
- DC Rainmaker, Enduro 3: SatIQ with the map page shown ran 70.83 h vs 72 h claim —
  [DC Rainmaker Enduro 3 review](https://www.dcrainmaker.com/2024/08/garmin-enduro-3-in-depth-review-vs-fenix8-solar.html/comment-page-1)
  (figure from search snippet, not re-read on page; treat as moderately certain)
- DC Rainmaker, Enduro 2: used SatIQ for an 8-day hike on one charge; it removes the need to leave
  multi-band always on — [DC Rainmaker Enduro 2 review](https://www.dcrainmaker.com/2022/08/garmin-enduro-review.html)
  (from search snippet)
- Contradicting data point: the5krunner estimated 19 h for fenix 8 with All + Multi-band (forced, not
  SatIQ) and "Normal" power mode, far below Garmin's 32 h claim (which assumes SatIQ) —
  [the5krunner fenix 8 review](https://the5krunner.com/2024/09/16/garmin-fenix-8-review/) (from search snippet)
- Hidden GPS track auto-correction (fenix 8): flagged tracks are corrected in Garmin Connect using
  accelerometer, compass and gyro data; pedestrian activities and open-water swims only; good files
  untouched; map data is NOT used (unlike Apple) —
  [DC Rainmaker fenix 8 review](https://www.dcrainmaker.com/2024/08/garmin-fenix-8-in-depth-review.html)
- User complaints: SatIQ "seems to default back to GPS only" and does not cope well with rapidly
  changing reception; a DC Rainmaker NYC test found All Systems very close to Multi-band —
  [Garmin forum, Forerunner 955 "Experiences with SatIQ"](https://forums.garmin.com/sports-fitness/running-multisport/f/forerunner-955-series/310403/experiences-with-satiq/1650650)
- Apple side: Apple Watch Ultra 3 is marketed with "precision dual-frequency GPS"; there is no user
  GNSS mode setting in Apple's battery/low power docs — [Apple Watch battery](https://www.apple.com/watch/battery/);
  [MacRumors, Ultra 3 battery](https://www.macrumors.com/2025/09/10/apple-watch-ultra-3-battery-life-boost/)

### Inferences
- The SatIQ idea (cheap mode by default, expensive mode only in bad environments) maps to a
  watch-app policy: start with a cheaper accuracy/distance filter, escalate when reported horizontal
  accuracy degrades, the user is near a decision point (turn, junction), or map matching has low
  confidence; drop back after a stable period. Garmin gives no thresholds, so ours must be tuned.
- On Apple Watch the app cannot pick constellations or bands; the only levers are Core Location
  accuracy/distance filter/activity type and update rate. Dual-frequency selection is the OS's job, so
  an "accuracy mode" UI should be framed as update rate/accuracy, not satellite systems. (Inference
  from Apple docs not exposing GNSS mode; not verified against Core Location docs in this note.)
- The fenix 8 table shows multi-band with SatIQ only ~8% below All Systems, so "adaptive high
  accuracy" can be the default, with a fixed low-power mode as the opt-in.

### Gaps
- No published SatIQ inputs (C/N0, satellite count, multipath, HDOP?), hysteresis, or switch latency.
- No independent battery measurement comparing SatIQ vs forced multi-band on the same watch/route.

## 2. Power Manager and power modes

### Takeaway
Power Manager has two parts: Battery Saver (watch mode) and Power Modes (per-activity bundles of
system, activity and GPS settings). Users can edit or add modes; the watch shows the hours gained per
setting change and an estimate in days/hours computed as an average of per-function consumption.
Users report the estimate is often optimistic.

### Cited Findings
- Power Manager: "Battery Saver" adjusts system settings to extend life in watch mode; "Power Modes"
  adjust system, activity and GPS settings during an activity; battery shown as percentage or
  "Battery Estimates" in days/hours; modes can be restored to default —
  [Garmin fenix 6 Pro manual, Power Manager Settings](https://www8.garmin.com/manuals/webhelp/fenix66s6xpro/EN-US/GUID-A4E00381-0673-41A0-8353-67809793E449.html)
- Power modes can disconnect paired sensors and turn on UltraTrac; switched during an activity via
  hold MENU > Power Mode — [Garmin Instinct Solar Tactical manual, Power Modes](https://www8.garmin.com/manuals/webhelp/GUID-DA71CC59-DC5F-4E35-BBC3-33D588DADC81/EN-US/GUID-52F73828-DB82-4BB5-AA25-601740A12022.html)
- Customizing: edit existing or "Add New"; examples are changing GPS setting and disconnecting the
  phone; "The watch displays the hours of battery life gained with each setting change" —
  [Garmin MARQ Expedition manual, Customizing Power Modes](https://www8.garmin.com/manuals/webhelp/marqexpedition/EN-US/GUID-A98507AE-C8FE-4CE7-A441-417DEAC99C65.html)
- fenix 8 activity settings include a default power mode and a "low battery power mode" per activity —
  summarized from [Garmin fenix 8 manual, Activity Settings](https://www8.garmin.com/manuals/webhelp/GUID-EECCAC99-90D6-4AB1-9A3A-EC433D3365E2/EN-US/GUID-3BFA3493-11F9-4CCC-8394-6440CE6A93D7.html) (seen via search snippet; page not fetched)
- Estimate method on sibling devices: "an average value calculated based on the battery consumption of
  each function"; real life depends on usage — Garmin manual text quoted in search results for
  [Power Manager Settings (epix)](https://www8.garmin.com/manuals-apac/webhelp/epix/EN-SG/GUID-4A14228E-B520-43F2-BC36-2DE1C0C9A4CF-8541.html) (uncertain which device page contains this exact sentence)
- Complaints: battery dropped 97 -> 87% in 3 h while the power-mode estimate barely moved; estimates
  believed to use original spec and ignore battery aging —
  [Garmin forum, fenix 6 "shown values power mode against reality"](https://forums.garmin.com/outdoor-recreation/outdoor-recreation/f/fenix-6-series/192012/shown-values-power-mode-against-reality-survey);
  [Garmin forum, fenix 6 "remaining battery life estimates ... not accurate"](https://forums.garmin.com/outdoor-recreation/outdoor-recreation/f/fenix-6-series/265945/remaining-battery-life-estimates-for-an-activity-don-t-seem-to-be-accurate)
- Garmin's fenix 8 battery tips (17 total): change power mode during an activity; battery saver;
  check battery glance; shorter screen timeout; lower brightness; on AMOLED/MicroLED avoid the
  Always-On timeout option; use a watch face that doesn't update every second; GNSS mode prioritizing
  battery; on fenix 8 Pro turn LTE off or set to Auto; stop HR broadcast; turn off wrist HR; manual
  pulse ox; limit notifications; turn off wake words; turn off Bluetooth when unused; "Resume Later"
  for long pauses. Maps are not mentioned —
  [Garmin fenix 8 manual, Tips for Maximizing the Battery Life](https://www8.garmin.com/manuals/webhelp/GUID-EECCAC99-90D6-4AB1-9A3A-EC433D3365E2/EN-US/GUID-7A30002F-B50A-4F1C-84CA-0EADBF4A9759.html)
- Published fenix 8 battery table (gesture / AOD), from
  [Garmin fenix 8 manual, Battery Information](https://www8.garmin.com/manuals/webhelp/GUID-EECCAC99-90D6-4AB1-9A3A-EC433D3365E2/EN-US/GUID-40B16F18-75A1-4B3E-8F1A-AB4919BC9E51.html):
  - AMOLED 47 mm: smartwatch 16 d / 7 d; battery saver 23 d; GPS-only 47/37 h; All Systems 38/30 h;
    All + Multi-band (SatIQ) 35/28 h; All + music 10 h; Max Battery GPS 81 h; Expedition 17 d.
  - AMOLED 51 mm: smartwatch 29/13 d; saver 41 d; GPS-only 84/65 h; All 68/54 h; Multi-band 62/49 h;
    Max Battery GPS 145 h; Expedition 31 d. AMOLED 43 mm: GPS-only 28/22 h; Max Battery 49 h; Expedition 10 d.
  - fenix 8 Pro 47 mm: All + Multi-band 30/23 h; + LTE LiveTrack 12/11 h; Max Battery 70 h; Expedition 14 d.
  - Solar 51 mm (typical / with 50,000 lux sun): GPS-only 95/149 h; All 68/92 h; Multi-band 52/65 h;
    Max Battery GPS 186/653 h; Expedition 50/118 d.
  - Footnotes: Multi-band figures "assume typical use with SatIQ"; solar figures assume 50,000 lux
    outdoors (3 h/day for daily modes).
- fenix 8 Solar vs fenix 7 Pro Solar claim (47 mm): GPS-only 73 -> 92 h; All 48 -> 59 h; All + Multi-band
  26 -> 43 h — [DC Rainmaker fenix 8 review](https://www.dcrainmaker.com/2024/08/garmin-fenix-8-in-depth-review.html)
- DC Rainmaker: 47 mm AMOLED, always-on, ~6 days with 1-2 h GPS/day (SatIQ); keeping ClimbPro data
  fields up instead of the map uses less battery —
  [DC Rainmaker fenix 8 review](https://www.dcrainmaker.com/2024/08/garmin-fenix-8-in-depth-review.html)

### Inferences
- The per-setting "hours gained" UI is a cheap, high-value pattern for our app: show projected
  remaining navigation time for the current policy and the delta for "map off / lower GPS rate".
- The estimate complaints suggest computing it from measured drain in the current session (watchOS
  exposes battery level) rather than from a static per-feature model.
- Garmin's AOD vs gesture spread (e.g. 47 h vs 37 h GPS-only) shows the display is the second largest
  consumer after GNSS on AMOLED; our Always On "next turn + minutes left" screen is the right shape.

### Gaps
- The exact list of settings in a fenix 8 custom power mode (display, wrist HR, phone, map?) and the
  names/contents of default modes were not found on fetched pages; the PDF manual would have them.
- "Max Battery GPS" internals (likely UltraTrac-like sampling) are not described on the battery page.

## 3. UltraTrac and Expedition

### Takeaway
UltraTrac records track points and sensor data less often (default one point per minute, adjustable
on older models), periodically turning GPS off and filling speed/distance from the accelerometer;
Garmin only says quality decreases. Expedition is a separate activity that records a point once an
hour by default, skips nights, and turns off sensors and the phone link, giving weeks of runtime.
No quantitative accuracy data exists for either.

### Cited Findings
- UltraTrac "records track points and sensor data less frequently", extending battery but decreasing
  "the quality of recorded activities" — [Garmin fenix E manual](https://www8.garmin.com/manuals-apac/webhelp/fenixe/EN-SG/GUID-812DADD4-0F3D-45D0-891C-5F89D5180498-9518.html)
- Default one point per minute, adjustable (older tactix/fenix 2 docs) —
  [Garmin tactix manual, About UltraTrac](https://www8.garmin.com/manuals/webhelp/tactix/EN-US/GUID-AFF93BBA-2F68-4C2A-9667-DE3168B3C49C.html) (via search snippet)
- Forerunner 735: GPS periodically switched off, speed/distance estimated from accelerometer; speed,
  distance and track accuracy reduced; calibrate with a few normal-GPS outdoor runs first —
  [Garmin Forerunner 735 manual, Using UltraTrac Mode](https://www8.garmin.com/manuals/webhelp/forerunner735/EN-US/GUID-01F41A53-9B56-433B-846E-C6F5A6D4660F.html);
  [Forerunner 920 manual](https://www8.garmin.com/manuals/webhelp/forerunner920/EN-US/GUID-01F41A53-9B56-433B-846E-C6F5A6D4660F.html) (via search snippets)
- Complaints: "fenix ultratrack accuracy is very bad", energy saved but "result useless" —
  [Garmin forum](https://forums.garmin.com/apps-software/mobile-apps-web/f/garmin-connect-web/64905/fenix-ultratrack-accuracy-is-very-bad)
- Comparable sparse-sampling test (Suunto, not Garmin): at 60 s fixes the track misses meanders and
  switchbacks, and sparse fixes make it harder for the receiver to keep satellites —
  [Andrew Skurka, Ambit3 Peak at 60-second pings](https://andrewskurka.com/suunto-ambit3-peak-gps-watch-accuracy-okay/)
- Expedition: track points recorded hourly by default; interval adjustable; "Record After Sunset"
  option, off by default (no points after sunset); recording less often extends battery —
  [Garmin fenix E manual, Activity Settings](https://www8.garmin.com/manuals-apac/webhelp/fenixe/EN-SG/GUID-812DADD4-0F3D-45D0-891C-5F89D5180498-9518.html)
- Expedition turns off all sensors and accessories, including the smartphone connection —
  [Garmin manuals, Changing the Track Point Recording Interval / Starting an Expedition](https://www8.garmin.com/manuals/webhelp/marqexpedition/EN-US/GUID-E37BF7A7-32FC-4E64-86E8-DE6BB574E880.html) (via search snippet)
- Expedition runtime: fenix 8 AMOLED 47 mm 17 days, 51 mm 31 days; Solar 51 mm 50 days (118 with sun) —
  [Garmin fenix 8 Battery Information](https://www8.garmin.com/manuals/webhelp/GUID-EECCAC99-90D6-4AB1-9A3A-EC433D3365E2/EN-US/GUID-40B16F18-75A1-4B3E-8F1A-AB4919BC9E51.html)
- Apple equivalent: "Fewer GPS and Heart Rate Readings" (watchOS 9.1+, Series 8+/SE 2+/Ultra) for
  outdoor walk/run/hike, active only with Low Power Mode on; turns off workout alerts, splits/segments
  and current pace — [Apple Support 108320](https://support.apple.com/en-us/108320). Reported rates:
  GPS about every 2 min, HR about once per minute (third-party, not Apple) —
  [TechCrunch guide](https://techcrunch.com/2022/09/23/a-guide-to-low-power-mode-on-the-apple-watch) (via search snippet; uncertain)

### Inferences
- For a navigation app UltraTrac-style sampling is dangerous: a 60 s gap at walking speed is ~80 m,
  enough to miss a junction. A sparse mode is acceptable only far from the next maneuver; near a turn
  the rate must go back up (distance-to-next-maneuver driven sampling). Map matching can fill gaps
  better than Garmin's accelerometer fill because we have the route geometry.
- Expedition's "skip nights" and "sensors off" ideas suit a "track only, no navigation" mode, but
  Apple's own "Fewer GPS readings" already covers workouts; avoid duplicating it inside workouts.

### Gaps
- No published UltraTrac interval on fenix 7/8, and no measured distance/route error for UltraTrac or
  Max Battery GPS.

## 4. Map display power savings

### Takeaway
Garmin's documented map-side power levers are few: map drawing speed (faster = less battery), map
detail (more detail = slower redraw), choosing data pages over the map, display timeout/AOD and
brightness. Reviewers confirm the map page itself costs noticeable battery.

### Cited Findings
- "Map Speed": "A faster map drawing speed decreases the battery life"; "Detail": more detail may
  redraw slower; also Auto Zoom, Shaded Relief, Orientation, Map Layers —
  [Garmin eTrex Touch manual, Map Settings](https://www8.garmin.com/manuals/webhelp/GUID-8D90560B-85C8-4152-B6AB-6D738460D100/EN-US/GUID-B1577CA7-6622-4BAA-AB75-DC0ECDEE58D6.html)
  (handheld, not a watch; watch equivalence unconfirmed)
- Per-activity "Map" setting controls display preferences for the map data screen —
  [Garmin fenix E manual](https://www8.garmin.com/manuals-apac/webhelp/fenixe/EN-SG/GUID-812DADD4-0F3D-45D0-891C-5F89D5180498-9518.html)
- Reviewer: staying on ClimbPro data fields instead of the map uses less battery; navigation is not
  included in Garmin's battery claims —
  [DC Rainmaker fenix 8 review](https://www.dcrainmaker.com/2024/08/garmin-fenix-8-in-depth-review.html)
- Enduro 3 GPS-only with the map page estimated 57.22 h vs 120 h claim without navigation —
  [DC Rainmaker Enduro 3 review](https://www.dcrainmaker.com/2024/08/garmin-enduro-3-in-depth-review-vs-fenix8-solar.html/comment-page-1) (search snippet)
- Display tips: shorter timeout, lower brightness, avoid AOD timeout, watch face without per-second
  updates — [Garmin fenix 8 battery tips](https://www8.garmin.com/manuals/webhelp/GUID-EECCAC99-90D6-4AB1-9A3A-EC433D3365E2/EN-US/GUID-7A30002F-B50A-4F1C-84CA-0EADBF4A9759.html)
- Apple Low Power Mode turns off Always On display, gestures, background HR/SpO2, irregular rhythm
  notifications, start-workout reminders, Time in Daylight; reduces complication/background refresh;
  turns Wi-Fi/cellular off when the iPhone is away; prompts at 10%, auto-off at 80% charge —
  [Apple Support 108320](https://support.apple.com/en-us/108320)

### Inferences
- Our policy (compass only with map visible; AOD without the map) already matches Garmin's practice.
  Additional levers: cap map redraw rate (Garmin's "map speed"), lower detail/no relief on the watch,
  and suggest a data screen instead of the map on long straight legs.
- In Apple Low Power Mode, AOD is off, so our AOD screen is unavailable then; the app should not
  fight it.

### Gaps
- No fenix 7/8 manual text describing a watch "map speed/detail" setting or measured map-page drain
  numbers (only in DC Rainmaker chart images).

## 5. Sunset, time and storm warnings; navigation alerts

### Takeaway
Garmin has a system "Til Sunset" alert (fixed lead time before sunset), Sunrise/Sunset data fields,
navigation alerts for Final Distance, Final ETE and Off Course, and a barometric Storm Alert with a
user-set rate. Garmin publishes no default storm threshold; a user reports 4 mbar per 3 h as default
and 2 hPa/3 h as the minimum option. No combined "will I arrive before sunset" warning was found.

### Cited Findings
- Sunset alert: Clock/Time > Alerts > "Til Sunset" (and "Til Sunrise"), status on, set lead time;
  alerts a set number of minutes/hours before actual sunset —
  [Garmin fenix 3 manual, Setting Sunrise and Sunset Alerts](https://www8.garmin.com/manuals/webhelp/fenix3/EN-US/GUID-E3FEFEA4-EDF3-4257-8D38-DF3C15AEEB8F.html);
  [newer layout, Setting Time Alerts](https://www8.garmin.com/manuals/webhelp/GUID-3D8FCD7B-7C56-43A9-8665-5CDE4FFD7DF3/EN-US/GUID-E3FEFEA4-EDF3-4257-8D38-DF3C15AEEB8F.html) (via search snippets)
- Data fields: "Sunset" (time of sunset at GPS position), "Sunrise", combined "Sunrise/Sunset" (next
  event) — [Garmin GPSMAP 66i manual, Data Fields](https://www8.garmin.com/manuals/webhelp/gpsmap66i/EN-US/GUID-37A0AE2A-98CD-4463-ADB9-13749D79B09F.html);
  [Forerunner 70 manual, Data Fields](https://www8.garmin.com/manuals-apac/webhelp/forerunner70/EN-SG/GUID-C28F3B04-5677-4526-86F6-44AE8EBEE729-3518.html) (via search snippets)
- Navigation alerts: Final Distance (distance from destination), Final ETE (time remaining), Off
  Course, Turn Prompts — [Garmin fenix 6 Pro manual, Setting Navigation Alerts](https://www8.garmin.com/manuals/webhelp/fenix66s6xpro/EN-US/GUID-D63C6C77-7AC0-4C5F-AA53-44A8C6B1EB9D.html)
- Activity alerts are event, range or recurring (time, distance, elevation, proximity to a saved
  location, etc.) — [Garmin fenix E manual](https://www8.garmin.com/manuals-apac/webhelp/fenixe/EN-SG/GUID-812DADD4-0F3D-45D0-891C-5F89D5180498-9518.html)
- Storm Alert: Notifications & Alerts > System Alerts > Barometer > Storm Alert; "Rate" = rate of
  barometric pressure change that triggers it; informational, not a primary weather source —
  [Garmin Instinct E manual, Setting a Storm Alert](https://www8.garmin.com/manuals/webhelp/GUID-D3C2D1F9-D2C0-404D-9372-7B2D57459BF8/EN-US/GUID-9F4E6FB5-8E23-4BEE-B106-252C23803D02.html)
- User report (not official): fenix 5 default 4 mbar/3 h missed a real storm; minimum selectable
  ~2 mbar/3 h; one user got alerts after lowering it —
  [Garmin forum, fenix 5 "how to set correctly warning before storm"](https://forums.garmin.com/outdoor-recreation/outdoor-recreation-archive/f/fenix-5-series/129615/how-to-set-correctly-warning-before-storm)
- Apple: no barometric storm alert or sunset alert is described in Apple's Low Power Mode page;
  "Time in Daylight" is a health metric turned off in Low Power Mode —
  [Apple Support 108320](https://support.apple.com/en-us/108320)

### Inferences
- Garmin's sunset alert is clock-based and ignores the route. A route-aware warning ("at current pace
  ETA is 40 min after sunset") is a gap we can fill with ETA from the core plus offline solar
  calculation; no network needed.
- Barometric storm alerts are noisy on a moving hiker because altitude changes pressure; Garmin's
  forum complaints about missed alerts suggest low value. Low priority for us; would need altitude
  compensation (Garmin's barometer mode setting suggests they do this, unverified).

### Gaps
- No official default or allowed values for Storm Alert rate; no Garmin doc of a "Time to Sunset"
  data field on fenix 8 (fields exist on handhelds/Forerunner as "Sunset"). No route-aware daylight
  warning found on Garmin.

## 6. Incident detection, assistance, LiveTrack

### Takeaway
Garmin incident detection runs only in GPS outdoor activities, uses the accelerometer (plus probably
GPS speed), counts down 15 s on current watches (30 s on Edge/older), then texts/emails up to three
contacts with name and location through the phone app (or LTE/inReach on some models). It never
calls emergency services. False alarms (hard stops, sprint finishes) are the main complaint, and
there is no sensitivity setting. Apple Watch already has fall detection (always or workouts-only)
that calls emergency services.

### Cited Findings
- Countdown and cancel: message on watch and phone; contacts informed after 15 s unless cancelled;
  only certain outdoor activities; supplemental, not primary —
  [Garmin manuals, Turning Incident Detection On and Off](https://www8.garmin.com/manuals-apac/webhelp/forerunner970/EN-SG/GUID-813E392C-468B-447D-BB9C-3173C6CA8528-736.html) (via search snippet)
- Edge: Garmin Connect sends name and GPS location by text/email; app doesn't contact emergency
  services; requires GPS on and contacts set up; "primarily designed for road use" —
  [Garmin Edge Explore 820 manual, Incident Detection](https://www8.garmin.com/manuals/webhelp/edgeexplore820/EN-US/GUID-F109FB24-B55D-49D2-B388-D042E7FBA965.html) (via search snippet)
- Mechanism and behavior (reviewer synthesis): accelerometer, "drastic change in movement"; inferred
  spike followed by little movement; possibly GPS speed on Edge (unconfirmed); 15 s on current
  watches vs 30 s on Edge/older; after the countdown the activity is saved and a new one started;
  no sensitivity setting; up to 3 contacts who must accept an invitation; LiveTrack link included on
  Forerunner 970; iPhone needs Garmin Connect running in background; LTE models send directly;
  false positives from sprint finishes and hard stops; no published false-alarm rate —
  [the5krunner, Garmin Incident Detection](https://the5krunner.com/garmin-features/safety/incident-detection/)
- Forum: trigger described as a sudden stop not followed by forward progress; users request sensor
  plausibility checks to avoid false alarms; Edge Explore 2 alerted contacts "without any reason" —
  [Garmin forum, "What triggers incident detection?"](https://forums.garmin.com/sports-fitness/running-multisport/f/forerunner-945/220914/what-triggers-incident-detection/1594401);
  [Instinct 2 feature request](https://forums.garmin.com/outdoor-recreation/outdoor-recreation/f/instinct-2-series/359529/feature-request-incident-detection-sensor-rationality-to-avoid-false-alarms);
  [Edge Explore 2 false alarm](https://forums.garmin.com/apps-software/mobile-apps-web/f/garmin-connect-mobile-ios/348490/garmin-edge-explore-2-sent-emergency)
- Manual assistance: hold a button until vibration; countdown cancellable; needs phone with data and
  contacts set up in Garmin Connect; does not contact emergency services —
  [Garmin fenix 8 manual, Requesting Assistance](https://www8.garmin.com/manuals-apac/webhelp/fenix8series/EN-SG/GUID-13060982-46EF-4D10-923A-2157C54FD7C7-2856.html) (via search snippet)
- LiveTrack over LTE costs a lot of runtime: fenix 8 Pro 47 mm All + Multi-band 30 h -> 12 h with
  LTE LiveTrack — [Garmin fenix 8 Battery Information](https://www8.garmin.com/manuals/webhelp/GUID-EECCAC99-90D6-4AB1-9A3A-EC433D3365E2/EN-US/GUID-40B16F18-75A1-4B3E-8F1A-AB4919BC9E51.html)
- Apple Fall Detection: Settings > SOS > Fall Detection, "Always on" or "Only on during workouts";
  on by default for 55+; workouts-only default for 18-55 on new setups (watchOS 8.1+); after a hard
  fall and ~1 min immobility it taps, sounds an alarm and calls emergency services; can use satellite
  via a nearby iPhone; needs wrist detection; very active users may get false detections —
  [Apple Watch User Guide, Manage Fall Detection](https://support.apple.com/guide/watch/apd34c409704)
  (via search snippet)

### Inferences
- Do not build incident detection in the app on Apple Watch: Apple's fall detection (with emergency
  call, satellite via iPhone) is stronger than Garmin's and on by default during workouts. If our
  navigation runs inside an HKWorkoutSession, the "workouts-only" fall detection mode applies
  (inference: verify that a third-party workout session counts as a workout for this setting).
- Wear OS later: Google/Samsung have their own fall detection on some devices; check before building.
- LiveTrack-style sharing is not offline-compatible and heavy on battery; out of scope for an offline
  maps app, except exporting the planned route for others.

### Gaps
- No Garmin-published thresholds, sensors list or false-positive rate; whether Garmin uses map/route
  context is unknown. Whether Apple's "Only during workouts" includes third-party workout apps was
  not verified.

## 7. What Apple Watch already provides (to avoid duplication)

### Takeaway
watchOS covers low power (system Low Power Mode, workout auto-LPM, Fewer GPS/HR readings), fall
detection with emergency calling, and dual-frequency GPS on Ultra with no user mode. A watch nav app
should add route-aware power and accuracy, route-aware daylight warnings and battery-vs-ETA checks.

### Cited Findings
- Low Power Mode contents, workout behavior, auto prompt at 10%, auto-off at 80% or after 1-3 days;
  Workout app can turn LPM on automatically for workouts — [Apple Support 108320](https://support.apple.com/en-us/108320)
- Ultra 3: up to 42 h normal use, 72 h Low Power Mode —
  [MacRumors, Ultra 3 battery](https://www.macrumors.com/2025/09/10/apple-watch-ultra-3-battery-life-boost/);
  outdoor workout with full GPS/HR up to 14 h, 20 h in Low Power Mode, 35 h with Low Power Mode,
  cellular and Fewer GPS/HR readings — [Apple Watch battery](https://www.apple.com/watch/battery/)
  (figures via search snippet; exact model/footnotes not re-checked)
- Fall detection (always / workouts only) with emergency call —
  [Apple Watch User Guide, Fall Detection](https://support.apple.com/guide/watch/apd34c409704)

### Inferences
- Apple's 14 h full-GPS workout figure vs Garmin's 30-84 h shows battery-vs-ETA warnings ("battery
  will run out ~2 h before arrival at current drain") are more important on Apple Watch than on Garmin.
- The app should read Low Power Mode state and lower its own update rate rather than offering a
  parallel "power saver" toggle.

### Gaps
- Apple's Backtrack and Workout route features were not researched here. Whether Core Location
  exposes the Ultra's L5 use or any accuracy difference by mode was not checked.
