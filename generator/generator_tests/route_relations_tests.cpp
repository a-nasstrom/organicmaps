#include "testing/testing.hpp"

#include "generator/generator_tests_support/test_generator.hpp"

#include "indexer/features_offsets_table.hpp"
#include "indexer/route_relation.hpp"

#include "coding/files_container.hpp"

#include "defines.hpp"

#include <map>
#include <string>
#include <vector>

namespace route_relations_tests
{
using TestRawGenerator = generator::tests_support::TestRawGenerator;
using Relation = feature::RouteRelation;
using Ids = std::vector<uint32_t>;

UNIT_CLASS_TEST(TestRawGenerator, RouteRelations)
{
  std::string const mwmName = "Routes";
  BuildFB("./data/test_data/osm/route_relations.osm", mwmName);
  BuildFeatures(mwmName);

  FrozenDataSource dataSource;
  auto const [mwmId, result] = dataSource.RegisterMap(platform::LocalCountryFile::MakeTemporary(GetMwmPath(mwmName)));
  TEST_EQUAL(result, MwmSet::RegResult::Success, ());
  FeaturesLoaderGuard guard(dataSource, mwmId);

  auto const osmIds = feature::FeaturesOffsetsTable::Load(guard.GetContainer(), RELATION_OSMIDS_FILE_TAG);
  TEST_EQUAL(osmIds->size(), 5, ("Neither roads, superroutes nor routes without features"));
  uint32_t const parentIdx = 0, hikingIdx = 1, mtbIdx = 2, bicycleIdx = 3, nordicIdx = 4;
  TEST_EQUAL(osmIds->GetFeatureOffset(parentIdx), 100, ());
  TEST_EQUAL(osmIds->GetFeatureOffset(hikingIdx), 300, ());
  TEST_EQUAL(osmIds->GetFeatureOffset(mtbIdx), 400, ());
  TEST_EQUAL(osmIds->GetFeatureOffset(bicycleIdx), 700, ());
  TEST_EQUAL(osmIds->GetFeatureOffset(nordicIdx), 800, ());

  // Features know their relations.
  std::map<std::string, uint32_t> features;
  std::map<std::string, Ids> relations;
  for (uint32_t i = 0; i < guard.GetNumFeatures(); ++i)
  {
    auto const ft = guard.GetFeatureByIndex(i);
    std::string const name(ft->GetDefaultName());
    features[name] = i;
    auto const & ids = ft->GetRelations();
    relations[name].assign(ids.begin(), ids.end());
    // Relations are after the geometry in a record.
    if (ft->GetGeomType() == feature::GeomType::Line)
    {
      ft->ParseGeometry(FeatureType::BEST_GEOMETRY);
      TEST_EQUAL(ft->GetPointsCount(), 2, (name));
    }
  }
  TEST_EQUAL(relations["A"], Ids(), ());
  TEST_EQUAL(relations["B"], Ids({hikingIdx, mtbIdx}), ());
  TEST_EQUAL(relations["C"], Ids({hikingIdx, bicycleIdx, nordicIdx}), ());
  TEST_EQUAL(relations["Post"], Ids({hikingIdx}), ());

  // Members keep the order of the route, repeated ones too.
  auto const hiking = guard.GetRelation(hikingIdx);
  TEST_EQUAL(hiking.GetMembers(), Ids({features["C"], features["Post"], features["B"], features["C"]}), ());
  TEST(hiking.GetType() == Relation::Type::Hiking, ());
  TEST_EQUAL(hiking.GetDefaultName(), "Pot", ());
  TEST_EQUAL(hiking.GetNetwork(), "lwn", ());
  TEST_EQUAL(hiking.GetRef(), "7", ());
  TEST_EQUAL(hiking.GetColor().GetRGBA(), 0xFF0000FF, ());
  TEST_EQUAL(hiking.GetParam(Relation::OperatorIdx), "PZS", ());
  TEST_EQUAL(hiking.GetParam(Relation::FromIdx), "A", ());
  TEST_EQUAL(hiking.GetParam(Relation::ToIdx), "", ());

  auto const mtb = guard.GetRelation(mtbIdx);
  TEST(mtb.GetType() == Relation::Type::MTB, ());
  TEST_EQUAL(mtb.GetColor().GetRGBA(), 0x102030FF, ("colour is preferred over osmc:symbol"));

  TEST(guard.GetRelation(bicycleIdx).GetType() == Relation::Type::Bicycle, ("The first of several types"));
  TEST(guard.GetRelation(nordicIdx).GetType() == Relation::Type::Foot, ());

  auto const parent = guard.GetRelation(parentIdx);
  TEST(parent.GetMembers().empty(), ());
  TEST_EQUAL(parent.GetRef(), "E7", ());
  TEST(parent.GetColor() == Relation::kEmptyColor, ());
}
}  // namespace route_relations_tests
