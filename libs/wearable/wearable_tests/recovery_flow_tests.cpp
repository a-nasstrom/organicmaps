#include "testing/testing.hpp"

#include "wearable/wearable_tests/parity_fixtures.hpp"

#include "wearable/workout_session.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

// The recovery flow of both watches (Navigator.swift, Navigator.kt with Workout.kt) as the core's contract: at a launch
// the journal is recovered or nothing is; the user then answers Continue, Save or Delete. The platform here is a fake
// that does only what both apps do with the core: it keeps the journal at one path, deletes it once a summary is saved
// or the outing is deleted, and is killed without ending the session. Its Health session and screens are not here.
namespace recovery_flow_tests
{
using namespace wearable;
using State = WorkoutSession::State;

double constexpr kMonoStart = 7'000;
int64_t constexpr kWallStart = 1'766'400'000'000;

activity_journal::Fix At(double east)
{
  activity_journal::Fix fix;
  fix.m_lat = 46.62;
  fix.m_lon = 14.30 + east / (111'320.0 * std::cos(46.62 * M_PI / 180));
  fix.m_horizontalAccuracy = 5;
  fix.m_speed = 1.4;
  fix.m_speedAccuracy = 0.3;
  return fix;
}

class FakePlatform
{
public:
  FakePlatform() : m_path(parity::TempPath("recovery_flow.journal")) { std::filesystem::remove(m_path); }
  ~FakePlatform() { std::filesystem::remove(m_path); }

  void Start(double t)
  {
    WorkoutSession::Config config;
    config.m_autoPause = true;
    config.m_isFree = true;
    config.m_distanceFilterMeters = 5;
    m_session = std::make_unique<WorkoutSession>(config, m_path, Mono(t), Wall(t));
  }
  // A walk at 1.4 m/s from `from` to `to`, a position each 2 s, from where the last one left off.
  void Walk(double from, double to)
  {
    for (double t = from; t <= to; t += 2)
    {
      m_east += 2.8;
      m_session->OnFix(Mono(t), At(m_east));
      m_session->Tick(Mono(t), Wall(t));
    }
  }
  // The app killed: the session goes without End, the journal stays as its writer left it.
  void Kill() { m_session.reset(); }
  // A launch: the journal recovered, or nothing adopted.
  bool Launch(double t)
  {
    m_session = WorkoutSession::Recover(m_path, Mono(t), Wall(t));
    return m_session != nullptr;
  }
  void Continue(double t) { m_session->SetPaused(Mono(t), false); }
  WorkoutSession::Summary Save(double t)
  {
    m_session->End(Mono(t), Wall(t));
    auto summary = m_session->GetSummary();
    m_session.reset();
    std::filesystem::remove(m_path);
    return summary;
  }
  void Delete()
  {
    m_session.reset();
    std::filesystem::remove(m_path);
  }

  WorkoutSession & Session() { return *m_session; }
  std::string const & Path() const { return m_path; }

  static double Mono(double t) { return kMonoStart + t; }
  static int64_t Wall(double t) { return kWallStart + std::llround(t * 1000); }

private:
  std::string m_path;
  std::unique_ptr<WorkoutSession> m_session;
  double m_east = 0;
};

UNIT_TEST(RecoveryFlow_NothingToAdopt)
{
  FakePlatform platform;
  // No journal.
  TEST(!platform.Launch(0), ());
  // An empty file, as a kill in the very first write leaves it.
  {
    std::ofstream(platform.Path(), std::ios::binary);
  }
  TEST(!platform.Launch(0), ());
  // A file that is not a journal.
  {
    std::ofstream(platform.Path(), std::ios::binary) << "not a journal at all";
  }
  TEST(!platform.Launch(0), ());
}

UNIT_TEST(RecoveryFlow_Continue)
{
  FakePlatform platform;
  platform.Start(0);
  platform.Walk(0, 300);
  double const before = platform.Session().GetSnapshot(FakePlatform::Mono(300)).m_meters;
  platform.Kill();

  // Relaunched two minutes later: paused since the last record, the way kept, asked what to do.
  TEST(platform.Launch(420), ());
  auto snapshot = platform.Session().GetSnapshot(FakePlatform::Mono(420));
  TEST_EQUAL(snapshot.m_state, State::ManuallyPaused, ());
  TEST_ALMOST_EQUAL_ABS(snapshot.m_meters, before, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(snapshot.m_movingSeconds, 300.0, 2.0, ());

  // Continue: running again, the gap a pause, the way goes on and is journaled after the relaunch too.
  platform.Continue(425);
  platform.Walk(426, 600);
  snapshot = platform.Session().GetSnapshot(FakePlatform::Mono(600));
  TEST_EQUAL(snapshot.m_state, State::Running, ());
  TEST_ALMOST_EQUAL_ABS(snapshot.m_movingSeconds, 300.0 + 175, 3.0, ());
  TEST_GREATER(snapshot.m_meters, before + 200, ());

  // Killed again: both gaps are pauses, nothing lost before the second kill.
  platform.Kill();
  TEST(platform.Launch(700), ());
  TEST_EQUAL(platform.Session().GetState(), State::ManuallyPaused, ());
  platform.Continue(701);
  auto const summary = platform.Save(702);
  TEST_GREATER_OR_EQUAL(summary.m_pauses.size(), 2, (summary));
  TEST_ALMOST_EQUAL_ABS(summary.m_movingSeconds, 300.0 + 175 + 1, 4.0, (summary));
  TEST_ALMOST_EQUAL_ABS(summary.m_totalSeconds, 702.0, 1e-6, ());
  // Saved: the journal is gone, the next launch adopts nothing.
  TEST(!platform.Launch(800), ());
}

UNIT_TEST(RecoveryFlow_Save)
{
  FakePlatform platform;
  platform.Start(0);
  platform.Walk(0, 300);
  platform.Kill();
  TEST(platform.Launch(900), ());
  // Saved at once: the outing ends at the kill (its last record), not at the relaunch ten minutes later.
  auto const summary = platform.Save(905);
  TEST_ALMOST_EQUAL_ABS(summary.m_movingSeconds, 300.0, 2.0, (summary));
  TEST_LESS(summary.m_wallEndMs, FakePlatform::Wall(320), (summary));
  TEST(!platform.Launch(1000), ());
}

UNIT_TEST(RecoveryFlow_Delete)
{
  FakePlatform platform;
  platform.Start(0);
  platform.Walk(0, 120);
  platform.Kill();
  TEST(platform.Launch(200), ());
  platform.Delete();
  TEST(!platform.Launch(300), ());
}

// Killed while saving (End written, the summary not yet kept): the relaunch finds it ended, whole, and saves it.
UNIT_TEST(RecoveryFlow_KilledWhileSaving)
{
  FakePlatform platform;
  platform.Start(0);
  platform.Walk(0, 200);
  platform.Session().End(FakePlatform::Mono(201), FakePlatform::Wall(201));
  platform.Kill();
  TEST(platform.Launch(500), ());
  TEST_EQUAL(platform.Session().GetState(), State::Ended, ());
  auto const summary = platform.Save(500);
  TEST_ALMOST_EQUAL_ABS(summary.m_totalSeconds, 201.0, 1e-6, ());
}
}  // namespace recovery_flow_tests
