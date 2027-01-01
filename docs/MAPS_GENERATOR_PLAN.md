# Own maps: generator and hosting

A task apart from the watches (the owner, 2026-12-28): to build the maps from OpenStreetMap and keep them himself.
**Started: Slovenia is built with trails, heights and terrain; the hosting is put off.** The watches' plan does not depend on it.

How to build, step by step: [OWN_MAPS_BUILD.md](OWN_MAPS_BUILD.md) (Russian).

What is open, what is missing, the licenses, everything found and all references:
[wearables_research/own_maps.md](wearables_research/own_maps.md) (Russian). The terrain packer found in the history:
[wearables_research/own_maps_refs](wearables_research/own_maps_refs/README.md). Where heights and trails come from
and how to serve the files (Drive or object storage behind a small server):
[wearables_research/own_maps_data.md](wearables_research/own_maps_data.md) (Russian).

| Step | What | Done when |
|---|---|---|
| G1 | A copy of the ready maps, terrain and catalogs of one version, with the sources of that version; own server in the same layout | An app with its servers changed downloads a map and its terrain from it |
| G2 | A trial build of one small country by `maps_generator` from an OSM extract | It opens, searches and routes; time, memory and the sections compared with the ready map are written down |
| G3 | The trails written by the generator: `relations`, `rel_offs`, `rel_osmids`, the relations' bit of a feature | The trails of that country are the same as in the ready map; unit tests |
| G4 | The terrain: heights to a mesh, the packer brought to format 3 | A block of ours is read by the app; heights differ from the ready one by no more than its error |
| G4a | The depths of the sea in the terrain, as the ready blocks have them (the owner, 2026-12-29: to be added; not started) | Depth lines and the shading of the bottom by the coast of Slovenia are like the ready ones; roads, bridges and ferries keep their heights |
| G5 | Regular builds of the chosen countries, an update without breaking the kept versions | Two updates in a row pass on their own |
| G6 | New maps reach the apps without an update of the app (the owner, 2027-01-01: for the future, together with the hosting) | See below; the watches and the phone offer "Update" for maps newer than the app itself |

## G6. New maps without an update of the app (the owner, 2027-01-01): for the future, not started

**Now.** A build of the maps has its version, the date of its data (261110, 261222), one for all countries. The list of the
maps with that version, the sizes and the hashes (`countries.json`, and `twm_grid.json` for the terrain) lies inside the app,
and the app asks the server for exactly that version. So new maps reach a watch only with a new build of the app.

**Wanted.** The server tells which version is the newest, the app takes the new list, and the maps on the watch get "Update".

- **By the code:** the phone's core has such a check (`Storage::RunCountriesCheckAsync`: asks for the version, loads the new
  list, keeps it beside the user's files), but nothing calls it, and it compares with a fixed version of the app. The watches
  (`MapsCatalog` of `libs/wearable`) read only the list, they have no check; the terrain's list has none anywhere.
- **Nothing is downloaded by itself** but the list; the user updates a map when they want to. "Maps over mobile data" holds.
- **Asked rarely:** when the screen of the maps is opened, at most once a day; never during an outing. Without the network, or
  with a list that cannot be read, the last good list stays and nothing is told.
- **Only maps this app can read:** the server says from which version of the app a version of the maps is good.
- **A newer list inside the app wins** over an older one taken from the server, after an update of the app.
- **Checked:** maps of two versions side by side (the map, search, a route over the border between them), the world map, the
  terrain, an update broken off in the middle, a step back to the former version by the server.
- **What it gives the hosting:** three versions on the server are enough; else one is kept for each release of the app still in
  use ([own_maps_data.md](wearables_research/own_maps_data.md)).
- **When:** with the hosting, after G5. Whether the servers of Organic Maps give such a list for the ready maps is not looked at.

## Taken up again (the owner, 2026-12-30), after the watch face

The aim: maps no worse than the ready ones of Organic Maps, exact and rather quick to build. By small pieces, each checked by
itself, one coder and one piece at a time, as on the watches. The apps are **not** switched to our maps: they must only work with
them rightly, on the watches and on the phone, with search and routes. Also when all of it is done they stay on the ready maps
of Organic Maps until the release (the owner, 2027-01-02). Hosting stays put off.

