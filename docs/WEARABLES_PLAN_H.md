# Wearables: stage H, a new look for the outing

The owner's brief of 2026-12-22, written down so nothing of it is lost. It is the next stage after the fixes of the
full run are merged into `wearables` (the owner's order: H, then the way between GPS fixes (I), then the rest).
It is not yet a plan by waves and lanes: that is written before any coder starts, as for section C
([WEARABLES_PLAN_C.md](WEARABLES_PLAN_C.md)), from this brief and the study
[wearables_research/neon_side.md](wearables_research/neon_side.md) with its screenshots
(`wearables_research/screens/popka_neon_blue.png`, `popka_roadster.png`, `popka_side.png`).

The aim: restyle the screens of an outing so that they look good and read at a glance. The app is for walking and
cycling off the roads; what a car navigator shows is mostly noise here.

## 1. The side panel instead of the banner

- **No large turn banner, no street names.** On forest paths and tracks the name of the way to turn into means
  nothing and takes too much of the screen. A turn is a symbol with a colour. The voice prompts stay.
- **What lies ahead** (drinking water and the like) stays as small icons, as now, not as a banner.
- **A panel on the left** holds what the banner and the bars show today, in a minimal form: the next turn's symbol
  and distance, and the few numbers of the outing. The position is shifted into the map on the right (the "Side"
  layout of the study). Since the panel is roomier than the banner it may hold a little more, but it must stay
  light: easy to take in, useful and informative, never crowded.
- **Progress along the route:** on round watches it is the arc at the bottom today. With the panel it could be a
  straight line that fills, at the panel's edge or on the right. To be designed.
- **The menu button:** with the panel there is no obvious place for it. The whole side panel may serve as the
  button (a tap on it opens the menu), or a zone of it. To be designed.

## 2. The workout's controls as small cards

Today a tap on the outing's bar opens a large Pause, then all the metrics, and Stop is far below: stopping takes
too many moves.

- Small square or rectangular cards, like the metric tiles (time, distance, arrival, speed): **Pause**, **Stop**,
  and more beside them, all reachable at once.
- **Add a mark:** one press drops a small marker (a pin or a dot) at the current position: "I was here", or
  "something happened here". Also assignable to a hardware button as a quick action.
- **Back to the start:** among the same cards. On a free outing it builds or reuses the way back; when marks were
  dropped, it can lead back to the last one.
- The point of it all: quick dealings with the app while moving — a mark, a pause, the way back — in one or two
  presses.

## 3. The map while guided

- **Looking at the map or planning a route:** from above, the dot with its small arrow, as now: best for reading
  the map.
- **Once an outing runs** (a free recording or a route): the view changes as in Google Maps — closer, and tilted
  if the renderer can do it.
- **A simpler map while guided:** not every mark the map draws, only what the way needs: the route, the path or
  street being followed, and the key places along it. This also saves rendering. For hiking the touristic features
  may stay, but better as key points along the route than as the map's full clutter. To be thought through.
- Look in the references at how they draw the terrain, the titles and the navigation along streets.

## 4. Two views to try: Neon Blue and Roadster

- Offered in **Appearance** beside Light and Dark, as a test: the blue view and the red view of the screenshots.
- Later they may become the defaults: for instance red for the dark theme at night, blue for guiding by day, and
  another look for browsing the map. To be decided after trying them.
- From the study and stage H of [WEARABLES_PLAN.md](WEARABLES_PLAN.md): Neon Blue with the side panel, a green
  route over blue streets, the current way's name under the rider when known; Roadster with a dark map, red
  streets, a pale route with a red outline, the rider centred and facing up, no permanent panel. Switching views
  must keep guidance, progress and the recording. Round Wear OS watches first, then the Apple Watch.

## 5. A wheel for numbers

On the Apple Watch the round trip's length is set with − and + buttons. The Hevy app sets a weight with a native
control: the value changes by a swipe or scroll up and down. Use the platform's control of that kind where a number
is chosen (the round trip's length and the like), on watchOS and on Wear OS if it has one.

## 6. Walking and cycling look different

The panel and the pages differ by kind. A ride shows what a bicycle computer shows (speed, average speed, distance,
climb, time); cadence is not available now and may come later. A walk keeps its own set.

## Decided by the owner (2026-12-22)

1. **One layout.** The side panel replaces today's look (the turn banner and the bottom bar) everywhere, on both
   platforms; no setting to choose between the old and the new.
2. **What the panel holds:** surely the turn with its distance, and the heart rate. For the rest: look at the
   metrics on the owner's blue and red screenshots, then think which matter most to a hiker and, separately, to a
   rider. About two or three main metrics plus the turn's indicator and something like the climb. Try several
   variants and show which reads best; do not ask for a fixed list.
3. **Progress along the route:** a straight line at the panel's edge, the same on round and rectangular watches.
4. **The menu:** a tap on the panel opens it; no separate menu button.
5. **Back to the start:** by default along the walked track, backwards. A setting in the navigation settings:
   back along the track, by the shortest route, or ask each time. Marks the user drops during the outing (a camp,
   "I was here") are different from the route's own points: a dropped mark is a small pin where the way changed,
   and the way back goes by them — "back" can mean back to the last mark (the camp) rather than to the start. Keep
   it simple to use: one press, then at most one choice.
6. **The simplified map while guided:** everything a hiker reads stays — the terrain and contour lines when the
   map has them on, water, shelters and toilets, the paths and their forks, the names of places and peaks, the
   trails' layers when they are on. What goes: the ordinary names of objects and the names of streets other than
   the one being followed (perhaps the nearest too; on paths there is usually only the trail's name). Draw what
   stays as on the screenshots: few things, each clearly.
   The badges of water, shelters and toilets: while the user is on the route only the next three along it; off the
   route (farther than 60 m), or without one, all of them, each found by a tap. The place the user selected stays.
7. **Always On / the wrist down:** nothing of this stage. Show only what the system itself provides there; the
   map is not shown. The Always On and the Smart Stack screens are a later task of their own (step 13).
8. **The tilt:** research first. The verifier finds out from the renderer's code whether a tilted map is possible
   and what it costs in frames and battery; the owner decides on the numbers. The closer zoom and the position
   shifted down are built either way.

## Still open before the plan is written

1. The panel's width on a round screen against a rectangular one, and its content on the smallest watch (from the
   variants of point 2).
2. Which cards the controls hold and in which order.
3. How the two views map to Light, Dark and the kinds of outing, after trying them.
4. The tilt (point 8).

The rules that hold for it as for everything: the same behaviour on both watches from one description, the
decisions about what shows in the core, labels that run rather than wrap, and a check on the smallest and the
largest watch of each platform.
