#include "testing/testing.hpp"

#include "wearable/activity_journal.hpp"

#include <cmath>
#include <filesystem>

#include <unistd.h>
#include <fstream>
#include <iterator>
#include <limits>

namespace activity_journal_tests
{
using namespace wearable;
using namespace wearable::activity_journal;

std::string TempPath(std::string const & name)
{
  auto const path =
      std::filesystem::temp_directory_path() / ("wearable_" + std::to_string(getpid()) + "_" + name + ".journal");
  std::filesystem::remove(path);
  return path.string();
}

std::vector<uint8_t> Bytes(std::string const & path)
{
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void WriteBytes(std::string const & path, std::vector<uint8_t> const & bytes)
{
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  file.write(reinterpret_cast<char const *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

Header MakeHeader()
{
  Header header;
  header.m_kind = WorkoutKind::Ride;
  header.m_vehicle = routing::VehicleType::Pedestrian;
  header.m_autoPause = true;
  header.m_isFree = false;
  header.m_waitsForRoute = true;
  header.m_wallStartMs = 1'766'000'000'000;
  header.m_lapUnitMeters = 1000;
  header.m_distanceFilterMeters = 5;
  header.m_routeId = "Trail «Ridge»";
  return header;
}

Fix MakeFix(double lat, double lon)
{
  Fix fix;
  fix.m_lat = lat;
  fix.m_lon = lon;
  fix.m_altitude = 412.5;
  fix.m_horizontalAccuracy = 4.3;
  fix.m_verticalAccuracy = 6.1;
  fix.m_speed = 1.37;
  fix.m_speedAccuracy = 0.42;
  fix.m_course = 271.25;
  fix.m_demAltitude = 409;
  return fix;
}

std::vector<Record> AllTypes()
{
  Fix unknown;
  unknown.m_lat = -33.8688197;
  unknown.m_lon = 151.2092955;
  Fix saturated = MakeFix(89.9999999, -179.9999999);
  saturated.m_horizontalAccuracy = 1e6;
  saturated.m_speed = 1e4;
  saturated.m_demAltitude = -1e6;
  return {
      {0, MakeFix(53.9045398, 27.5615244)},
      {1000, unknown},
      {2000, saturated},
      {2500, HeartRate{142.3}},
      {3000, Pressure{98'765.4}},
      {3500, UserAction::ManualPause},
      {4000, UserAction::ManualResume},
      {4500, UserAction::Lap},
      {5000, Plan{20}},
      {5500, Plan{20, true /* isResting */}},
      {5700, Motion{true /* isStill */}},
      {5800, Motion{}},
      {6000, Anchor{1'766'000'006'000, false}},
      {7000, Anchor{1'766'000'900'000, true}},
      {7500, Shown{614.25}},
      {8000, UserAction::End},
  };
}

// Writes the records and returns what the writer said it wrote.
std::vector<Record> WriteJournal(std::string const & path, std::vector<Record> const & records)
{
  auto writer = Writer::Create(path, MakeHeader());
  TEST(writer, ());
  std::vector<Record> written;
  for (auto const & record : records)
    written.push_back(writer->Append(record));
  writer->Flush();
  return written;
}

UNIT_TEST(ActivityJournal_RoundTrip)
{
  auto const path = TempPath("round_trip");
  auto const records = AllTypes();
  auto const written = WriteJournal(path, records);

  auto const contents = Read(path);
  TEST(contents, ());
  TEST_EQUAL(contents->m_header, MakeHeader(), ());
  TEST(!contents->m_hasTornTail, ());
  TEST_EQUAL(contents->m_validBytes, Bytes(path).size(), ());
  TEST_EQUAL(contents->m_records, written, ());
  for (size_t i = 0; i < written.size(); ++i)
    TEST_EQUAL(Quantize(records[i]), written[i], (i));

  auto const & fix = std::get<Fix>(written[0].m_data);
  TEST_ALMOST_EQUAL_ABS(fix.m_lat, 53.9045398, 1e-7, ());
  TEST_ALMOST_EQUAL_ABS(*fix.m_horizontalAccuracy, 4.3, 0.05, ());
  TEST_ALMOST_EQUAL_ABS(*fix.m_speed, 1.37, 0.005, ());
  TEST_ALMOST_EQUAL_ABS(*fix.m_course, 271.25, 0.005, ());

  auto const & unknown = std::get<Fix>(written[1].m_data);
  TEST(!unknown.m_altitude && !unknown.m_horizontalAccuracy && !unknown.m_verticalAccuracy, ());
  TEST(!unknown.m_speed && !unknown.m_speedAccuracy && !unknown.m_course, ());
  TEST(!unknown.m_demAltitude, ());

  // Saturated one below the unknown value: still a value.
  auto const & saturated = std::get<Fix>(written[2].m_data);
  TEST_ALMOST_EQUAL_ABS(*saturated.m_horizontalAccuracy, 6553.4, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(*saturated.m_speed, 655.34, 1e-9, ());
  TEST_EQUAL(*saturated.m_demAltitude, -32767, ());
  TEST_ALMOST_EQUAL_ABS(saturated.m_lat, 89.9999999, 1e-7, ());

  TEST_ALMOST_EQUAL_ABS(std::get<HeartRate>(written[3].m_data).m_bpm, 142.3, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(std::get<Pressure>(written[4].m_data).m_pascals, 98'765.4, 1e-6, ());
  TEST(std::get<Plan>(written[9].m_data).m_isResting, ());
  TEST_EQUAL(std::get<Motion>(written[10].m_data).m_isStill, std::optional<bool>(true), ());
  // Its updates stopped: not known.
  TEST(!std::get<Motion>(written[11].m_data).m_isStill, ());
  TEST(std::get<Anchor>(written[13].m_data).m_isRelaunch, ());
  std::filesystem::remove(path);
}

UNIT_TEST(ActivityJournal_RecordSizes)
{
  auto const path = TempPath("sizes");
  auto writer = Writer::Create(path, MakeHeader());
  auto const headerBytes = Bytes(path).size();
  // The header is on the disk at once.
  TEST_EQUAL(headerBytes, 26 + MakeHeader().m_routeId.size(), ());
  std::vector<size_t> const sizes = {31, 31, 31, 8, 10, 7, 7, 7, 9, 9, 7, 7, 15, 15, 14, 7};
  auto const records = AllTypes();
  size_t expected = headerBytes;
  for (size_t i = 0; i < records.size(); ++i)
  {
    writer->Append(records[i]);
    writer->Flush();
    expected += sizes[i];
    TEST_EQUAL(Bytes(path).size(), expected, (i));
  }
  std::filesystem::remove(path);
}

// Cut at every byte of the last two records: the whole ones come back, never a throw.
// Review 2 P2: each record is in the file at once, before any sync: a killed process loses none.
UNIT_TEST(ActivityJournal_WrittenAtOnce)
{
  auto const path = TempPath("at_once");
  auto writer = Writer::Create(path, MakeHeader());
  auto const records = AllTypes();
  std::vector<Record> written;
  for (auto const & record : records)
  {
    written.push_back(writer->Append(record));
    auto const contents = Read(path);
    TEST(contents, ());
    TEST_EQUAL(contents->m_records, written, ());
  }
  TEST(!writer->HasFailed(), ());
  writer.reset();
  std::filesystem::remove(path);
}

UNIT_TEST(ActivityJournal_TornTail)
{
  auto const path = TempPath("torn");
  auto const written = WriteJournal(path, AllTypes());
  auto const full = Bytes(path);
  // The last two records: a Shown of 14 bytes and an End of 7.
  size_t const lastTwo = full.size() - 21;
  for (size_t size = lastTwo; size < full.size(); ++size)
  {
    WriteBytes(path, {full.begin(), full.begin() + size});
    auto const contents = Read(path);
    TEST(contents, (size));
    size_t const whole = size < lastTwo + 14 ? written.size() - 2 : written.size() - 1;
    TEST_EQUAL(contents->m_records.size(), whole, (size));
    TEST_EQUAL(contents->m_records, std::vector<Record>(written.begin(), written.begin() + whole), (size));
    TEST_EQUAL(contents->m_validBytes, whole == written.size() - 2 ? lastTwo : lastTwo + 14, (size));
    TEST_EQUAL(contents->m_hasTornTail, size != contents->m_validBytes, (size));
  }
  std::filesystem::remove(path);
}

UNIT_TEST(ActivityJournal_ZeroTail)
{
  auto const path = TempPath("zero");
  auto const written = WriteJournal(path, AllTypes());
  auto bytes = Bytes(path);
  auto const validBytes = bytes.size();
  // A file system may leave zeroes where the last write did not land.
  bytes.resize(bytes.size() + 4096, 0);
  WriteBytes(path, bytes);
  auto const contents = Read(path);
  TEST(contents, ());
  TEST_EQUAL(contents->m_records, written, ());
  TEST_EQUAL(contents->m_validBytes, validBytes, ());
  TEST(contents->m_hasTornTail, ());
  std::filesystem::remove(path);
}

// A plan of the first journals, before the rest was added to it: no rest.
UNIT_TEST(ActivityJournal_ShortPlan)
{
  auto const path = TempPath("short_plan");
  WriteJournal(path, {{0, HeartRate{100}}});
  auto bytes = Bytes(path);
  // Type 5 (Plan) at 500 ms with 20 m in decimeters.
  std::vector<uint8_t> const old = {2, 5, 0xF4, 0x01, 0, 0, 200, 0};
  bytes.insert(bytes.end(), old.begin(), old.end());
  WriteBytes(path, bytes);
  auto const contents = Read(path);
  TEST(contents, ());
  TEST_EQUAL(contents->m_records.size(), 2, ());
  TEST_EQUAL(contents->m_records[1], (Record{500, Plan{20, false}}), ());
  std::filesystem::remove(path);
}

// Review 2 R3-8: a reader from before the map's slope was dropped wants 25 bytes of a position and reads the 25th as
// the slope, 0xFF for none: a downgraded app still recovers a workout of today's journal with its way.
UNIT_TEST(ActivityJournal_FixReadByOlderReader)
{
  auto const path = TempPath("older_reader");
  WriteJournal(path, {{1000, MakeFix(53.9045398, 27.5615244)}});
  auto const bytes = Bytes(path);
  size_t const record = 26 + MakeHeader().m_routeId.size();
  TEST_EQUAL(bytes.size(), record + 6 + 25, ());
  // The payload's size and the type (1, a position), as the older reader checks them.
  TEST_EQUAL(bytes[record], 25, ());
  TEST_EQUAL(bytes[record + 1], 1, ());
  TEST_EQUAL(bytes[record + 6 + 24], 0xFF, ());
  std::filesystem::remove(path);
}

// D-C: the temperature follows a pressure only when the watch measures one; without it the record is as before (4
// bytes), and a reader that knows only the pressure reads it from the longer record.
UNIT_TEST(ActivityJournal_PressureWithTemperature)
{
  auto const path = TempPath("pressure");
  auto const written = WriteJournal(
      path, {{1000, Pressure{101'325.04}}, {2000, Pressure{90'000, 12.345}}, {3000, Pressure{90'000, -41}}});
  auto const bytes = Bytes(path);
  size_t const record = 26 + MakeHeader().m_routeId.size();
  TEST_EQUAL(bytes.size(), record + 10 + 12 + 12, ());
  TEST_EQUAL(bytes[record], 4, ());
  TEST_EQUAL(bytes[record + 10], 6, ());
  // The pressure's first four bytes as before: 90'000 Pa in tenths.
  TEST_EQUAL(bytes[record + 10 + 6] | (bytes[record + 10 + 7] << 8) | (bytes[record + 10 + 8] << 16), 900'000, ());

  TEST_EQUAL(written[0], (Record{1000, Pressure{101'325, std::nullopt}}), ());
  TEST_ALMOST_EQUAL_ABS(*std::get<Pressure>(written[1].m_data).m_celsius, 12.35, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(*std::get<Pressure>(written[2].m_data).m_celsius, -41.0, 1e-9, ());
  auto const contents = Read(path);
  TEST(contents, ());
  TEST_EQUAL(contents->m_records, written, ());
  std::filesystem::remove(path);
}

// Review 8 P1-2: the terrain read for a position, named by its coordinates as a position's are kept.
UNIT_TEST(ActivityJournal_Terrain)
{
  auto const path = TempPath("terrain");
  auto const written = WriteJournal(path, {{1000, Terrain{46.6212345678, 14.3012345678, 1523.6}}});
  TEST_EQUAL(Bytes(path).size(), 26 + MakeHeader().m_routeId.size() + 6 + 10, ());
  auto const & terrain = std::get<Terrain>(written[0].m_data);
  TEST_ALMOST_EQUAL_ABS(terrain.m_lat, 46.6212346, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(terrain.m_lon, 14.3012346, 1e-9, ());
  TEST_EQUAL(terrain.m_meters, 1524, ());
  TEST_EQUAL(Read(path)->m_records, written, ());
  std::filesystem::remove(path);
}

UNIT_TEST(ActivityJournal_Batch)
{
  auto const path = TempPath("batch");
  auto const written = WriteJournal(path, {{1000, Batch{5}}});
  TEST_EQUAL(std::get<Batch>(written[0].m_data).m_positions, 5, ());
  TEST_EQUAL(Read(path)->m_records, written, ());
  std::filesystem::remove(path);
}

// A mark goes to the disk at once, as the user's other actions.
UNIT_TEST(ActivityJournal_Mark)
{
  auto const path = TempPath("mark");
  auto const written = WriteJournal(path, {{1000, Mark{46.6212345678, 14.3012345678, 3}}});
  TEST_EQUAL(Bytes(path).size(), 26 + MakeHeader().m_routeId.size() + 6 + 10, ());
  auto const & mark = std::get<Mark>(written[0].m_data);
  TEST_ALMOST_EQUAL_ABS(mark.m_lat, 46.6212346, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(mark.m_lon, 14.3012346, 1e-9, ());
  TEST_EQUAL(written[0], (Record{1000, Mark{mark.m_lat, mark.m_lon, 3}}), ());
  TEST_EQUAL(Read(path)->m_records, written, ());
  // One without a position: a byte more.
  auto const waiting = WriteJournal(path, {{1000, Mark{0, 0, 3, true}}});
  TEST_EQUAL(Bytes(path).size(), 26 + MakeHeader().m_routeId.size() + 6 + 11, ());
  TEST_EQUAL(waiting[0], (Record{1000, Mark{0, 0, 3, true}}), ());
  TEST_EQUAL(Read(path)->m_records, waiting, ());
  auto const writer = Writer::Create(path, MakeHeader());
  TEST(writer->IsFlushDue(written[0]), ());
  TEST(!writer->IsFlushDue({1000, HeartRate{100}}), ());
  std::filesystem::remove(path);
}

UNIT_TEST(ActivityJournal_UnknownTypeSkipped)
{
  auto const path = TempPath("unknown_type");
  auto const written = WriteJournal(path, {{0, HeartRate{100}}, {1000, HeartRate{110}}});
  auto bytes = Bytes(path);
  // A later version's record of type 200 between the two.
  std::vector<uint8_t> const later = {3, 200, 0xF4, 0x01, 0, 0, 1, 2, 3};
  bytes.insert(bytes.end() - 8, later.begin(), later.end());
  WriteBytes(path, bytes);
  auto const contents = Read(path);
  TEST(contents, ());
  TEST_EQUAL(contents->m_records, written, ());
  TEST(!contents->m_hasTornTail, ());
  std::filesystem::remove(path);
}

UNIT_TEST(ActivityJournal_Header)
{
  auto const path = TempPath("header");
  auto const written = WriteJournal(path, {{0, HeartRate{100}}});
  auto const bytes = Bytes(path);

  TEST(!Read(TempPath("missing")), ());

  auto wrongMagic = bytes;
  wrongMagic[0] = 'X';
  TEST(!Parse(wrongMagic), ());

  auto later = bytes;
  later[4] = kVersion + 1;
  TEST(!Parse(later), ());

  // The kind at byte 7: the retired hike (1) reads as a walk, the retired drive (3) is no journal.
  TEST_EQUAL(bytes[7], static_cast<uint8_t>(WorkoutKind::Ride), ());
  auto hike = bytes;
  hike[7] = 1;
  TEST_EQUAL(Parse(hike)->m_header.m_kind, WorkoutKind::Walk, ());
  auto drive = bytes;
  drive[7] = 3;
  TEST(!Parse(drive), ());

  // Cut inside the header: made as the app was killed.
  TEST(!Parse({bytes.begin(), bytes.begin() + 20}), ());
  TEST(!Parse({bytes.begin(), bytes.begin() + 30}), ());

  // A journal of the test builds that had a load (a float after the route id, in the header's size) reads as any
  // longer header does: the float skipped.
  auto withLoad = bytes;
  size_t const loadAt = 26 + MakeHeader().m_routeId.size();
  float const load = 15;
  withLoad.insert(withLoad.begin() + loadAt, reinterpret_cast<uint8_t const *>(&load),
                  reinterpret_cast<uint8_t const *>(&load) + sizeof(load));
  withLoad[5] = static_cast<uint8_t>((bytes[5] | (bytes[6] << 8)) + sizeof(load));
  auto const loaded = Parse(withLoad);
  TEST(loaded, ());
  TEST_EQUAL(loaded->m_header, MakeHeader(), ());
  TEST_EQUAL(loaded->m_records, written, ());

  // A later version's longer header: its fields skipped by the header's size.
  auto longer = bytes;
  size_t const headerSize = bytes[5] | (bytes[6] << 8);
  longer.insert(longer.begin() + headerSize, {7, 7, 7});
  longer[5] = static_cast<uint8_t>(headerSize + 3);
  auto const contents = Parse(longer);
  TEST(contents, ());
  TEST_EQUAL(contents->m_header, MakeHeader(), ());
  TEST_EQUAL(contents->m_records, written, ());

  // The header alone: a workout killed before its first record.
  auto const empty = Parse({bytes.begin(), bytes.begin() + headerSize});
  TEST(empty && empty->m_records.empty() && !empty->m_hasTornTail, ());
  std::filesystem::remove(path);
}

UNIT_TEST(ActivityJournal_ReopenAfterTornTail)
{
  auto const path = TempPath("reopen");
  auto written = WriteJournal(path, AllTypes());
  auto const bytes = Bytes(path);
  WriteBytes(path, {bytes.begin(), bytes.end() - 3});
  auto const contents = Read(path);
  TEST(contents && contents->m_hasTornTail, ());

  auto writer = Writer::Reopen(path, contents->m_validBytes);
  TEST(writer, ());
  written.pop_back();
  written.push_back(writer->Append({9000, Anchor{1'766'000'999'000, true}}));
  written.push_back(writer->Append({9500, HeartRate{90}}));
  writer->Flush();
  writer.reset();

  auto const reread = Read(path);
  TEST(reread, ());
  TEST(!reread->m_hasTornTail, ());
  TEST_EQUAL(reread->m_records, written, ());
  std::filesystem::remove(path);
}

UNIT_TEST(ActivityJournal_FlushDue)
{
  auto const path = TempPath("flush");
  auto writer = Writer::Create(path, MakeHeader());
  Record const fix{1000, MakeFix(53.9, 27.5)};
  TEST(!writer->IsFlushDue(fix), ());
  TEST(writer->IsFlushDue({1000, UserAction::Lap}), ());
  TEST(writer->IsFlushDue({1000, Anchor{0, false}}), ());
  TEST(writer->IsFlushDue({kFlushIntervalMs, MakeFix(53.9, 27.5)}), ());
  writer->Append({kFlushIntervalMs, MakeFix(53.9, 27.5)});
  writer->Flush();
  TEST(!writer->IsFlushDue({2 * kFlushIntervalMs - 1, MakeFix(53.9, 27.5)}), ());
  TEST(writer->IsFlushDue({2 * kFlushIntervalMs, MakeFix(53.9, 27.5)}), ());

  // Records are in the file at once; the flush only syncs them, and is due again after the interval.
  auto const before = Bytes(path).size();
  writer->Append({kFlushIntervalMs + 1000, HeartRate{120}});
  TEST_EQUAL(Bytes(path).size(), before + 8, ());
  TEST(!writer->IsIntervalDue(2 * kFlushIntervalMs - 1), ());
  TEST(writer->IsIntervalDue(2 * kFlushIntervalMs), ());
  writer->Flush(true /* waits */);
  TEST(!writer->IsIntervalDue(3 * kFlushIntervalMs), ());
  TEST_EQUAL(Bytes(path).size(), before + 8, ());
  std::filesystem::remove(path);
}

// 8 h at 1 Hz with the heart rate each 5 s and an anchor each 30 s.
UNIT_TEST(ActivityJournal_EightHoursUnderOneMegabyte)
{
  auto const path = TempPath("eight_hours");
  auto writer = Writer::Create(path, MakeHeader());
  uint32_t constexpr kSeconds = 8 * 3600;
  for (uint32_t s = 0; s < kSeconds; ++s)
  {
    uint32_t const t = s * 1000;
    Record const record{t, MakeFix(53.9 + s * 1e-5, 27.5)};
    writer->Append(record);
    if (s % 5 == 0)
      writer->Append({t, HeartRate{130}});
    if (writer->IsFlushDue(record))
    {
      writer->Append({t, Anchor{1'766'000'000'000 + t, false}});
      writer->Flush();
    }
  }
  writer.reset();
  auto const size = Bytes(path).size();
  TEST_LESS(size, 1'000'000, ());
  auto const contents = Read(path);
  TEST(contents, ());
  TEST_GREATER(contents->m_records.size(), kSeconds, ());
  std::filesystem::remove(path);
}
}  // namespace activity_journal_tests
