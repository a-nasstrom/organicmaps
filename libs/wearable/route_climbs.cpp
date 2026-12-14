#include "wearable/route_climbs.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <limits>

namespace wearable
{
namespace route_climbs
{
double GetMinLength(Activity activity, double grade)
{
  if (activity == Activity::Bicycle)
    return kBicycleMinLength;
  double const share = std::clamp((grade - kMinGrade) / (kFootSteepGrade - kMinGrade), 0.0, 1.0);
  return kFootMinLengthAtMinGrade + (kFootMinLength - kFootMinLengthAtMinGrade) * share;
}

namespace
{
// The foot moved up past a gentle start: while the first stretch rises less than the climb's least grade.
size_t TrimStart(std::vector<double> const & distances, std::vector<double> const & altitudes, size_t start, size_t top)
{
  while (start < top)
  {
    size_t next = start + 1;
    while (next < top && distances[next] - distances[start] < kStartStretchMeters)
      ++next;
    double const run = distances[next] - distances[start];
    if (run > 0 && (altitudes[next] - altitudes[start]) / run >= kMinGrade)
      break;
    start = next;
  }
  return start;
}
// The mean of the heights within half the window on each side.
std::vector<double> Smooth(std::vector<double> const & distances, std::vector<double> const & altitudes)
{
  size_t const count = altitudes.size();
  std::vector<double> smooth(count);
  size_t from = 0, to = 0;
  double sum = 0;
  for (size_t i = 0; i < count; ++i)
  {
    while (to < count && distances[to] <= distances[i] + kSmoothMeters / 2)
      sum += altitudes[to++];
    while (distances[from] < distances[i] - kSmoothMeters / 2)
      sum -= altitudes[from++];
    smooth[i] = sum / static_cast<double>(to - from);
  }
  return smooth;
}

double constexpr kHigherMeters = 0.1;

// The latest of the lowest true heights (within a meter) in the window around the smoothed foot.
size_t RefineFoot(std::vector<double> const & distances, std::vector<double> const & altitudes, size_t foot)
{
  size_t from = foot;
  while (from > 0 && distances[foot] - distances[from - 1] <= kSmoothMeters / 2)
    --from;
  size_t to = foot;
  while (to + 1 < altitudes.size() && distances[to + 1] - distances[foot] <= kSmoothMeters / 2)
    ++to;
  double const lowest = *std::min_element(altitudes.begin() + from, altitudes.begin() + to + 1);
  size_t best = from;
  for (size_t i = from; i <= to; ++i)
    if (altitudes[i] <= lowest + 1)
      best = i;
  return best;
}

// The earliest highest true height within the window around the smoothed top.
size_t RefineTop(std::vector<double> const & distances, std::vector<double> const & altitudes, size_t top)
{
  size_t best = top;
  for (size_t i = top; i > 0 && distances[top] - distances[i - 1] <= kSmoothMeters; --i)
    if (altitudes[i - 1] >= altitudes[best])
      best = i - 1;
  for (size_t i = top + 1; i < altitudes.size() && distances[i] - distances[top] <= kSmoothMeters; ++i)
    if (altitudes[i] > altitudes[best])
      best = i;
  return best;
}
// The climbs of a rise from its lowest to its highest point (smoothed heights' indices): itself when steep and
// long enough, else the climbs on each side of its flattest stretch, so that a long gentle drag keeps its steep
// parts.
class Splitter
{
public:
  Splitter(std::vector<double> const & distances, std::vector<double> const & smooth, std::vector<double> const & raw,
           Activity activity, std::vector<Climb> & climbs)
    : m_distances(distances)
    , m_smooth(smooth)
    , m_raw(raw)
    , m_activity(activity)
    , m_climbs(climbs)
  {}

  void Split(size_t start, size_t top)
  {
    if (top <= start)
      return;
    size_t const summit = RefineTop(m_distances, m_raw, top);
    size_t const foot = std::min(RefineFoot(m_distances, m_raw, TrimStart(m_distances, m_smooth, start, top)), summit);
    Climb const climb{m_distances[foot], m_distances[summit], m_raw[foot], m_raw[summit]};
    if (climb.GetGrade() >= kMinGrade && climb.GetLength() >= GetMinLength(m_activity, climb.GetGrade()))
    {
      m_climbs.push_back(climb);
      return;
    }
    // The flattest stretch inside, by its rise.
    size_t bestFrom = 0, bestTo = 0;
    double bestRise = std::numeric_limits<double>::max();
    for (size_t from = start + 1, to = start + 1; from < top; ++from)
    {
      to = std::max(to, from);
      while (to < top && m_distances[to] - m_distances[from] < kSplitMeters)
        ++to;
      if (m_distances[to] - m_distances[from] < kSplitMeters)
        break;
      if (double const rise = m_smooth[to] - m_smooth[from]; rise < bestRise)
      {
        bestRise = rise;
        bestFrom = from;
        bestTo = to;
      }
    }
    // Only a stretch flatter than a climb parts one: within a steady rise none is.
    if (bestTo == 0 || bestRise >= kMinGrade * kSplitMeters)
      return;
    auto const begin = m_smooth.begin();
    size_t const leftTop = static_cast<size_t>(std::max_element(begin + start, begin + bestFrom + 1) - begin);
    size_t const rightFoot = static_cast<size_t>(std::min_element(begin + bestTo, begin + top + 1) - begin);
    Split(start, leftTop);
    Split(rightFoot, top);
  }

private:
  std::vector<double> const & m_distances;
  std::vector<double> const & m_smooth;
  std::vector<double> const & m_raw;
  Activity const m_activity;
  std::vector<Climb> & m_climbs;
};
}  // namespace

std::vector<Climb> GetClimbs(std::vector<double> const & distances, std::vector<double> const & rawAltitudes,
                             Activity activity)
{
  ASSERT_EQUAL(distances.size(), rawAltitudes.size(), ());
  std::vector<Climb> climbs;
  size_t const count = std::min(distances.size(), rawAltitudes.size());
  if (count < 2)
    return climbs;
  std::vector<double> const altitudes =
      Smooth({distances.begin(), distances.begin() + count}, {rawAltitudes.begin(), rawAltitudes.begin() + count});
  Splitter splitter(distances, altitudes, rawAltitudes, activity, climbs);
  size_t start = 0;
  while (start + 1 < count)
  {
    // From the lowest point on, to the top before a dip or a stall ends the climb.
    size_t top = start;
    size_t i = start + 1;
    for (; i < count; ++i)
    {
      if (top == start && altitudes[i] <= altitudes[start])
      {
        start = top = i;
        continue;
      }
      // Higher by more than the sums' rounding: a plateau is not climbed.
      if (altitudes[i] > altitudes[top] + kHigherMeters)
      {
        top = i;
        continue;
      }
      double const height = altitudes[top] - altitudes[start];
      if (altitudes[top] - altitudes[i] > std::max(kMinDipMeters, kDipShare * height) ||
          distances[i] - distances[top] > kMaxStallMeters)
      {
        break;
      }
    }
    if (top == start)
      break;
    splitter.Split(start, top);
    start = top;
  }
  return climbs;
}

std::optional<size_t> GetClimbAt(std::vector<Climb> const & climbs, double routeMeters)
{
  for (size_t i = 0; i < climbs.size(); ++i)
    if (routeMeters >= climbs[i].m_startMeters && routeMeters <= climbs[i].m_endMeters)
      return i;
  return {};
}
}  // namespace route_climbs
}  // namespace wearable
