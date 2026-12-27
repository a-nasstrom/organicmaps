#include "wearable/tile_plan.hpp"

#include "wearable/wearable_framework.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <cmath>

namespace wearable
{
using cpu_render::TileKey;

namespace
{
TileKey GetParent(TileKey const & key, int zoom)
{
  int const up = key.m_zoom - zoom;
  return {key.m_x >> up, key.m_y >> up, zoom};
}
}  // namespace

int GetCoverZoom(double zoom)
{
  int constexpr kMinZoom = WearableFramework::kMinZoom;
  int const farther = static_cast<int>(std::floor(zoom)) - kCoverLevels;
  return std::max(farther / kCoverLevels * kCoverLevels, kMinZoom);
}

void TilePacer::OnZoom(double nowSeconds)
{
  m_isInRow = nowSeconds - m_changedAt < kInRowSeconds;
  m_changedAt = nowSeconds;
}

void TilePacer::OnDrag(double nowSeconds)
{
  m_isInRow = false;
  m_changedAt = nowSeconds;
}

TileStep TilePacer::GetStep(double nowSeconds, bool isSaving) const
{
  double const seconds = nowSeconds - m_changedAt;
  if (m_isInRow && seconds < kViewSeconds)
    return TileStep::Cover;
  return isSaving || seconds < kAheadSeconds ? TileStep::View : TileStep::Ahead;
}

double TilePacer::GetSecondsToNext(double nowSeconds, bool isSaving) const
{
  double const seconds = nowSeconds - m_changedAt;
  switch (GetStep(nowSeconds, isSaving))
  {
  case TileStep::Cover: return kViewSeconds - seconds;
  case TileStep::View: return isSaving ? 0 : kAheadSeconds - seconds;
  case TileStep::Ahead: return 0;
  }
  UNREACHABLE();
}

TilePlan GetTilePlan(std::vector<TileKey> const & view, std::vector<TileKey> const & cover, int coverZoom,
                     TileStep step, std::function<bool(TileKey const &)> const & isRendered)
{
  TilePlan plan;
  auto const add = [&](TileKey const & key)
  {
    if (!isRendered(key) && std::ranges::find(plan.m_toRender, key) == plan.m_toRender.end())
      plan.m_toRender.push_back(key);
  };
  for (auto const & key : view)
  {
    bool isEmpty = true;
    for (int zoom = key.m_zoom; isEmpty && zoom >= 0; --zoom)
      isEmpty = !isRendered(GetParent(key, zoom));
    if (isEmpty)
      add(GetParent(key, coverZoom));
  }
  if (step != TileStep::Cover)
    std::ranges::for_each(view, add);
  plan.m_awaited = plan.m_toRender.size();
  if (step == TileStep::Ahead)
    std::ranges::for_each(cover, add);

  plan.m_kept = cover;
  plan.m_kept.insert(plan.m_kept.end(), view.begin(), view.end());
  return plan;
}

std::string DebugPrint(TileStep step)
{
  switch (step)
  {
  case TileStep::Cover: return "Cover";
  case TileStep::View: return "View";
  case TileStep::Ahead: return "Ahead";
  }
  UNREACHABLE();
}
}  // namespace wearable
