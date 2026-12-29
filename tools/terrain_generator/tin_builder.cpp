#include "tools/terrain_generator/tin_builder.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <queue>

namespace terrain_generator
{
namespace
{
int64_t Cross(m2::PointU const & a, m2::PointU const & b, m2::PointU const & c)
{
  return (int64_t{b.x} - a.x) * (int64_t{c.y} - a.y) - (int64_t{b.y} - a.y) * (int64_t{c.x} - a.x);
}

// Whether |d| is strictly inside the circle of the CCW (a, b, c) triangle.
bool InCircle(m2::PointU const & a, m2::PointU const & b, m2::PointU const & c, m2::PointU const & d)
{
  int64_t const ax = int64_t{a.x} - d.x, ay = int64_t{a.y} - d.y;
  int64_t const bx = int64_t{b.x} - d.x, by = int64_t{b.y} - d.y;
  int64_t const cx = int64_t{c.x} - d.x, cy = int64_t{c.y} - d.y;
  int64_t const a2 = ax * ax + ay * ay, b2 = bx * bx + by * by, c2 = cx * cx + cy * cy;
  return ax * (by * c2 - b2 * cy) - ay * (bx * c2 - b2 * cx) + a2 * (bx * cy - by * cx) > 0;
}

int64_t FloorDiv(int64_t a, int64_t b)
{
  return a / b - (a % b != 0 && (a < 0) != (b < 0));
}

// The interpolated |value| of the sea below zero is always an error.
double GetError(double value, HeightsView const & heights, uint32_t x, uint32_t y, double maxError)
{
  double const error = std::abs(value - heights.Get(x, y));
  return value < -1e-3 && IsSea(heights, x, y) ? maxError + error : error;
}

class Tin
{
public:
  Tin(HeightsView const & heights, double maxError) : m_heights(heights), m_maxError(maxError)
  {
    CHECK(heights.m_cols > 1 && heights.m_rows > 1, ());
    CHECK(heights.m_cols <= 1 << 14 && heights.m_rows <= 1 << 14, ("InCircle overflows"));

    uint32_t const right = heights.m_cols - 1, top = heights.m_rows - 1;
    m_points = {{0, 0}, {right, 0}, {right, top}, {0, top}};
    uint32_t const diagonal = Add(2, 0, 1, kNone, kNone, kNone);
    Add(0, 2, 3, diagonal, kNone, kNone);
    SplitSides();

    m_versions.assign(m_vertices.size() / 3, 0);
    m_candidates.resize(m_versions.size());
    for (uint32_t t = 0; t < m_versions.size(); ++t)
      FindCandidate(t);
    m_trackChanges = true;
    while (!m_queue.empty())
    {
      auto const worst = m_queue.top();
      m_queue.pop();
      if (worst.m_version != m_versions[worst.m_triangle])
        continue;
      m_changed.clear();
      Insert(worst.m_triangle, m_candidates[worst.m_triangle]);
      std::sort(m_changed.begin(), m_changed.end());
      m_changed.erase(std::unique(m_changed.begin(), m_changed.end()), m_changed.end());
      m_versions.resize(m_vertices.size() / 3, 0);
      m_candidates.resize(m_versions.size());
      for (uint32_t const t : m_changed)
      {
        ++m_versions[t];
        FindCandidate(t);
      }
    }
  }

  std::vector<Triangle> GetTriangles() const
  {
    std::vector<Triangle> result(m_vertices.size() / 3);
    for (size_t t = 0; t < result.size(); ++t)
      for (size_t i = 0; i < 3; ++i)
        result[t][i] = m_points[m_vertices[3 * t + i]];
    return result;
  }

private:
  static uint32_t constexpr kNone = std::numeric_limits<uint32_t>::max();

  struct QueueItem
  {
    bool operator<(QueueItem const & rhs) const
    {
      return m_error != rhs.m_error ? m_error < rhs.m_error : m_triangle > rhs.m_triangle;
    }

    double m_error;
    uint32_t m_triangle;
    uint32_t m_version;
  };

  static uint32_t Next(uint32_t edge) { return edge % 3 == 2 ? edge - 2 : edge + 1; }

  void SplitSides()
  {
    uint32_t const right = m_heights.m_cols - 1, top = m_heights.m_rows - 1;
    std::vector<Altitude> line;
    auto const split = [&](uint32_t size, auto && getPoint)
    {
      line.clear();
      for (uint32_t i = 0; i < size; ++i)
        line.push_back(m_heights.Get(getPoint(i).x, getPoint(i).y));
      auto const kept = SimplifyLine(line, m_maxError);
      for (size_t i = 1; i + 1 < kept.size(); ++i)
      {
        auto const p = getPoint(kept[i]);
        uint32_t edge = 0;
        while (m_opposite[edge] != kNone || !IsInside(p, edge))
          ++edge;
        m_points.push_back(p);
        SplitEdge(static_cast<uint32_t>(m_points.size() - 1), edge);
      }
    };
    split(m_heights.m_cols, [](uint32_t i) { return m2::PointU(i, 0); });
    split(m_heights.m_cols, [top](uint32_t i) { return m2::PointU(i, top); });
    split(m_heights.m_rows, [](uint32_t i) { return m2::PointU(0, i); });
    split(m_heights.m_rows, [right](uint32_t i) { return m2::PointU(right, i); });
  }

