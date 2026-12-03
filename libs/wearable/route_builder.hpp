#pragma once

#include "routing/route.hpp"
#include "routing/router_delegate.hpp"
#include "routing/routing_callbacks.hpp"
#include "routing/vehicle_mask.hpp"

#include "geometry/point2d.hpp"

#include <memory>
#include <string>
#include <vector>

class DataSource;

namespace routing
{
class IndexRouter;
}  // namespace routing

namespace storage
{
class CountryInfoGetter;
class CountryTree;
}  // namespace storage

namespace traffic
{
class TrafficCache;
}  // namespace traffic

namespace wearable
{
// Builds routes on the watch with the maps registered in the data source, without the phone.
// Call Build from one thread at a time, off the UI thread: it takes up to seconds. The data source may
// be read by the renderer at the same time. Countries data (borders and the countries tree) is loaded
// on the first build.
class RouteBuilder
{
public:
  explicit RouteBuilder(DataSource & dataSource);
  ~RouteBuilder();

  // Country maps (file names without extension) to route over; call when the registered maps change.
  void SetCountries(std::vector<std::string> countries);

  routing::RouterResultCode Build(routing::VehicleType type, m2::PointD const & start, m2::PointD const & finish,
                                  std::shared_ptr<routing::Route> & route);
  // Stops a build running on another thread; it returns Cancelled.
  void Cancel() { m_delegate.Cancel(); }

private:
  void LoadCountries();
  std::unique_ptr<routing::IndexRouter> MakeRouter(routing::VehicleType type) const;

  DataSource & m_dataSource;
  std::vector<std::string> m_countries;
  std::unique_ptr<storage::CountryInfoGetter> m_countryInfo;
  std::unique_ptr<storage::CountryTree> m_countryTree;
  std::unique_ptr<traffic::TrafficCache> m_traffic;
  std::unique_ptr<routing::IndexRouter> m_router;
  routing::VehicleType m_routerType = routing::VehicleType::Count;
  routing::RouterDelegate m_delegate;
};
}  // namespace wearable
