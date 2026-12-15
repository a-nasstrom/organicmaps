# Garmin route-navigation features for watches and bike computers: rules, thresholds, algorithms

Scope note: research done 2026-12-14. Garmin publishes very few algorithm details. The richest primary-ish source is a Garmin-forum community guide "Understanding ClimbPro on the Edge" (V1.8, May 2020, hosted on forums.garmin.com, written by a community expert, not an official Garmin spec). Most navigation thresholds (off-course distance, turn-prompt lead) are only known from user observations in Garmin forums; they are marked "anecdotal".

## 1. ClimbPro: detection rules, categories, settings, descents, flats/dips, what climbs feed into

### Takeaway
A climb is a stretch of the course elevation profile with length >= 500 m, average grade >= 3 %, and score = length_m x grade_% >= a threshold (1,500 / 3,500 default / 8,000). Flats and descents inside a climb do not split it as long as the whole stretch still averages >= 3 %. Beyond display, Garmin uses the climb to drive a "time to top of climb" estimate built from a speed-vs-grade lookup table learned from the rider's current speed and grade; this is the one ClimbPro mechanic that improves system behaviour rather than UI.

### Cited Findings
**Detection rules**
- Three rules, all must hold: (1) at least 500 m long, (2) average grade of 3 % or more, (3) climb score must exceed the selected threshold; Climb Score = length (m) x grade (%) — [Understanding ClimbPro on the Edge V1.8 (May 2020), Garmin forums PDF](https://forums.garmin.com/cfs-file/__key/communityserver-discussions-components-files/402/Understanding-ClimbPro-on-the-Edge-V1.8.pdf)
- Threshold settings ("Climb Detection"): All climbs >= 1,500; Medium-Large >= 3,500 (default, "maps to what the Edge was doing before this control option was added"); Only Large >= 8,000 (= Cat 4 threshold) — [ClimbPro V1.8 PDF](https://forums.garmin.com/cfs-file/__key/communityserver-discussions-components-files/402/Understanding-ClimbPro-on-the-Edge-V1.8.pdf); same three levels on [Garmin ClimbPro technology page](https://www.garmin.com/en-US/garmin-technology/cycling-science/physiological-measurements/climbpro/)
- Worked examples at default 3,500: 700 m @ 3 % = 2,100 -> not a climb; 1.5 km @ 3 % = 4,500 -> climb; 500 m @ 7 % = 3,500 -> climb; 500 m @ 6 % = 3,000 -> not; 450 m @ 15 % -> not (too short); 20 km climb with first 5 km @ 6 % and 15 km @ 1.5 % -> the full 20 km is NOT a climb (avg < 3 %), ClimbPro reports only a shorter sub-climb — [ClimbPro V1.8 PDF](https://forums.garmin.com/cfs-file/__key/communityserver-discussions-components-files/402/Understanding-ClimbPro-on-the-Edge-V1.8.pdf)
- Explicit limitation: "This algorithm does not guarantee that the summit of a climb will be included in a climb if it flattens out near the top" — [ClimbPro V1.8 PDF](https://forums.garmin.com/cfs-file/__key/communityserver-discussions-components-files/402/Understanding-ClimbPro-on-the-Edge-V1.8.pdf)
- Flats/descents inside a climb: "Provided rule #2 is not broken [avg >= 3 %] then ClimbPro will treat it as a single climb." Example: Mount Hamilton (SF Bay Area) has 2 significant descents but overall 4 %, so it is one climb at the 3,500 setting — [ClimbPro V1.8 PDF](https://forums.garmin.com/cfs-file/__key/communityserver-discussions-components-files/402/Understanding-ClimbPro-on-the-Edge-V1.8.pdf)
- A short flat/downhill inside a climb may be merged into one climb at "only large climbs" but split into two at "all climbs" (third-party observation, no rule published) — [the5krunner ClimbPro](https://the5krunner.com/garmin-features/navigation/climbpro/)
- Conflict on rule combination: the Edge 540 manual says a climb needs 500 m and 3 % "or a climb score of 1,500" — [Edge 540 manual, Climb Categories](https://www8.garmin.com/manuals-apac/webhelp/edge540/EN-SG/GUID-A8C70AB7-0F46-4FF4-97CF-E3862CE8909A-89.html); the community guide and Garmin support say all three are required — [ClimbPro V1.8 PDF](https://forums.garmin.com/cfs-file/__key/communityserver-discussions-components-files/402/Understanding-ClimbPro-on-the-Edge-V1.8.pdf), [Garmin support FAQ (via search snippet; page 403 to fetch)](https://support.garmin.com/en-US/?faq=KKRLD2Fo6MAlCXOzUZb1e9)
- Watches, running/trail/hiking: appear to use a fixed 3,500 threshold with no user adjustment; Climb Detection setting applies to cycling only (unconfirmed by Garmin) — [the5krunner ClimbPro](https://the5krunner.com/garmin-features/navigation/climbpro/); also only unofficially in [Garminrumors wiki](https://wiki.garminrumors.com/ClimbPro)

**Categories (score of the whole climb)**
- 2020 community guide: Cat 4 > 8,000; Cat 3 > 16,000; Cat 2 > 32,000; Cat 1 > 48,000; HC > 64,000 — [ClimbPro V1.8 PDF](https://forums.garmin.com/cfs-file/__key/communityserver-discussions-components-files/402/Understanding-ClimbPro-on-the-Edge-V1.8.pdf); same table in [the5krunner](https://the5krunner.com/garmin-features/navigation/climbpro/)
- Newer official Edge 540 manual: Cat 4 > 8,000; Cat 3 > 16,000; Cat 2 > 32,000; Cat 1 > 64,000; HC > 80,000; uncategorized > 1,500 — [Edge 540 manual](https://www8.garmin.com/manuals-apac/webhelp/edge540/EN-SG/GUID-A8C70AB7-0F46-4FF4-97CF-E3862CE8909A-89.html). Conflict: Cat 1/HC thresholds apparently raised in later firmware (or differ by device).
- Categories are "objective", each hill in isolation, unlike race organisers who account for prior climbing — [ClimbPro V1.8 PDF](https://forums.garmin.com/cfs-file/__key/communityserver-discussions-components-files/402/Understanding-ClimbPro-on-the-Edge-V1.8.pdf)
- Grade colour zones on the per-climb page: <0 % and 0-3 % green, 3-6 % yellow/gold, 6-9 % orange, 9-12 % red, >12 % dark red — [ClimbPro V1.8 PDF](https://forums.garmin.com/cfs-file/__key/communityserver-discussions-components-files/402/Understanding-ClimbPro-on-the-Edge-V1.8.pdf)

**In-ride behaviour and data**
- Per climb it reports: number of climbs, distance to next climb, length, elevation gain left, average grade of the remainder, and (since March 2020) estimated time left to the top — [ClimbPro V1.8 PDF](https://forums.garmin.com/cfs-file/__key/communityserver-discussions-components-files/402/Understanding-ClimbPro-on-the-Edge-V1.8.pdf)
- Works when following a course, on round-trip routing, and on navigation to a destination (i.e. also on device-computed routes) — [ClimbPro V1.8 PDF](https://forums.garmin.com/cfs-file/__key/communityserver-discussions-components-files/402/Understanding-ClimbPro-on-the-Edge-V1.8.pdf)
- Near a climb the device auto-switches to the ClimbPro page with an overview, says "Go!" at the start point, zooms the profile while climbing; ClimbPro takes precedence over a running segment page (segment keeps being timed) — [ClimbPro V1.8 PDF](https://forums.garmin.com/cfs-file/__key/communityserver-discussions-components-files/402/Understanding-ClimbPro-on-the-Edge-V1.8.pdf)
- Complaint (2026 reader comments): automatic page switching can be disabled, but "approaching climb" and "climb complete" banners cannot be turned off — [DC Rainmaker, Oct 30 2026, comments](https://www.dcrainmaker.com/2026/10/garmin-edge-1060-features-to-older-computers.html)

**ETA to top of climb (the non-UI part)**
- "The estimation uses a speed/grade lookup table. It takes your current grade and speed and uses that information to predict what your speed will be for the other grades found on the climb." While on a climb, the Edge takes over the Time to Destination and ETA at Destination fields and fills them with time to the top / time of day at the top — [ClimbPro V1.8 PDF](https://forums.garmin.com/cfs-file/__key/communityserver-discussions-components-files/402/Understanding-ClimbPro-on-the-Edge-V1.8.pdf)
- User commentary on that release (build 5.50): estimated time to the top was added; some found the average grade left more useful — [Garmin forum thread on ClimbPro build 5.50](https://forums.garmin.com/sports-fitness/cycling/f/edge-530/168009/understanding-climbpro-on-the-edge---updated-for-build-5-50/1146869)

**Descents, free-ride, history**
- 16 Aug 2018 launch on Fenix 5 Plus (trail run/hike); 24 Apr 2019 Edge 530/830; Feb 2021 "ClimbPro 2.0" (Enduro, then Fenix 6/MARQ/FR945/745) added descents for non-cycling activities and pre-climb alerts; descents generally not shown for cycling; mid-2022 free-ride (no course) on Edge 1040 beta; Apr 2023 Edge 540/840 ship with free-ride and Climb Explore; later Edge 1050/MTB — [the5krunner ClimbPro](https://the5krunner.com/garmin-features/navigation/climbpro/)
- No published descent thresholds (length/grade) were found for running/MTB — [the5krunner ClimbPro](https://the5krunner.com/garmin-features/navigation/climbpro/)
- Free-ride on Edge uses an onboard "climb map" layer (pre-installed on 540/840/1050/MTB, 1040 needs Garmin Express); watches have no free-ride (ClimbPro only "When Navigating") — [the5krunner ClimbPro](https://the5krunner.com/garmin-features/navigation/climbpro/)
- As of 2022 Edge 1040 review, ClimbPro "still requires a course be loaded" — [DC Rainmaker Edge 1040 review](https://www.dcrainmaker.com/2022/06/garmin-solar-review.html)

**Known complaints / edge cases**
- Free-ride position can run 100-200 m ahead (mostly Edge 1040), so remaining distance counts down too fast and "climb complete" fires before the summit; partly fixed in firmware — [the5krunner ClimbPro](https://the5krunner.com/garmin-features/navigation/climbpro/)
- Courses with stripped/smoothed elevation (some Strava exports) show flat profiles or no climbs; recalculated course segments may lose elevation detail; altimeter noise in GPX tracks carries into course data; DEM typically 5-15 m vertical error, worse in steep/wooded terrain — [the5krunner ClimbPro](https://the5krunner.com/garmin-features/navigation/climbpro/)
- As of March 2020 Garmin Connect replaced recorded (barometric) elevation with DEM when building a course from an activity; the guide recommends building courses on-device from the FIT file to keep barometric elevation — [ClimbPro V1.8 PDF](https://forums.garmin.com/cfs-file/__key/communityserver-discussions-components-files/402/Understanding-ClimbPro-on-the-Edge-V1.8.pdf)
- Post-activity, climb splits feed Hill Score on supported watches (third-party claim) — [the5krunner ClimbPro](https://the5krunner.com/garmin-features/navigation/climbpro/)

### Inferences
- The detection rule is a simple whole-stretch average test, which is why it merges dips but drops flat summits and long "false flat" climbs. An OM core that already colours the chart by grade gains nothing from re-implementing this for display; the transferable piece is the speed-vs-grade lookup for time estimates (see section 5).
- The fact that Garmin had to fall back to DEM, and users complain about smoothed/noisy course elevation, argues for OM computing grades from its own terrain (.twm) data with smoothing rather than trusting imported GPX elevation.

### Gaps
- No official descent-detection thresholds (running/MTB) found.
- No published algorithm for choosing climb start/end points (e.g. maximal-segment search vs. greedy growth); only the rules above.
- Whether the speed/grade table is per-ride or persisted across rides is not documented.

## 2. Up Ahead: what it lists, how points are chosen, distance/ETA

### Takeaway
Up Ahead lists course points (waypoints embedded in a course: water, aid stations, custom icons) in route order with along-route distance; since 2026 the Edge 1060 also lists map POIs along the route filtered to two user-chosen categories. Garmin confirmed (2022) that the ETA uses only the rider's average speed so far on the activity, ignoring grade, which is a known accuracy complaint.

### Cited Findings
- Up Ahead shows the next waypoints ("course points") with name, icon and distance; points are added as course points when creating/editing the course in Garmin Connect (water stops, aid stations, POIs) — [DC Rainmaker Fenix 7 review](https://www.dcrainmaker.com/2022/01/garmin-fenix7-review.html/comment-page-2); [Garmin support: Using the Up Ahead Feature (via search snippet; page 403)](https://support.garmin.com/en-CA/?faq=lQMibRoY2I5Y4pP8EXgxv7)
- Only shown when a course is being followed; toggled under Settings > Navigation > Data Screens (user report) — [Garmin forum, Fenix 7](https://forums.garmin.com/outdoor-recreation/outdoor-recreation/f/fenix-7-series/283402/the-up-ahead-feature-is-great-but-it-has-a-big-problem/1374704)
- ETA on Edge 1040 (2022): Garmin told DC Rainmaker it "currently uses your average speed to date (on that activity)", not course grade or Power Guide; example: a 22-minute ETA to a 9 km, 9 % climb — [DC Rainmaker Edge 1040 review](https://www.dcrainmaker.com/2022/06/garmin-solar-review.html)
- Newer Fenix 8 firmware added cutoff times to course points and shows Elapsed Time / ETA / Rest / Cutoff per course point from Up Ahead (user report) — [Garmin forum, Fenix 8](https://forums.garmin.com/outdoor-recreation/outdoor-recreation/f/fenix-8-series/433070/helping-visualise-up-ahead-course-points-in-a-route)
- Edge 1060 (2026): "Up Ahead POI" shows upcoming POIs on the planned route filtered to two chosen categories (e.g. cafes, toilets); separate page shows nearest POIs without a route; also course hazard/road-closure preview when a course is loaded — [DC Rainmaker, Oct 30 2026](https://www.dcrainmaker.com/2026/10/garmin-edge-1060-features-to-older-computers.html)
- Complaints: wirelessly uploaded courses showed 0 distance to all course points except the end, or double distances; Strava segment markers trigger alerts but don't appear in Up Ahead — [Garmin forum, Fenix 7](https://forums.garmin.com/outdoor-recreation/outdoor-recreation/f/fenix-7-series/283402/the-up-ahead-feature-is-great-but-it-has-a-big-problem/1401336)
- Fenix 9 (2026) reportedly lacks the Edge 850-style course-point screen with per-point times; turning off turn notifications in Garmin Connect makes the "Distance to Next" field show only course-point distances — [Garmin forum, Fenix 9](https://forums.garmin.com/outdoor-recreation/outdoor-recreation/f/fenix-9-series/444357/missing-crs-pt-dist-data-field-and-special-course-points-screen)
- Up Ahead can be used to change the active point when navigating direct-path courses — [Garmin manual, Routing Settings](https://www8.garmin.com/manuals/webhelp/GUID-8D90560B-85C8-4152-B6AB-6D738460D100/EN-US/GUID-922C19D8-F755-4A8A-9220-BDE56E760292.html)

### Inferences
- Distance bugs (0 / doubled) suggest course points are projected onto the course polyline by index or nearest point, which breaks on self-overlapping or re-sampled courses. A robust core should project each point onto the route by along-route monotonic matching (handle out-and-back where the same location is passed twice).
- OM's places-ahead list with climbing per item already exceeds Garmin's 2022 behaviour; the opportunity is a grade-aware ETA per item rather than average speed.

### Gaps
- No documented rule for how far off the route a POI may be to count as "on route" for Edge 1060 Up Ahead POI.

## 3. Course navigation: off-course alerts, recalculation, back on course, turn timing, TracBack vs Back to Start

### Takeaway
Garmin separates (a) off-course warning, a pure distance-from-track test, from (b) recalculation, which on Edge offers options and then auto-reroutes, and on watches depends on per-course "Follow Course" (no reroute) vs "Use Map" (reroute). No official thresholds are published; users observe ~50 m off-course trigger and slow "course found" re-acquisition. Turn prompts fire around 0.1 mi (~160 m) on Edge, possibly speed-based on watches, not user-configurable.

### Cited Findings
**Off course and back on course**
- "The off course warning is determined by the distance from the track"; routing options don't affect it (user, not staff) — [Garmin forum, Edge 530](https://forums.garmin.com/sports-fitness/cycling/f/edge-530/238911/navigation-deviate-slightly-off-course-takes-ages-to-acknowledge-when-course-found)
- Observed: off-course warning at "about 50m or so"; "on course/course found" took ~500 m or more and several minutes on Edge 530, vs ~10-20 m on the older Edge 520 (anecdotal) — [same thread](https://forums.garmin.com/sports-fitness/cycling/f/edge-530/238911/navigation-deviate-slightly-off-course-takes-ages-to-acknowledge-when-course-found)
- Fenix 8 users: watch generally flags off-course within roughly 50 m and often doesn't reroute; behaviour may depend on course setting and density of shaping points (anecdotal) — [Garmin forum, Fenix 8 navigation alerts](https://forums.garmin.com/outdoor-recreation/outdoor-recreation/f/fenix-8-series/387071/navigation-alerts-turn-by-turn-off-track)
- Off-course alert is set under Navigation > Alerts > Off Course; Turn Prompts enables turn-by-turn prompts — [Fenix 7 manual, Setting Navigation Alerts](https://www8.garmin.com/manuals-apac/webhelp/fenix7series/EN-SG/GUID-87D357AB-F413-4B66-80F9-18BECD607060-7700.html)
- Bug history: with Turn Guidance OFF and Off Course Warnings ON, no off-course warning appeared on Edge 1040 (reported fixed in 19.08 beta) — [Garmin forum, Edge 1040](https://forums.garmin.com/sports-fitness/cycling/f/edge-1040-series/345716/fixed-in-19-08-beta-no-off-course-warning-if-turn-guidance-is-off); Fenix 8 / Enduro 3 update 11.89 (2024) fixed turn prompts not alerting during navigation — [Notebookcheck](https://www.notebookcheck.com/Garmin-Fenix-8-Fenix-E-und-Enduro-3-erhalten-Update-11-89-mit-11-neuen-Features-und-vielen-Verbesserungen.900252.0.html)

**Recalculation**
- Watches: course setting "Follow Course" navigates exactly as drawn without recalculation; "Use Map" uses routable maps and recalculates if you stray. A firmware 21.25 user reported Use Map still only gave an off-course warning — [Garmin forum, Fenix 8 dynamic routing](https://forums.garmin.com/outdoor-recreation/outdoor-recreation/f/fenix-8-series/431800/dynamic-routing-did-not-work---recalculate-the-route-if-you-stray-from-the-course)
- Edge 1040: leaving a course brings up options to get back on it; if ignored it reroutes automatically; for destinations set on device it reroutes silently. Recalculating a 55 km course took 1 min 58 s on Edge 1030 Plus vs near-instant on 1040 — [DC Rainmaker Edge 1040 review](https://www.dcrainmaker.com/2022/06/garmin-solar-review.html)
- Older Edge behaviour (pre-1030 Plus): recalculation routed to the course end rather than back to the original line; users advised turning recalculation off and rejoining manually — [Garmin forum, Edge 820](https://forums.garmin.com/sports-fitness/sports-fitness/f/edge-820/119763/edge-820---is-it-suppose-to-re-calculate-your-course-when-you-go-off/879832); 1030 Plus "can route you back to planned route" — [Garmin forum, Edge 530 navigation advice](https://forums.garmin.com/sports-fitness/cycling/f/edge-530/247137/navigation-advice)
- Complaints: rerouting happens with recalculation set Off; only disabling off-course warnings stopped it — [Edge 530 thread](https://forums.garmin.com/sports-fitness/cycling/f/edge-530/213830/route-recalculation-activated-even-if-it-set-disabled), [Edge 1030 thread](https://forums.garmin.com/sports-fitness/sports-fitness/f/edge-1030/142472/switching-route-recalculation-to-off-does-not-work/834985); riders who deliberately leave the course want to silence prompts — [Edge 830 thread](https://forums.garmin.com/sports-fitness/cycling/f/edge-830/296197/how-do-i-turn-off-course-recalculation-prompts-when-i-purposely-go-off-of-a-course)

**Turn guidance timing**
- No documented lead distance. Users report ~0.1 mi default on Edge ("too close to the turn, especially if riding with a group"), 150 m on MTB, earlier prompts with Automobile routing; Forerunner heads-up seems speed-dependent (time-based) and sometimes lags; not user-configurable — [Edge 1030 thread](https://forums.garmin.com/sports-fitness/sports-fitness/f/edge-1030/259760/turn-notification-distance), [FR955 thread](https://forums.garmin.com/sports-fitness/running-multisport/f/forerunner-955-series/299920/configure-distance-before-turn-alert), [Edge Explore 2 thread "upcoming turn notification is too late"](https://forums.garmin.com/sports-fitness/cycling/f/edge-explore-2/408859/upcoming-turn-notification-is-too-late), [Edge 840 thread](https://forums.garmin.com/sports-fitness/cycling/f/edge-840-series/398901/turn-by-turn-directions-distance-setting)
- Workaround users use: turn off turn-by-turn and rely on course points as alerts — [Edge 1030 thread](https://forums.garmin.com/sports-fitness/sports-fitness/f/edge-1030/259760/turn-notification-distance)

**TracBack vs Back to Start**
- TracBack returns "along the path you traveled" (recorded track reversed); "Route" uses maps for turn-by-turn, and without maps or with direct routing it goes in a straight line — [Garmin manual, Navigating to Your Starting Point](https://www8.garmin.com/manuals/webhelp/fenix66s6xpro/EN-GB/GUID-CF774818-0C30-4992-962C-DDA9EA00E8C6.html); handhelds offer "Straight Line" explicitly — [Garmin manual, Navigating Back to Start](https://www8.garmin.com/manuals/webhelp/GUID-76DD39C5-047F-4599-892F-60C9207A6637/EN-US/GUID-E3465F64-7899-475A-BBA3-E14FB32F04CB.html)
- TracBack repeats every detour and the outbound GPS error; straight line ignores rivers/cliffs/private land and shows bearing distance, not travel distance; Off Course alerts also apply during TracBack; not available for saved activities or activities without GPS — [the5krunner Back to Start](https://the5krunner.com/garmin-features/navigation/back-to-start/)

### Inferences
- The off-course/on-course asymmetry users complain about (50 m to leave vs ~500 m to re-acquire on 530) points to hysteresis plus heavy debouncing; the complaint is that re-acquisition is too slow, so a core design should re-acquire quickly once heading and position match the route, while keeping a stricter leave threshold.
- Reroute offering a choice (back to course vs. continue to end) and auto-reroute after a timeout is the 2022+ Edge behaviour; the most common complaint is rerouting when the user deliberately deviates, so an explicit "I know, stop nagging" mode matters.
- Fixed 0.1 mi turn lead is widely judged too late for cycling; a speed-scaled lead (time-based) is the better-received model.

### Gaps
- No official off-course or "course found" distance, nor dwell-time rules, are published.
- "Navigation Prompts" setting details for Fenix 8 / Edge 1050 menus not confirmed from a current manual page.

## 4. Round-trip routing and Trendline popularity routing

### Takeaway
User inputs distance, activity type and heading; the device proposes up to three loops, biased by Trendline popularity (Garmin Connect activity heatmap baked into the device maps per activity type), and after 40 % of the target distance reminds the user to turn back. No distance tolerance or scoring is published.

### Cited Findings
- Round-trip: watch suggests up to three unique routes returning to start; past 40 % of the target distance the watch reminds you when to turn around; on select products guidance adapts if you leave the route — [Garmin Round-trip Routing page (via search snippet; page body not fetchable)](https://www.garmin.com/en-US/garmin-technology/maps-for-smartwatches/round-trip/)
- Steps: Navigate > Round-Trip Course > activity type > Distance > heading direction > cycle through routes > Start — [Garmin support: Trendline with a watch (via search snippet)](https://support.garmin.com/en-HK/?faq=iSzrZ43wZ17dtbY2RUN156)
- Trendline uses how often the Garmin Connect community took a path ("billions of miles"); applies automatically on round-trip courses, only for regular bike and run activities; uploaded data improves routing in later map updates — [Garmin Trendline page](https://www.garmin.com/en-US/garmin-technology/maps-for-smartwatches/trendline/), [GPSrChive summary](https://www.gpsrchive.com/Shared/Popularity%20Routing/Garmin%20Trendline%20Popularity%20Routing.html)
- Edge 1040: popularity data built into the maps, switches type automatically by activity (road vs MTB); no live heatmap display — [DC Rainmaker Edge 1040 review](https://www.dcrainmaker.com/2022/06/garmin-solar-review.html)
- Edge 1060 (2026) "Route Options" screen shows a mini elevation profile with estimated time, total ascent and distance per option; "FreeFlow Routing" prefers fewer stop-and-go sections (traffic lights) — [DC Rainmaker, Oct 30 2026](https://www.dcrainmaker.com/2026/10/garmin-edge-1060-features-to-older-computers.html)

### Inferences
- The 40 % turn-around reminder is a cheap safety net for loops that cannot close well; OM's loop generator could use a similar check against the actual progress, especially after reroutes lengthen the loop.

### Gaps
- No published distance tolerance, loop-shape scoring, or how heading constrains candidates.

## 5. ETA / time to destination on courses

### Takeaway
Officially undocumented. Evidence: Up Ahead ETA uses average speed so far (Garmin statement to DC Rainmaker, 2022); ClimbPro time-to-top uses a speed/grade lookup table seeded from current speed and grade (2020); course-level Time to Destination has been widely broken since Edge firmware 8.00 with no explanation. PacePro (running) builds grade-adjusted split targets, but users say uphill is underestimated by up to ~30 %.

### Cited Findings
- Edge 1040 manual defines ETA at Destination only as estimated time of day at the final destination (adjusted to destination local time) — [Edge 1040 manual, Data Fields](https://www8.garmin.com/manuals/webhelp/GUID-0083D0A0-EA6E-41F0-8207-3F1498875E61/EN-US/GUID-53FC7978-187F-4E53-AA33-04853F86B05F.html)
- Up Ahead ETA = average speed to date, ignores grade — [DC Rainmaker Edge 1040 review](https://www.dcrainmaker.com/2022/06/garmin-solar-review.html)
- ClimbPro ETA to top = speed/grade lookup table from current speed and grade — [ClimbPro V1.8 PDF](https://forums.garmin.com/cfs-file/__key/communityserver-discussions-components-files/402/Understanding-ClimbPro-on-the-Edge-V1.8.pdf)
- Edge 830 since v8.00: ETA consistent with ~11-15 km/h while riding 25-28 km/h (course built at 25 km/h); "With version 7.10 this definitely still worked"; others saw 30 min for the last mile; no Garmin reply; thread locked — [Garmin forum, Edge 830 ETA](https://forums.garmin.com/sports-fitness/cycling/f/edge-830/267350/eta-and-time-to-destination-calculation-is-completely-wrong-since-version-8-00)
- Users disagree whether course pace set in Garmin Connect or ride moving average drives the estimate — [Edge 530 thread](https://forums.garmin.com/sports-fitness/cycling/f/edge-530/308237/time-calculations-on-530-inaccurate), [Edge 840 thread](https://forums.garmin.com/sports-fitness/cycling/f/edge-840-series/336055/eta---recommendation-for-datafields); Fenix 6 user suspects elevation is not factored in — [Fenix 6 thread](https://forums.garmin.com/outdoor-recreation/outdoor-recreation/f/fenix-6-series/262898/course-ete-eta---what-s-it-based-on); complaints continue on v9.75 — [Edge 830 v9.75 thread](https://forums.garmin.com/sports-fitness/cycling/f/edge-830/370120/eta-to-dest-wildly-inaccurate-in-v9-75)
- A Connect IQ ETA field computes time as 75 % average speed + 25 % current speed (third-party design, cited in forum) — [Edge 830 thread](https://forums.garmin.com/sports-fitness/cycling/f/edge-830/434230/eta-to-dest-this-is-simple-math-why-is-it-wrong/2024969)
- Segment ETA / virtual partner use only the mean speed of the segment, "useless on irregular climb profiles" (user) — [ClimbPro forum thread](https://forums.garmin.com/sports-fitness/cycling/f/edge-530/168009/understanding-climbpro-on-the-edge---updated-for-build-4-19/1039414)
- PacePro: pace band per split from course elevation, uphill-effort slider and positive/negative-split slider; splits can follow elevation changes; Garmin does not publish its gradient cost curve — [the5krunner PacePro](https://the5krunner.com/garmin-features/performance/pacepro/), [DC Rainmaker PacePro rollout](https://dcrainmaker.com/2019/11/garmin-rollout-pacepro.html), [Garmin PacePro manual](https://www8.garmin.com/manuals/webhelp/GUID-2492EDA1-1182-400B-8F43-D8B3211E4F3C/EN-US/GUID-27B26831-3708-46EA-BF15-18039D28EC3A.html)
- PacePro complaints: uphill "severely" underestimated, ~30 % faster than reality even at minimum effort; unusable for mountain races — [FR965 thread](https://forums.garmin.com/sports-fitness/running-multisport/f/forerunner-965/335446/pacepro-how-broken-is-pace-pro-with-elevation-e-g-trailrunning), [FR955 thread](https://forums.garmin.com/sports-fitness/running-multisport/f/forerunner-955-series/297097/pacing-for-trail-mountain-pacepro-unusable-virtualpacer-keeps-resetting)
- Power Guide (Edge) splits a course into segments (min 200 m) and sets power targets from terrain, weight, bike, FTP, 10-level difficulty slider — [DC Rainmaker Edge 1040 review](https://www.dcrainmaker.com/2022/06/garmin-solar-review.html)

### Inferences
- Garmin's ETA is its weakest navigation area by user consensus. The best idea in its own stack is the ClimbPro per-grade speed table calibrated from the user's live speed; generalising it to the whole remaining route (bins of grade -> observed speed, blended with a prior such as Tobler/Naismith or the OM routing speed model, and with a bias towards average-speed-so-far after hours) would beat Garmin's average-speed ETA, especially on hiking routes with big climbs.
- Guard rails implied by complaints: never let stopped time (0 km/h) drive ETA (the "0.15 km/h" bug), and smooth transitions after reroutes.

### Gaps
- No official Garmin description of course ETA; no change log explaining the 8.00 regression.

## 6. Patents / white papers

### Takeaway
No Garmin patent or white paper describing ClimbPro, course ETA or off-course detection was found in this pass.

### Cited Findings
- Searches returned only manuals and forum posts for climb detection/ETA — [Garmin forum ClimbPro thread](https://forums.garmin.com/sports-fitness/cycling/f/edge-530/168009/understanding-climbpro-on-the-edge---updated-for-build-5-50/1146869)
- Older navigation patents surfaced but were not verified for relevance/assignee: "Portable navigation system and device with audible turn instructions" — [Justia 7409288](https://patents.justia.com/patent/7409288); "PDA with improved route calculation capabilities" — [Google Patents US6947838](https://patents.google.com/patent/US6947838)

### Inferences
- The closest thing to an algorithm description is the community ClimbPro guide; Garmin treats the rest as product behaviour.

### Gaps
- A direct Google Patents query by assignee (Garmin Switzerland GmbH / Garmin Ltd) with CPC G01C21/20, G01C22 and terms "climb", "grade", "off-course" was not completed within this research budget.
