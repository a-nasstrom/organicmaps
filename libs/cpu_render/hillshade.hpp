#pragma once

#include "cpu_render/display_list.hpp"

#include "geometry/rect2d.hpp"

#include <cstdint>

namespace terrain
{
struct TerrainData;
}  // namespace terrain

namespace cpu_render
{
// The hill shading of a tile as the phone draws it (df::BuildTerrainShade and the terrain_shade
// shaders): Lambert lighting from the north-west relative to the flat ground, black shadows and white
// highlights over the map. The lighting of the mesh and grid vertices, with their normals smoothed as on
// the phone, is interpolated over the triangles into a sizePx square; the data should cover the tile with
// a margin for the normals at its edges. Empty pixels where there is no terrain; empty m_rgba when the
// tile has none. The strength is a share of the phone's opacity.
ShadePrimitive RenderHillshade(terrain::TerrainData const & data, m2::RectD const & tileRect, uint32_t sizePx,
                               double strength = 1);
}  // namespace cpu_render