  bool IsInside(m2::PointU const & p, uint32_t edge) const
  {
    auto const & a = m_points[m_vertices[edge]];
    auto const & b = m_points[m_vertices[Next(edge)]];
    return Cross(a, b, p) == 0 && p.x >= std::min(a.x, b.x) && p.x <= std::max(a.x, b.x) && p.y >= std::min(a.y, b.y) &&
           p.y <= std::max(a.y, b.y);
  }

  // Writes the (a, b, c) triangle over the |edge| one or appends it, and links it with the opposite edges.
  uint32_t Add(uint32_t a, uint32_t b, uint32_t c, uint32_t ab, uint32_t bc, uint32_t ca, uint32_t edge = kNone)
  {
    if (edge == kNone)
    {
      edge = static_cast<uint32_t>(m_vertices.size());
      m_vertices.resize(edge + 3);
      m_opposite.resize(edge + 3);
    }
    m_vertices[edge] = a;
    m_vertices[edge + 1] = b;
    m_vertices[edge + 2] = c;
    uint32_t const opposite[] = {ab, bc, ca};
    for (uint32_t i = 0; i < 3; ++i)
    {
      m_opposite[edge + i] = opposite[i];
      if (opposite[i] != kNone)
        m_opposite[opposite[i]] = edge + i;
    }
    if (m_trackChanges)
      m_changed.push_back(edge / 3);
    return edge;
  }

  void Insert(uint32_t triangle, m2::PointU const & p)
  {
    uint32_t const e = 3 * triangle;
    uint32_t const a = m_vertices[e], b = m_vertices[e + 1], c = m_vertices[e + 2];
    m_points.push_back(p);
    auto const n = static_cast<uint32_t>(m_points.size() - 1);
    for (uint32_t i = 0; i < 3; ++i)
      if (Cross(m_points[m_vertices[e + i]], m_points[m_vertices[Next(e + i)]], p) == 0)
        return SplitEdge(n, e + i);

    uint32_t const ab = m_opposite[e], bc = m_opposite[e + 1], ca = m_opposite[e + 2];
    uint32_t const t0 = Add(a, b, n, ab, kNone, kNone, e);
    uint32_t const t1 = Add(b, c, n, bc, kNone, t0 + 1);
    uint32_t const t2 = Add(c, a, n, ca, t0 + 2, t1 + 1);
    Legalize(t0);
    Legalize(t1);
    Legalize(t2);
  }

  // Adds the |n| vertex which lies on the edge.
  void SplitEdge(uint32_t n, uint32_t edge)
  {
    uint32_t const triangle = edge - edge % 3;
    uint32_t const next = Next(edge), prev = Next(next);
    uint32_t const a = m_vertices[edge], b = m_vertices[next], c = m_vertices[prev];
    uint32_t const bc = m_opposite[next], ca = m_opposite[prev];
    uint32_t const other = m_opposite[edge];
    if (other == kNone)
    {
      uint32_t const t0 = Add(c, a, n, ca, kNone, kNone, triangle);
      uint32_t const t1 = Add(b, c, n, bc, t0 + 2, kNone);
      Legalize(t0);
      Legalize(t1);
      return;
    }
    uint32_t const otherNext = Next(other), otherPrev = Next(otherNext);
    uint32_t const d = m_vertices[otherPrev];
    uint32_t const ad = m_opposite[otherNext], db = m_opposite[otherPrev];
    uint32_t const t0 = Add(c, a, n, ca, kNone, kNone, triangle);
    uint32_t const t1 = Add(a, d, n, ad, kNone, t0 + 1, other - other % 3);
    uint32_t const t2 = Add(d, b, n, db, kNone, t1 + 1);
    uint32_t const t3 = Add(b, c, n, bc, t0 + 2, t2 + 1);
    Legalize(t0);
    Legalize(t1);
    Legalize(t2);
    Legalize(t3);
  }

  // Flips the edge, and then the ones behind it, when the vertex across it breaks the Delaunay condition. The new
  // vertex is opposite the edge.
  void Legalize(uint32_t first)
  {
    m_stack.assign(1, first);
    while (!m_stack.empty())
    {
      uint32_t const edge = m_stack.back();
      m_stack.pop_back();
      uint32_t const other = m_opposite[edge];
      if (other == kNone)
        continue;
      uint32_t const next = Next(edge), prev = Next(next);
      uint32_t const otherNext = Next(other), otherPrev = Next(otherNext);
      uint32_t const a = m_vertices[edge], b = m_vertices[next], n = m_vertices[prev], d = m_vertices[otherPrev];
      if (!InCircle(m_points[a], m_points[b], m_points[n], m_points[d]))
        continue;

      uint32_t const bn = m_opposite[next], na = m_opposite[prev];
      uint32_t const ad = m_opposite[otherNext], db = m_opposite[otherPrev];
      uint32_t const t0 = Add(n, d, b, kNone, db, bn, edge - edge % 3);
      uint32_t const t1 = Add(d, n, a, t0, na, ad, other - other % 3);
      m_stack.push_back(t1 + 2);
      m_stack.push_back(t0 + 1);
    }
  }

