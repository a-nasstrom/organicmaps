#include "wearable/route_builder.hpp"

#include "routing/checkpoints.hpp"
#include "routing/index_router.hpp"
#include "routing/routing_settings.hpp"

#include "routing_common/num_mwm_id.hpp"

#include "storage/country_info_getter.hpp"
#include "storage/country_tree.hpp"

#include "traffic/traffic_cache.hpp"

#include "indexer/data_source.hpp"

#include "platform/country_file.hpp"
#include "platform/platform.hpp"

#include "geometry/mercator.hpp"

#include "base/logging.hpp"

#include "defines.hpp"

namespace wearable
{
using namespace routing;

namespace
{
// As storage::MakeNumMwmTree, which would link the whole Storage with its downloader.
std::unique_ptr<m4::Tree<NumMwmId>> MakeNumMwmTree(NumMwmIds const & numMwmIds,
                                                   storage::CountryInfoGetter const & countryInfo)
{
  auto tree = std::make_unique<m4::Tree<NumMwmId>>();
  numMwmIds.ForEachId([&](NumMwmId id)
  {
    mercator::ForEachRectWrapped(countryInfo.GetLimitRectForLeaf(numMwmIds.GetFile(id).GetName()),
                                 [&](m2::RectD const & rect) { tree->Add(id, rect); });
  });
  return tree;
}
}  // namespace

RouteBuilder::RouteBuilder(DataSource & dataSource)
  : m_dataSource(dataSource)
  , m_traffic(std::make_unique<traffic::TrafficCache>())
{}

RouteBuilder::~RouteBuilder() = default;

void RouteBuilder::SetCountries(std::vector<std::string> countries)
{
  if (countries == m_countries)
    return;
  m_countries = std::move(countries);
  m_router.reset();
}

void RouteBuilder::LoadCountries()
{
  if (m_countryInfo)
    return;
  m_countryInfo = storage::CountryInfoReader::CreateCountryInfoGetter(GetPlatform());
  m_countryTree = std::make_unique<storage::CountryTree>();
  storage::CountriesInfo countriesInfo;
  storage::LoadCountriesFromFile(COUNTRIES_FILE, *m_countryTree, countriesInfo);
}

std::unique_ptr<IndexRouter> RouteBuilder::MakeRouter(VehicleType type) const
{
  auto numMwmIds = std::make_shared<NumMwmIds>();
  for (auto const & country : m_countries)
  {
    platform::CountryFile const file(country);
    if (m_dataSource.GetMwmIdByCountryFile(file).IsAlive())
      numMwmIds->RegisterFile(file);
  }

  auto const & info = *m_countryInfo;
  auto const & tree = *m_countryTree;
  // Vehicle models depend on the country: a region map takes the rules of its country.
  auto const parentGetter = [&tree](std::string const & id) -> std::string
  {
    storage::CountryTree::NodesBufferT nodes;
    tree.Find(id, nodes);
    return nodes.size() == 1 ? nodes[0]->Value().GetParent() : std::string();
  };
  auto const countryFileGetter = [&info](m2::PointD const & p) { return info.GetRegionCountryId(p); };
  auto const countryRectGetter = [&info](std::string const & id) { return info.GetLimitRectForLeaf(id); };

  bool const loadAltitudes = type != VehicleType::Car;
  return std::make_unique<IndexRouter>(type, loadAltitudes, parentGetter, countryFileGetter, countryRectGetter,
                                       numMwmIds, MakeNumMwmTree(*numMwmIds, info), *m_traffic,
                                       m_dataSource);
}

RouterResultCode RouteBuilder::Build(VehicleType type, m2::PointD const & start, m2::PointD const & finish,
                                     std::shared_ptr<Route> & route)
{
  route.reset();
  if (m_countries.empty())
    return RouterResultCode::NeedMoreMaps;

  LoadCountries();
  if (!m_router || m_routerType != type)
  {
    m_router = MakeRouter(type);
    m_routerType = type;
  }

  m_delegate.Reset();
  RoutesResult result("watch", 0 /* routesId */);
  RouterResultCode const code = m_router->CalculateRoute(Checkpoints(start, finish), m2::PointD::Zero(),
                                                         false /* adjustToPrevRoute */, false /* needAlternatives */,
                                                         m_delegate, result);
  if (code != RouterResultCode::NoError || !result.IsValid())
  {
    LOG(LINFO, ("No route", code));
    return code == RouterResultCode::NoError ? RouterResultCode::RouteNotFound : code;
  }
  route = std::make_shared<Route>(result.GetActive());
  route->SetRoutingSettings(GetRoutingSettings(type));
  return code;
}
}  // namespace wearable
