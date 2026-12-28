#include "cpu_render/hillshade.hpp"

#include "terrain/terrain_data.hpp"
#include "terrain/terrain_normals.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

// Every watch target builds this file; in Debug nothing else would tell.
#if defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__
#error "The watches' code needs -fno-finite-math-only: NaN is a value that is not known"
#endif

namespace cpu_render
{
namespace
{
// As the phone's default terrain light (shaders/program_params.hpp, kDefaultTerrainLightDir): from the
// north-west at 45 degrees; x to the east, y to the north, z up.
double constexpr kLightX = -0.5;
double constexpr kLightY = 0.5;
double constexpr kLightZ = 0.70710678;
// As the terrain_shade shaders: the shadow side is lifted so gentle slopes stay visible, shadows and
// highlights are capped to keep the map legible.
double constexpr kShadowGamma = 0.5;
double constexpr kShadowMaxAlpha = 0.376;
double constexpr kHighlightMaxAlpha = 0.157;

float constexpr kNoValue = std::numeric_limits<float>::quiet_NaN();

// As the terrain_shade vertex shader: the Lambert intensity relative to the flat ground, from -1 (a
// shadow) to 1 (a highlight).
float GetShade(terrain::TerrainNormal const & n)
{
  double const length = std::sqrt(n.m_x * n.m_x + n.m_y * n.m_y + n.m_z * n.m_z);
  if (length < 1e-15)
    return 0;
  double const intensity = (n.m_x * kLightX + n.m_y * kLightY + n.m_z * kLightZ) / length;
  double const relative = (intensity - kLightZ) / (intensity < kLightZ ? kLightZ : 1 - kLightZ);
  return static_cast<float>(relative < 0 ? -std::pow(-relative, kShadowGamma) : relative);
}

// Values at the pixel centers of the tile, interpolated over triangles as the GPU does.
class ShadeGrid
{
public:
  ShadeGrid(m2::RectD const & tileRect, uint32_t sizePx)
    : m_rect(tileRect)
    , m_cell(tileRect.SizeX() / sizePx)
    , m_size(sizePx)
    , m_values(size_t{sizePx} * sizePx, kNoValue)
  {}

  float Get(uint32_t x, uint32_t y) const { return m_values[size_t{y} * m_size + x]; }

  void AddTriangle(m2::PointD const & a, m2::PointD const & b, m2::PointD const & c, float va, float vb, float vc)
  {
    m2::PointD const pa = ToGrid(a), pb = ToGrid(b), pc = ToGrid(c);
    double const area = Cross(pa, pb, pc);
    if (std::fabs(area) < 1e-12)
      return;
    double const maxIndex = m_size - 1;
    auto const range = [&](double from, double to) -> std::pair<uint32_t, uint32_t>
    {
      if (to < 0 || from > maxIndex)
        return {0, 0};
      return {static_cast<uint32_t>(std::max(std::ceil(from), 0.0)),
              static_cast<uint32_t>(std::min(std::floor(to), maxIndex)) + 1};
    };
    auto const [x0, x1] = range(std::min({pa.x, pb.x, pc.x}), std::max({pa.x, pb.x, pc.x}));
    auto const [y0, y1] = range(std::min({pa.y, pb.y, pc.y}), std::max({pa.y, pb.y, pc.y}));
    // Pixels on a shared edge belong to both triangles: either value is right.
    double constexpr kEps = 1e-9;
    for (uint32_t y = y0; y < y1; ++y)
    {
      for (uint32_t x = x0; x < x1; ++x)
      {
        m2::PointD const p(x, y);
        double const wa = Cross(pb, pc, p) / area;
        double const wb = Cross(pc, pa, p) / area;
        double const wc = 1 - wa - wb;
        if (wa < -kEps || wb < -kEps || wc < -kEps)
          continue;
        m_values[size_t{y} * m_size + x] = static_cast<float>(wa * va + wb * vb + wc * vc);
      }
    }
  }

private:
  // Pixel coordinates of the grid: x to the east, y to the south, integers at the pixel centers.
  m2::PointD ToGrid(m2::PointD const & p) const
  {
    return {(p.x - m_rect.minX()) / m_cell - 0.5, (m_rect.maxY() - p.y) / m_cell - 0.5};
  }

