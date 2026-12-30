#pragma once

#include "testing/testing.hpp"

#include "routing/cross_mwm_connector_serialization.hpp"

#include "platform/platform.hpp"

#include "coding/file_writer.hpp"
#include "coding/files_container.hpp"
#include "coding/internal/file_data.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"

#include "defines.hpp"

#include <string>
#include <vector>

// The other ways of a route on the small test map, by the core (other_ways_tests.cpp) and as both watches' bridges pass
// them (watch_bridge_tests.mm, wear_bridge_tests.cpp).
namespace other_ways_cases
{
std::string const kCountry = "Belarus_Minsk Region";

// Minsk's middle as the one map a router needs.
class MapFile
{
public:
  MapFile() : m_path(base::JoinPath(GetPlatform().TmpDir(), kCountry + DATA_FILE_EXTENSION))
  {
    TEST(base::CopyFileX(base::JoinPath(GetPlatform().ResourcesDir(), "minsk-pass.mwm"), m_path), ());
    // No roads to other maps: this old map does not tell it.
    routing::CrossMwmConnectorBuilderEx<base::GeoObjectId> transitions;
    FilesContainerW container(m_path, FileWriter::OP_WRITE_EXISTING);
    auto const writer = container.GetWriter(CROSS_MWM_FILE_TAG);
    transitions.Serialize(*writer);
  }
  ~MapFile() { base::DeleteFileX(m_path); }

  std::string const & GetPath() const { return m_path; }

private:
  std::string const m_path;
};

// Two good other ways between the ends.
m2::PointD const kFrom = mercator::FromLatLon(53.9053, 27.548326);
m2::PointD const kTo = mercator::FromLatLon(53.89088, 27.556112);
m2::PointD const kStop = mercator::FromLatLon(53.89732, 27.5601);

struct Way
{
  std::vector<m2::PointD> m_line;
  std::vector<std::vector<m2::PointD>> m_ownParts;
  int m_moreMinutes = 0;
};

// A watch's router: bool Build(bool isRuler), bool MayHaveOtherWays(), bool FindOtherWay(), std::vector<Way>
// GetOtherWays(), void Choose(size_t), void Clear(), void PutAside(), void TakeBack(), std::vector<m2::PointD>
// GetRoute(), double GetSeconds().
template <typename Router>
void Test(std::string const & who, Router && router)
{
  TEST(!router.MayHaveOtherWays() && !router.FindOtherWay() && router.GetOtherWays().empty(), (who, "No route"));
  TEST(router.Build(true /* isRuler */), (who));
  TEST(!router.MayHaveOtherWays() && !router.FindOtherWay(), (who, "Straight lines"));

  TEST(router.Build(false /* isRuler */), (who));
  TEST(router.MayHaveOtherWays(), (who));
  auto const route = router.GetRoute();
  double const seconds = router.GetSeconds();
  TEST(router.GetOtherWays().empty(), (who, "Not before asked"));
  TEST(router.FindOtherWay(), (who));
  TEST_EQUAL(router.GetOtherWays().size(), 1, (who));
  TEST(router.FindOtherWay(), (who));
  TEST(!router.FindOtherWay(), (who, "Two at most"));
  auto const ways = router.GetOtherWays();
  TEST_EQUAL(ways.size(), 2, (who));
  for (auto const & way : ways)
  {
    TEST_GREATER(way.m_line.size(), 2, (who));
    TEST(!way.m_ownParts.empty() && way.m_ownParts[0].size() > 1, (who));
  }

  router.Choose(1);
  TEST_EQUAL(router.GetRoute(), ways[1].m_line, (who));
  auto const swapped = router.GetOtherWays();
  TEST_EQUAL(swapped[0].m_line, ways[0].m_line, (who));
  TEST_EQUAL(swapped[1].m_line, route, (who));
  TEST_EQUAL(swapped[1].m_moreMinutes, -ways[1].m_moreMinutes, (who));
  router.Choose(1);
  TEST_EQUAL(router.GetRoute(), route, (who));
  TEST_EQUAL(router.GetSeconds(), seconds, (who));

  // Asked for again after another route did not come; those found went with it.
  router.PutAside();
  TEST(!router.MayHaveOtherWays(), (who));
  router.TakeBack();
  TEST(router.MayHaveOtherWays() && router.GetOtherWays().empty(), (who));
  TEST(router.FindOtherWay(), (who));
  TEST_EQUAL(router.GetOtherWays()[0].m_line, ways[0].m_line, (who));
  router.Clear();
  TEST(router.GetOtherWays().empty() && router.MayHaveOtherWays(), (who));
}
}  // namespace other_ways_cases
