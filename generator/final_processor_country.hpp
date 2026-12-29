#pragma once

#include "generator/affiliation.hpp"
#include "generator/final_processor_interface.hpp"

#include <string>
#include <vector>

namespace generator
{
class CountryFinalProcessor : public FinalProcessorIntermediateMwmInterface
{
public:
  CountryFinalProcessor(AffiliationInterfacePtr affiliations, std::string const & temporaryMwmPath,
                        size_t threadsCount);

  void SetCoastlines(std::string const & coastlineGeomFilename, std::string const & worldCoastsFilename)
  {
    m_coastlineGeomFilename = coastlineGeomFilename;
    m_worldCoastsFilename = worldCoastsFilename;
  }
  // The WorldCoasts.mwm which the maps are used with, when it is not from this build.
  void SetReadyWorldCoasts(std::string const & filename) { m_readyWorldCoastsFilename = filename; }
  void SetFakeNodes(std::string const & filename) { m_fakeNodesFilename = filename; }
  void SetMiniRoundabouts(std::string const & filename) { m_miniRoundaboutsFilename = filename; }
  void SetAddrInterpolation(std::string const & filename) { m_addrInterpolFilename = filename; }

  void SetIsolinesDir(std::string const & dir) { m_isolinesPath = dir; }
  void SetAddressesDir(std::string const & dir) { m_addressPath = dir; }

  void SetCityBoundariesFiles(std::string const & collectorFile) { m_boundariesCollectorFile = collectorFile; }

  // FinalProcessorIntermediateMwmInterface overrides:
  void Process() override;

  void ProcessBuildingParts();

private:
  // void Order();
  std::vector<feature::SeaAffiliation::Cell> ReadReadySea() const;
  void ProcessCoastline();
  void ProcessRoundabouts();
  void AddFakeNodes();
  void AddIsolines();
  void AddAddresses();
  void DropProhibitedSpeedCameras();
  // void Finish();

  bool IsCountry(std::string const & filename);

  std::string m_borderPath;
  std::string m_temporaryMwmPath;
  std::string m_intermediateDir;
  std::string m_isolinesPath, m_addressPath;
  std::string m_boundariesCollectorFile;
  std::string m_coastlineGeomFilename;
  std::string m_worldCoastsFilename;
  std::string m_readyWorldCoastsFilename;
  std::string m_fakeNodesFilename;
  std::string m_miniRoundaboutsFilename;
  std::string m_addrInterpolFilename;

  std::string m_hierarchySrcFilename;

  AffiliationInterfacePtr m_affiliations;

  size_t m_threadsCount;
};
}  // namespace generator