  static double Cross(m2::PointD const & a, m2::PointD const & b, m2::PointD const & p)
  {
    return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
  }

  m2::RectD const m_rect;
  double const m_cell;
  uint32_t const m_size;
  std::vector<float> m_values;
};
}  // namespace

ShadePrimitive RenderHillshade(terrain::TerrainData const & data, m2::RectD const & tileRect, uint32_t sizePx,
                               double strength)
{
  ASSERT_GREATER(sizePx, 0, ());
  ShadePrimitive shade;
  if (data.IsEmpty())
    return shade;

  // As df::BuildTerrainShade: smoothed per-vertex normals, with the heights in mercator units at the tile
  // latitude (the projection is conformal: the x and y local scales are equal).
  m2::PointD const center = tileRect.Center();
  double const zScale = 1.0 / mercator::DistanceOnEarth({center.x - 0.5, center.y}, {center.x + 0.5, center.y});
  auto const normals = terrain::CalculateTerrainNormals(data, zScale, {}, tileRect);

  ShadeGrid grid(tileRect, sizePx);
  auto const intersects = [&](m2::PointD const & a, m2::PointD const & b, m2::PointD const & c)
  {
    m2::RectD rect(a, b);
    rect.Add(c);
    return tileRect.IsIntersect(rect);
  };

  auto const & points = data.m_mesh.GetPoints();
  auto const & triangles = data.m_mesh.GetTriangles();
  for (size_t t = 0; t + 2 < triangles.size(); t += 3)
  {
    uint32_t const a = triangles[t], b = triangles[t + 1], c = triangles[t + 2];
    if (intersects(points[a], points[b], points[c]))
    {
      grid.AddTriangle(points[a], points[b], points[c], GetShade(normals.m_tin[a]), GetShade(normals.m_tin[b]),
                       GetShade(normals.m_tin[c]));
    }
  }
  for (size_t p = 0; p < data.m_rasterPatches.size(); ++p)
  {
    auto const & patch = data.m_rasterPatches[p];
    if (!tileRect.IsIntersect(patch.GetRect()))
      continue;
    auto const & patchNormals = normals.m_raster[p];
    uint32_t const count = patch.CellsX() * patch.CellsY() * 2;
    for (uint32_t t = 0; t < count; ++t)
    {
      auto const [a, b, c] = patch.Triangle(t);
      m2::PointD const pa = patch.Point(a), pb = patch.Point(b), pc = patch.Point(c);
      if (intersects(pa, pb, pc))
        grid.AddTriangle(pa, pb, pc, GetShade(patchNormals[a]), GetShade(patchNormals[b]), GetShade(patchNormals[c]));
    }
  }

  // As the terrain_shade fragment shader: black shadows, white highlights, premultiplied.
  shade.m_width = shade.m_height = sizePx;
  shade.m_rgba.assign(size_t{sizePx} * sizePx * 4, 0);
  bool hasPixels = false;
  for (uint32_t y = 0; y < sizePx; ++y)
  {
    for (uint32_t x = 0; x < sizePx; ++x)
    {
      float const value = grid.Get(x, y);
      if (std::isnan(value))
        continue;
      double const alpha =
          value < 0 ? std::min(-value, 1.0f) * kShadowMaxAlpha : std::min(value, 1.0f) * kHighlightMaxAlpha;
      auto const a = static_cast<uint8_t>(std::lround(alpha * strength * 255));
      if (a == 0)
        continue;
      uint8_t * pixel = &shade.m_rgba[(size_t{y} * sizePx + x) * 4];
      pixel[0] = pixel[1] = pixel[2] = value < 0 ? 0 : a;
      pixel[3] = a;
      hasPixels = true;
    }
  }
  if (!hasPixels)
    shade.m_rgba.clear();
  return shade;
}
}  // namespace cpu_render
