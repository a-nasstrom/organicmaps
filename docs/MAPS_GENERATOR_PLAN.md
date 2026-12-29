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

To settle with Organic Maps before an app of one's own brand uses their ready files: a written permission
(`DATA_LICENSE.txt`, legal@organicmaps.app).

What it asks of the work on the watches: looks are made in the styles and in drawing, never in the map data; new code for
the watches stays in `libs/wearable` and `libs/cpu_render`, without `map` and `drape`.
