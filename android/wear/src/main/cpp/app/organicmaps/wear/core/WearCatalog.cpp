#include "app/organicmaps/wear/core/WearCatalog.hpp"

#include "app/organicmaps/wear/core/WearPlatform.hpp"

#include <memory>

namespace wear
{
std::mutex & WearCatalog::Mutex()
{
  static std::mutex mutex;
  return mutex;
}

wearable::MapsCatalog & WearCatalog::Get()
{
  static std::unique_ptr<wearable::MapsCatalog> catalog;
  if (!catalog)
    catalog = std::make_unique<wearable::MapsCatalog>(WearPlatform::Instance().Language());
  return *catalog;
}
}  // namespace wear