  // Queues the triangle by its worst inner node.
  void FindCandidate(uint32_t triangle)
  {
    auto const & a = m_points[m_vertices[3 * triangle]];
    auto const & b = m_points[m_vertices[3 * triangle + 1]];
    auto const & c = m_points[m_vertices[3 * triangle + 2]];
    double const za = m_heights.Get(a.x, a.y);
    double const area = static_cast<double>(Cross(a, b, c));
    ASSERT_GREATER(area, 0, ());
    double const zb = m_heights.Get(b.x, b.y) - za, zc = m_heights.Get(c.x, c.y) - za;
    double const bx = double(b.x) - a.x, by = double(b.y) - a.y, cx = double(c.x) - a.x, cy = double(c.y) - a.y;
    auto const dzdx = static_cast<float>((zb * cy - zc * by) / area);
    double const dzdy = (zc * bx - zb * cx) / area;

    std::pair<m2::PointU, m2::PointU> const edges[] = {{a, b}, {b, c}, {c, a}};
    float worst = 0;
    m2::PointU candidate;
    // The sides of the grid are ready.
    uint32_t const minY = std::max(1u, std::min({a.y, b.y, c.y}));
    uint32_t const maxY = std::min(m_heights.m_rows - 2, std::max({a.y, b.y, c.y}));
    for (uint32_t y = minY; y <= maxY; ++y)
    {
      int64_t minX = 1, maxX = m_heights.m_cols - 2;
      for (auto const & [p, q] : edges)
      {
        // The nodes to the left of the p -> q edge: dy * (x - p.x) <= dx * (y - p.y).
        int64_t const dx = int64_t{q.x} - p.x, dy = int64_t{q.y} - p.y;
        int64_t const value = dx * (int64_t{y} - p.y);
        if (dy > 0)
          maxX = std::min(maxX, p.x + FloorDiv(value, dy));
        else if (dy < 0)
          minX = std::max(minX, p.x - FloorDiv(value, -dy));
      }
      if (minX > maxX)
        continue;
      auto const base = static_cast<float>(za + dzdy * (double(y) - a.y) + dzdx * (double(minX) - a.x));
      for (int64_t x = minX; x <= maxX; ++x)
      {
        auto const error =
            static_cast<float>(GetError(base + dzdx * static_cast<float>(x - minX), m_heights, x, y, m_maxError));
        if (error > worst)
        {
          worst = error;
          candidate = {static_cast<uint32_t>(x), y};
        }
      }
    }
    if (worst <= m_maxError)
      return;
    m_candidates[triangle] = candidate;
    m_queue.push({worst, triangle, m_versions[triangle]});
  }

  HeightsView const m_heights;
  double const m_maxError;
  std::vector<m2::PointU> m_points;
  // The start vertex of every edge, 3 edges per triangle, and the same edge of the neighbor triangle.
  std::vector<uint32_t> m_vertices, m_opposite;
  std::vector<uint32_t> m_stack;

  bool m_trackChanges = false;
  std::vector<uint32_t> m_changed;
  // An item of a changed triangle has an old version.
  std::vector<uint32_t> m_versions;
  std::vector<m2::PointU> m_candidates;
  std::priority_queue<QueueItem> m_queue;
};
}  // namespace

bool IsSea(HeightsView const & heights, uint32_t x, uint32_t y)
{
  if (heights.Get(x, y) != 0)
    return false;
  for (uint32_t j = y == 0 ? 0 : y - 1; j <= std::min(y + 1, heights.m_rows - 1); ++j)
    for (uint32_t i = x == 0 ? 0 : x - 1; i <= std::min(x + 1, heights.m_cols - 1); ++i)
      if (heights.Get(i, j) != 0)
        return false;
  return true;
}

std::vector<uint32_t> SimplifyLine(std::span<Altitude const> heights, double maxError)
{
  CHECK_GREATER(heights.size(), 1, ());
  auto const size = static_cast<uint32_t>(heights.size());
  HeightsView const view{heights.data(), size, size, 1};
  std::vector<uint32_t> result = {0};
  std::vector<uint32_t> ends = {static_cast<uint32_t>(heights.size() - 1)};
  while (!ends.empty())
  {
    uint32_t const begin = result.back(), end = ends.back();
    double const slope = (double(heights[end]) - heights[begin]) / (end - begin);
    double worst = maxError;
    uint32_t split = end;
    for (uint32_t i = begin + 1; i < end; ++i)
    {
      double const error = GetError(heights[begin] + slope * (i - begin), view, i, 0, maxError);
      if (error > worst)
      {
        worst = error;
        split = i;
      }
    }
    if (split != end)
    {
      ends.push_back(split);
      continue;
    }
    result.push_back(end);
    ends.pop_back();
  }
  return result;
}

std::vector<Triangle> BuildTin(HeightsView const & heights, double maxError)
{
  return Tin(heights, maxError).GetTriangles();
}
}  // namespace terrain_generator
