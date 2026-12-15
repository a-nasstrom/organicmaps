#pragma once

#include "wearable/maps_catalog.hpp"

#include <mutex>

namespace wear
{
// The one maps catalog of the app, for the map (the regions, the missing map) on its render thread and for the
// downloads on theirs: its tree and names are read once. Created on the first use, in the platform's language.
class WearCatalog
{
public:
  template <typename Fn>
  static auto With(Fn && fn)
  {
    std::lock_guard lock(Mutex());
    return fn(Get());
  }

private:
  static std::mutex & Mutex();
  static wearable::MapsCatalog & Get();
};
}  // namespace wear
