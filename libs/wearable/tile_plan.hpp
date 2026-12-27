#pragma once

#include "cpu_render/tile_renderer.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace wearable
{
// The zoom goes on while the map is drawn, one rule for both watches (docs/WEARABLES_FEATURES.md, "Smooth movement"):
// what is shown always moves with the finger, first blurred, then sharp. The blurred picture is of the cover: a few
// tiles of a coarse level, rendered at rest, which the map stretches wherever the needed ones are not ready.

// How many levels out of a view its cover shows the whole screen, so that the zoom may start at once.
int constexpr kCoverLevels = 3;

// The level of the cover's tiles: at least kCoverLevels out of the shown zoom, so that a few of them, 4 on a map with
// the north up, are the screen zoomed out by as many. It is the same for three levels in a row: zooming on, the cover
// stays.
int GetCoverZoom(double zoom);

// What to render now, each step with the ones before it.
enum class TileStep
{
  // Only what leaves no empty squares: the zoom goes on and where it ends is not known.
  Cover,
  // The tiles of the view the map goes to.
  View,
  // The cover, for zooming out from here later.
  Ahead,
};

std::string DebugPrint(TileStep step);

// Which of them it is time for. The first change of the zoom from rest tells where it goes, a level for a tap: its
// tiles are rendered at once. More changes in a row (quick taps, the crown) pass the levels between: their tiles would
// come when they are not needed any more, so those of the view wait until the changes stop.
class TilePacer
{
public:
  // The zoom the map goes to is another one, now.
  void OnZoom(double nowSeconds);
  // The finger moved the map, now.
  void OnDrag(double nowSeconds);

  // Saving the battery nothing is rendered ahead.
  TileStep GetStep(double nowSeconds, bool isSaving) const;
  // The seconds until GetStep tells the next one, 0 when it does not by itself.
  double GetSecondsToNext(double nowSeconds, bool isSaving) const;

  // Between the changes in a row at most, the time of a tap's animation; then the view's tiles are rendered.
  static double constexpr kInRowSeconds = 0.3;
  // After the last of them.
  static double constexpr kViewSeconds = 0.15;
  // The map rests.
  static double constexpr kAheadSeconds = 0.3;

private:
  double m_changedAt = -1e9;
  bool m_isInRow = false;
};

struct TilePlan
{
  // In the order to render them.
  std::vector<cpu_render::TileKey> m_toRender;
  // The first ones, that the screen waits for; the others are ahead and change nothing on it.
  size_t m_awaited = 0;
  // What the cache keeps whatever its limit: the cover, then the view.
  std::vector<cpu_render::TileKey> m_kept;
};

// `view` are the tiles the map goes to, the nearest to its middle first; `cover` those of its cover, of this level. A
// square with nothing to draw in it, neither its tile nor any coarser one, is empty: the cover's tile for it comes
// first.
TilePlan GetTilePlan(std::vector<cpu_render::TileKey> const & view, std::vector<cpu_render::TileKey> const & cover,
                     int coverZoom, TileStep step, std::function<bool(cpu_render::TileKey const &)> const & isRendered);
}  // namespace wearable