- **Several countries, not Slovenia alone:** mountains, towns, a sea, rivers and lakes. The owner left the choice to me and allowed
  the USA or South America too. Small ones, each with something the others have not (the ready map's size, version 261110):

  | Map | Size | What it checks |
  |---|---|---|
  | Slovenia_West, Slovenia_East | 118, 146 MB | the control: built and compared already |
  | Austria_Carinthia | 58 MB | mountains, lakes, a town, a dense net of trails; all our tests of routes run there |
  | Montenegro | 32 MB | a sea with depths, a canyon, a large lake on a border; whether Sonny has it is to be checked |
  | US_Hawaii | 31 MB | islands in a deep ocean, volcanoes of 4 km, a large town, feet and miles, heights not from Sonny, longitudes down to -179° |
  | Ecuador_West | 54 MB | the equator (heights and tiles on both sides of zero), the Andes above 6 km, Quito at 2.8 km, a coast and rivers |

  Slovenia, Carinthia and Montenegro first; Hawaii and Ecuador once those are right.
- **What a map must have:** borders, roads, trails, relief with contour lines, heights of peaks and passes, depths of the sea.
- **Pieces, in order:** 1 the list of what a ready map has and ours has not, section by section and by kinds of objects, for
  each map; 2 the depths (G4a); 3 heights: peaks, passes, contour lines against the ready ones; 4 trails; 5 borders and
  routes over them; 6 search; 7 the time of a build, measured by stages first; 8 a run on both watches and the phone.
- Each piece ends with a comparison by `tools/python/own_maps/compare` and with frames of both maps side by side.
- Builds and sources do not stay on the disk after the work; development goes on with the ready maps.

**Piece 1, first build (2027-01-01).** The download was approved by the owner on 2027-01-01 (OSM extracts, the sea and heights from
the owner's drive, ready maps). Slovenia, Carinthia and Montenegro built together from one file merged of three Geofabrik extracts
of 2026-12-31: 12 minutes (objects 5:13, maps 6:18). Compared with the ready maps 261222 object by object:

| What | Ready | Ours |
|---|---|---|
| Objects, four maps | 4 186 711 | 4 190 178; 98.9-99.6 % at the very same place and of the same kind, no empty places |
| Trails on foot and by bicycle | 4 lists | the same, 5 new in OSM; only bus lines were renumbered |
| Car, 54 routes | | 52 within 3 % |
| Bicycle and on foot, Slovenia and Carinthia, 68 routes | | 43 within 3 %; the rest mostly 4-8 % shorter in time: our heights are smoother, 3-11 % less climb (piece 3) |
| Search, 84 queries | | the first answer is the same for 80, the other four are as good |

What ours has not, by the generator published by Organic Maps, which differs from the one their maps are made with:

1. **Numbers of the European roads** (E 55, E 66, E 65): of several road relations only the last one is kept. 2 153 pieces of road in
   Carinthia, 3 894 in Montenegro, 1 227 and 1 283 in Slovenia.
2. **Edges of squares and borders of parks** drawn in OSM as multipolygons: 14 squares in Carinthia (Neuer Platz), 76 in western Slovenia
   (Kongresni trg), 25 in Montenegro: one can't walk over them; the line of the Hohe Tauern park, 282 km.
3. **"For customers only"** (`access=customers`) is not known: parkings, piers, about 140 pieces of road in Carinthia.
4. Links to Wikipedia of rivers (from relations of waterways); not needed by the watches, left out.
5. By the owner's decision: public transport, descriptions, popularity; hotels' ratings come from a partner and are not in OSM.

Heights of Montenegro: Sonny has none, neither on the drive nor on the site. On the owner's word of 2027-01-01 eight squares of
Copernicus GLO-30 were downloaded (308 MB, sums checked) and Montenegro was built again with them: heights of 90 % of the roads are
within 2 m of the ready map, climb 1505 against 1513 km. Within 3 %: car 17 of 18, bicycle 10 of 18, on foot 11 of 16, search 28 of
28; without heights it was 3 of 18 by bicycle and 6 of 16 on foot. Two bicycle routes to the old town of Kotor go another way, 4
and 14 km longer: the edges of three squares near their finish are missing (point 2), to be checked again after the fix.

**For piece 3, found on the way:** in the ready maps the heights of tunnels and bridges go straight from one end to the other, the
published generator takes the ground above the tunnel and under the bridge. Carinthia: climb in tunnels 960 m in the ready map, 8126 m
in ours, on bridges 1432 and 7100 m; the same in Slovenia and Montenegro. To be done in `generator/altitude_generator.cpp`.

A park which goes on behind the border of an extract is lost (Prealpi Giulie in Italy): take the neighbour's extract as well.
For Hawaii: the ready maps of the USA take house numbers from TIGER and postcodes from a separate file, both are to be looked at.
`compare_maps.py` read routes wrongly (time instead of length) and did not know the new output of the search tool: being fixed.

To settle with Organic Maps before an app of one's own brand uses their ready files: a written permission
(`DATA_LICENSE.txt`, legal@organicmaps.app).

What it asks of the work on the watches: looks are made in the styles and in drawing, never in the map data; new code for
the watches stays in `libs/wearable` and `libs/cpu_render`, without `map` and `drape`.
