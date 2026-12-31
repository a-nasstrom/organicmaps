#include "wearable/activity_journal.hpp"

#include "base/assert.hpp"
#include "base/logging.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include <thread>

#include <fcntl.h>
#include <unistd.h>

namespace wearable
{
namespace activity_journal
{
namespace
{
char constexpr kMagic[4] = {'O', 'M', 'A', 'J'};
// Up to the route id's size; the route id follows.
size_t constexpr kFixedHeaderSize = 26;
size_t constexpr kRecordPrefixSize = 6;

enum class Type : uint8_t
{
  Invalid = 0,
  Fix,
  HeartRate,
  Pressure,
  User,
  Plan,
  Anchor,
  Motion,
  Progress,
  Shown,
  Terrain,
  Mark,
  Batch,
};

// Read up to here. A 25th byte follows, the map's slope that nothing fills nor reads any more: written unknown (0xFF)
// all the same, as readers before it was dropped want it (review 2 R3-8).
size_t constexpr kFixSize = 24;
size_t constexpr kHeartRateSize = 2;
size_t constexpr kPressureSize = 4;
// With the temperature: 0.01 °C.
size_t constexpr kPressureWithTemperatureSize = 6;
size_t constexpr kUserSize = 1;
size_t constexpr kPlanSize = 2;
size_t constexpr kAnchorSize = 9;
size_t constexpr kMotionSize = 1;
size_t constexpr kProgressSize = 4;
size_t constexpr kShownSize = 8;
size_t constexpr kTerrainSize = 10;
size_t constexpr kMarkSize = 10;
size_t constexpr kMarkWithWaitingSize = 11;
size_t constexpr kBatchSize = 2;

uint8_t constexpr kUnknownU8 = 0xFF;
uint16_t constexpr kUnknownU16 = 0xFFFF;
uint32_t constexpr kUnknownU32 = 0xFFFFFFFF;
int16_t constexpr kUnknownI16 = std::numeric_limits<int16_t>::min();

// Values in units of `scale`, saturated one below the unknown value; negative ones are 0.
template <typename T>
T ToUnsigned(std::optional<double> const & value, double scale, T unknown)
{
  if (!value || std::isnan(*value))
    return unknown;
  double const scaled = std::round(*value * scale);
  if (scaled <= 0)
    return 0;
  if (scaled >= static_cast<double>(unknown) - 1)
    return static_cast<T>(unknown - 1);
  return static_cast<T>(scaled);
}

template <typename T>
std::optional<double> FromUnsigned(T value, double scale, T unknown)
{
  if (value == unknown)
    return {};
  return value / scale;
}

int16_t ToI16(std::optional<double> const & value)
{
  if (!value || std::isnan(*value))
    return kUnknownI16;
  return static_cast<int16_t>(std::clamp(std::round(*value), -32767.0, 32767.0));
}

int32_t ToDegrees(double degrees)
{
  return static_cast<int32_t>(std::clamp(std::round(degrees * 1e7), -1.8e9, 1.8e9));
}

class Encoder
{
public:
  explicit Encoder(std::vector<uint8_t> & bytes) : m_bytes(bytes) {}

  template <typename T>
  void Put(T value)
  {
    static_assert(std::is_trivially_copyable_v<T>);
    uint8_t raw[sizeof(T)];
    std::memcpy(raw, &value, sizeof(T));
    // The format is little-endian, as are the watches' CPUs; the copy keeps it on any.
    if constexpr (std::endian::native == std::endian::big)
      std::reverse(std::begin(raw), std::end(raw));
    m_bytes.insert(m_bytes.end(), std::begin(raw), std::end(raw));
  }

private:
  std::vector<uint8_t> & m_bytes;
};

class Decoder
{
public:
  Decoder(uint8_t const * data, size_t size) : m_data(data), m_size(size) {}

  template <typename T>
  T Get()
  {
    ASSERT_LESS_OR_EQUAL(m_pos + sizeof(T), m_size, ());
    uint8_t raw[sizeof(T)];
    std::memcpy(raw, m_data + m_pos, sizeof(T));
    if constexpr (std::endian::native == std::endian::big)
      std::reverse(std::begin(raw), std::end(raw));
    m_pos += sizeof(T);
    T value;
    std::memcpy(&value, raw, sizeof(T));
    return value;
  }

  size_t GetPos() const { return m_pos; }

private:
  uint8_t const * m_data;
  size_t m_size;
  size_t m_pos = 0;
};

std::vector<uint8_t> EncodeHeader(Header const & header)
{
  std::vector<uint8_t> bytes;
  Encoder e(bytes);
  for (char const c : kMagic)
    e.Put(static_cast<uint8_t>(c));
  e.Put(kVersion);
  auto const routeSize = static_cast<uint16_t>(std::min<size_t>(header.m_routeId.size(), 0xFFFF));
  e.Put(static_cast<uint16_t>(kFixedHeaderSize + routeSize));
  e.Put(static_cast<uint8_t>(header.m_kind));
  e.Put(static_cast<uint8_t>(header.m_vehicle));
  e.Put(static_cast<uint8_t>((header.m_autoPause ? 1 : 0) | (header.m_isFree ? 2 : 0) |
                             (header.m_waitsForRoute ? 4 : 0)));
  e.Put(header.m_wallStartMs);
  e.Put(static_cast<float>(header.m_lapUnitMeters));
  e.Put(ToUnsigned<uint16_t>(header.m_distanceFilterMeters, 10, kUnknownU16));
  e.Put(routeSize);
  bytes.insert(bytes.end(), header.m_routeId.begin(), header.m_routeId.begin() + routeSize);
  return bytes;
}

Type GetType(Record const & record)
{
  return std::visit([](auto const & data)
  {
    using T = std::decay_t<decltype(data)>;
    if constexpr (std::is_same_v<T, Fix>)
      return Type::Fix;
    else if constexpr (std::is_same_v<T, HeartRate>)
      return Type::HeartRate;
    else if constexpr (std::is_same_v<T, Pressure>)
      return Type::Pressure;
    else if constexpr (std::is_same_v<T, UserAction>)
      return Type::User;
    else if constexpr (std::is_same_v<T, Plan>)
      return Type::Plan;
    else if constexpr (std::is_same_v<T, Motion>)
      return Type::Motion;
    else if constexpr (std::is_same_v<T, Progress>)
      return Type::Progress;
    else if constexpr (std::is_same_v<T, Shown>)
      return Type::Shown;
    else if constexpr (std::is_same_v<T, Terrain>)
      return Type::Terrain;
    else if constexpr (std::is_same_v<T, Mark>)
      return Type::Mark;
    else if constexpr (std::is_same_v<T, Batch>)
      return Type::Batch;
    else
      return Type::Anchor;
  }, record.m_data);
}

void EncodeRecord(Record const & record, std::vector<uint8_t> & bytes)
{
  size_t const start = bytes.size();
  Encoder e(bytes);
  e.Put(uint8_t{0});  // The payload's size, set below.
  e.Put(static_cast<uint8_t>(GetType(record)));
  e.Put(record.m_timeMs);
  std::visit([&](auto const & data)
  {
    using T = std::decay_t<decltype(data)>;
    if constexpr (std::is_same_v<T, Fix>)
    {
      e.Put(ToDegrees(data.m_lat));
      e.Put(ToDegrees(data.m_lon));
      e.Put(data.m_altitude ? static_cast<float>(*data.m_altitude) : std::numeric_limits<float>::quiet_NaN());
      e.Put(ToUnsigned<uint16_t>(data.m_horizontalAccuracy, 10, kUnknownU16));
      e.Put(ToUnsigned<uint16_t>(data.m_verticalAccuracy, 10, kUnknownU16));
      e.Put(ToUnsigned<uint16_t>(data.m_speed, 100, kUnknownU16));
      e.Put(ToUnsigned<uint16_t>(data.m_speedAccuracy, 100, kUnknownU16));
      std::optional<double> course = data.m_course;
      if (course)
        course = std::fmod(std::fmod(*course, 360.0) + 360.0, 360.0);
      e.Put(ToUnsigned<uint16_t>(course, 100, kUnknownU16));
      e.Put(ToI16(data.m_demAltitude));
      e.Put(kUnknownU8);
    }
    else if constexpr (std::is_same_v<T, HeartRate>)
    {
      e.Put(ToUnsigned<uint16_t>(data.m_bpm, 10, kUnknownU16));
    }
    else if constexpr (std::is_same_v<T, Pressure>)
    {
      e.Put(ToUnsigned<uint32_t>(data.m_pascals, 10, kUnknownU32));
      if (data.m_celsius && !std::isnan(*data.m_celsius))
        e.Put(static_cast<int16_t>(std::clamp(std::round(*data.m_celsius * 100), -32767.0, 32767.0)));
    }
    else if constexpr (std::is_same_v<T, UserAction>)
    {
      e.Put(static_cast<uint8_t>(data));
    }
    else if constexpr (std::is_same_v<T, Plan>)
    {
      e.Put(ToUnsigned<uint16_t>(data.m_distanceFilterMeters, 10, kUnknownU16));
      // Added after the first journals: a shorter record is a plan without a rest.
      e.Put(static_cast<uint8_t>(data.m_isResting ? 1 : 0));
    }
    else if constexpr (std::is_same_v<T, Motion>)
    {
      e.Put(static_cast<uint8_t>(data.m_isStill ? (*data.m_isStill ? 1 : 0) : kUnknownU8));
    }
    else if constexpr (std::is_same_v<T, Progress>)
    {
      e.Put(ToUnsigned<uint32_t>(data.m_passedMeters, 10, kUnknownU32));
    }
    else if constexpr (std::is_same_v<T, Shown>)
    {
      e.Put(data.m_movingSeconds);
    }
    else if constexpr (std::is_same_v<T, Terrain>)
    {
      e.Put(ToDegrees(data.m_lat));
      e.Put(ToDegrees(data.m_lon));
      e.Put(ToI16(data.m_meters));
    }
    else if constexpr (std::is_same_v<T, Mark>)
    {
      e.Put(ToDegrees(data.m_lat));
      e.Put(ToDegrees(data.m_lon));
      e.Put(ToUnsigned<uint16_t>(data.m_number, 1, kUnknownU16));
      if (data.m_isWaiting)
        e.Put(uint8_t{1});
    }
    else if constexpr (std::is_same_v<T, Batch>)
    {
      e.Put(ToUnsigned<uint16_t>(data.m_positions, 1, kUnknownU16));
    }
    else
    {
      e.Put(data.m_wallMs);
      e.Put(static_cast<uint8_t>(data.m_isRelaunch ? 1 : 0));
    }
  }, record.m_data);
  bytes[start] = static_cast<uint8_t>(bytes.size() - start - kRecordPrefixSize);
}

// The record's payload of `size` bytes; none for an unknown type. Records are the app's own: a known type is
// at least as long as its fields, later versions may only add to them.
std::optional<Record> DecodeRecord(Type type, uint32_t timeMs, uint8_t const * payload, size_t size)
{
  auto const fits = [&](size_t needed)
  {
    ASSERT_GREATER_OR_EQUAL(size, needed, (static_cast<int>(type)));
    return size >= needed;
  };
  Decoder d(payload, size);
  Record record;
  record.m_timeMs = timeMs;
  switch (type)
  {
  case Type::Fix:
  {
    if (!fits(kFixSize))
      return {};
    Fix fix;
    fix.m_lat = d.Get<int32_t>() / 1e7;
    fix.m_lon = d.Get<int32_t>() / 1e7;
    auto const altitude = d.Get<float>();
    if (!std::isnan(altitude))
      fix.m_altitude = altitude;
    fix.m_horizontalAccuracy = FromUnsigned(d.Get<uint16_t>(), 10, kUnknownU16);
    fix.m_verticalAccuracy = FromUnsigned(d.Get<uint16_t>(), 10, kUnknownU16);
    fix.m_speed = FromUnsigned(d.Get<uint16_t>(), 100, kUnknownU16);
    fix.m_speedAccuracy = FromUnsigned(d.Get<uint16_t>(), 100, kUnknownU16);
    fix.m_course = FromUnsigned(d.Get<uint16_t>(), 100, kUnknownU16);
    auto const dem = d.Get<int16_t>();
    if (dem != kUnknownI16)
      fix.m_demAltitude = dem;
    record.m_data = fix;
    return record;
  }
  case Type::HeartRate:
  {
    if (!fits(kHeartRateSize))
      return {};
    auto const bpm = FromUnsigned(d.Get<uint16_t>(), 10, kUnknownU16);
    if (!bpm)
      return {};
    record.m_data = HeartRate{*bpm};
    return record;
  }
  case Type::Pressure:
  {
    if (!fits(kPressureSize))
      return {};
    auto const pascals = FromUnsigned(d.Get<uint32_t>(), 10, kUnknownU32);
    if (!pascals)
      return {};
    Pressure pressure{*pascals, {}};
    if (size >= kPressureWithTemperatureSize)
      pressure.m_celsius = d.Get<int16_t>() / 100.0;
    record.m_data = pressure;
    return record;
  }
  case Type::User:
  {
    if (!fits(kUserSize))
      return {};
    auto const action = d.Get<uint8_t>();
    if (action < static_cast<uint8_t>(UserAction::ManualPause) || action > static_cast<uint8_t>(UserAction::End))
      return {};
    record.m_data = static_cast<UserAction>(action);
    return record;
  }
  case Type::Plan:
  {
    if (!fits(kPlanSize))
      return {};
    Plan plan{FromUnsigned(d.Get<uint16_t>(), 10, kUnknownU16).value_or(0)};
    if (size > kPlanSize)
      plan.m_isResting = d.Get<uint8_t>() != 0;
    record.m_data = plan;
    return record;
  }
  case Type::Anchor:
  {
    if (!fits(kAnchorSize))
      return {};
    Anchor anchor;
    anchor.m_wallMs = d.Get<int64_t>();
    anchor.m_isRelaunch = (d.Get<uint8_t>() & 1) != 0;
    record.m_data = anchor;
    return record;
  }
  case Type::Motion:
  {
    if (!fits(kMotionSize))
      return {};
    auto const value = d.Get<uint8_t>();
    record.m_data = Motion{value <= 1 ? std::optional<bool>(value == 1) : std::nullopt};
    return record;
  }
  case Type::Progress:
  {
    if (!fits(kProgressSize))
      return {};
    record.m_data = Progress{FromUnsigned(d.Get<uint32_t>(), 10, kUnknownU32)};
    return record;
  }
  case Type::Shown:
  {
    if (!fits(kShownSize))
      return {};
    record.m_data = Shown{d.Get<double>()};
    return record;
  }
  case Type::Terrain:
  {
    if (!fits(kTerrainSize))
      return {};
    Terrain terrain;
    terrain.m_lat = d.Get<int32_t>() / 1e7;
    terrain.m_lon = d.Get<int32_t>() / 1e7;
    terrain.m_meters = d.Get<int16_t>();
    record.m_data = terrain;
    return record;
  }
  case Type::Mark:
  {
    if (!fits(kMarkSize))
      return {};
    Mark mark;
    mark.m_lat = d.Get<int32_t>() / 1e7;
    mark.m_lon = d.Get<int32_t>() / 1e7;
    mark.m_number = d.Get<uint16_t>();
    if (size >= kMarkWithWaitingSize)
      mark.m_isWaiting = d.Get<uint8_t>() != 0;
    record.m_data = mark;
    return record;
  }
  case Type::Batch:
  {
    if (!fits(kBatchSize))
      return {};
    record.m_data = Batch{d.Get<uint16_t>()};
    return record;
  }
  case Type::Invalid: break;
  }
  return {};
}

bool WriteAll(int fd, uint8_t const * data, size_t size)
{
  while (size > 0)
  {
    auto const written = ::write(fd, data, size);
    if (written < 0)
    {
      if (errno == EINTR)
        continue;
      return false;
    }
    data += written;
    size -= static_cast<size_t>(written);
  }
  return true;
}

bool Sync(int fd)
{
#ifdef F_FULLFSYNC
  // Apple's fsync leaves the data in the drive's cache; a dead battery loses it.
  if (::fcntl(fd, F_FULLFSYNC) == 0)
    return true;
#endif
  return ::fsync(fd) == 0;
}
}  // namespace

std::optional<Contents> Parse(std::vector<uint8_t> const & bytes)
{
  if (bytes.size() < kFixedHeaderSize || !std::equal(std::begin(kMagic), std::end(kMagic), bytes.begin()))
    return {};
  Decoder d(bytes.data(), bytes.size());
  d.Get<uint32_t>();
  auto const version = d.Get<uint8_t>();
  if (version == 0 || version > kVersion)
  {
    LOG(LWARNING, ("Journal version", version, "is not read by", kVersion));
    return {};
  }
  auto const headerSize = d.Get<uint16_t>();
  Contents contents;
  Header & header = contents.m_header;
  // 1 was the hike, retired: a walk now.
  auto const kind = d.Get<uint8_t>();
  header.m_kind = kind == 1 ? WorkoutKind::Walk : static_cast<WorkoutKind>(kind);
  header.m_vehicle = static_cast<routing::VehicleType>(d.Get<uint8_t>());
  auto const flags = d.Get<uint8_t>();
  header.m_autoPause = (flags & 1) != 0;
  header.m_isFree = (flags & 2) != 0;
  header.m_waitsForRoute = (flags & 4) != 0;
  header.m_wallStartMs = d.Get<int64_t>();
  header.m_lapUnitMeters = d.Get<float>();
  header.m_distanceFilterMeters = FromUnsigned(d.Get<uint16_t>(), 10, kUnknownU16).value_or(0);
  auto const routeSize = d.Get<uint16_t>();
  // The header is written and synced as the file is made: shorter, the file was cut as it was made.
  if (headerSize < kFixedHeaderSize + routeSize || bytes.size() < headerSize || header.m_kind >= WorkoutKind::Count ||
      header.m_vehicle >= routing::VehicleType::Count)
  {
    return {};
  }
  header.m_routeId.assign(bytes.begin() + kFixedHeaderSize, bytes.begin() + kFixedHeaderSize + routeSize);

  size_t pos = headerSize;
  while (pos + kRecordPrefixSize <= bytes.size())
  {
    size_t const size = bytes[pos];
    auto const type = static_cast<Type>(bytes[pos + 1]);
    if (type == Type::Invalid || pos + kRecordPrefixSize + size > bytes.size())
      break;
    Decoder prefix(bytes.data() + pos + 2, 4);
    auto const timeMs = prefix.Get<uint32_t>();
    if (auto record = DecodeRecord(type, timeMs, bytes.data() + pos + kRecordPrefixSize, size))
      contents.m_records.push_back(std::move(*record));
    pos += kRecordPrefixSize + size;
  }
  contents.m_validBytes = pos;
  contents.m_hasTornTail = pos < bytes.size();
  return contents;
}

std::optional<Contents> Read(std::string const & path)
{
  std::ifstream file(path, std::ios::binary);
  if (!file)
    return {};
  std::vector<uint8_t> const bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  return Parse(bytes);
}

Record Quantize(Record const & record)
{
  std::vector<uint8_t> bytes;
  EncodeRecord(record, bytes);
  auto decoded = DecodeRecord(static_cast<Type>(bytes[1]), record.m_timeMs, bytes.data() + kRecordPrefixSize,
                              bytes.size() - kRecordPrefixSize);
  CHECK(decoded, (DebugPrint(record)));
  return *decoded;
}

Writer::Writer(int fd, uint64_t size) : m_fd(fd), m_size(size) {}

Writer::~Writer()
{
  Flush(true /* waits */);
  ::close(m_fd);
}

std::unique_ptr<Writer> Writer::Create(std::string const & path, Header const & header)
{
  int const fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
  if (fd < 0)
  {
    LOG(LWARNING, ("Cannot create the journal", path, errno));
    return nullptr;
  }
  auto const bytes = EncodeHeader(header);
  if (!WriteAll(fd, bytes.data(), bytes.size()) || !Sync(fd))
  {
    LOG(LWARNING, ("Cannot write the journal", path, errno));
    ::close(fd);
    return nullptr;
  }
  return std::unique_ptr<Writer>(new Writer(fd, bytes.size()));
}

std::unique_ptr<Writer> Writer::Reopen(std::string const & path, uint64_t validBytes)
{
  int const fd = ::open(path.c_str(), O_WRONLY | O_CLOEXEC);
  if (fd < 0)
  {
    LOG(LWARNING, ("Cannot open the journal", path, errno));
    return nullptr;
  }
  if (::ftruncate(fd, static_cast<off_t>(validBytes)) != 0 || ::lseek(fd, 0, SEEK_END) < 0)
  {
    LOG(LWARNING, ("Cannot cut the journal", path, errno));
    ::close(fd);
    return nullptr;
  }
  return std::unique_ptr<Writer>(new Writer(fd, validBytes));
}

Record Writer::Append(Record const & record)
{
  std::vector<uint8_t> bytes;
  EncodeRecord(record, bytes);
  auto decoded = DecodeRecord(static_cast<Type>(bytes[1]), record.m_timeMs, bytes.data() + kRecordPrefixSize,
                              bytes.size() - kRecordPrefixSize);
  CHECK(decoded, (DebugPrint(record)));
  m_lastAppendMs = std::max(m_lastAppendMs, record.m_timeMs);
  if (m_hasFailed)
    return *decoded;
  if (!WriteAll(m_fd, bytes.data(), bytes.size()))
  {
    // A half record would make the next ones garbage to a reader: the file ends before it, and is not written on.
    LOG(LWARNING, ("Cannot write the journal", errno));
    if (::ftruncate(m_fd, static_cast<off_t>(m_size)) != 0)
      LOG(LWARNING, ("Cannot cut the journal back", errno));
    m_hasFailed = true;
    return *decoded;
  }
  m_size += bytes.size();
  m_isSynced = false;
  m_isDurable = false;
  return *decoded;
}

bool Writer::IsFlushDue(Record const & record) const
{
  // The platform deletes the route's file right after: a kill then would tell a route not restored.
  if (auto const * progress = std::get_if<Progress>(&record.m_data); progress && !progress->m_passedMeters)
    return true;
  if (std::holds_alternative<UserAction>(record.m_data) || std::holds_alternative<Mark>(record.m_data) ||
      std::holds_alternative<Anchor>(record.m_data))
    return true;
  return record.m_timeMs >= m_lastFlushMs + kFlushIntervalMs;
}

bool Writer::IsIntervalDue(uint32_t timeMs) const
{
  return !m_isSynced && timeMs >= m_lastFlushMs + kFlushIntervalMs;
}

void Writer::Flush(bool waits)
{
  m_lastFlushMs = m_lastAppendMs;
  // Waiting, also for a sync on its thread still under way; not twice (End, then the destructor: review 2 R3-14).
  if (m_hasFailed || (m_isSynced && !waits) || (waits && m_isDurable))
    return;
  m_isSynced = true;
  if (waits)
  {
    m_isDurable = true;
    if (!Sync(m_fd))
      LOG(LWARNING, ("Cannot sync the journal", errno));
    return;
  }
  // A descriptor of its own: the writer may close its one meanwhile.
  int const fd = ::dup(m_fd);
  if (fd < 0)
    return;
  std::thread([fd]
  {
    if (!Sync(fd))
      LOG(LWARNING, ("Cannot sync the journal", errno));
    ::close(fd);
  }).detach();
}

std::string DebugPrint(Header const & header)
{
  std::ostringstream out;
  out << "Header(" << static_cast<int>(header.m_kind) << ", " << static_cast<int>(header.m_vehicle)
      << (header.m_autoPause ? ", auto-pause" : "") << (header.m_isFree ? ", free" : "")
      << (header.m_waitsForRoute ? ", waits for its route" : "") << ", " << header.m_wallStartMs << " ms, laps "
      << header.m_lapUnitMeters << " m, filter " << header.m_distanceFilterMeters << " m, \"" << header.m_routeId
      << "\")";
  return out.str();
}

std::string DebugPrint(UserAction action)
{
  switch (action)
  {
  case UserAction::ManualPause: return "ManualPause";
  case UserAction::ManualResume: return "ManualResume";
  case UserAction::Lap: return "Lap";
  case UserAction::End: return "End";
  }
  return "UserAction(" + std::to_string(static_cast<int>(action)) + ")";
}

std::string DebugPrint(Record const & record)
{
  std::ostringstream out;
  out << "Record(" << record.m_timeMs << " ms, ";
  std::visit([&](auto const & data)
  {
    using T = std::decay_t<decltype(data)>;
    if constexpr (std::is_same_v<T, Fix>)
      out << "Fix " << data.m_lat << ", " << data.m_lon;
    else if constexpr (std::is_same_v<T, HeartRate>)
      out << "HeartRate " << data.m_bpm;
    else if constexpr (std::is_same_v<T, Pressure>)
      out << "Pressure " << data.m_pascals << " " << (data.m_celsius ? std::to_string(*data.m_celsius) : "-") << " C";
    else if constexpr (std::is_same_v<T, UserAction>)
      out << DebugPrint(data);
    else if constexpr (std::is_same_v<T, Plan>)
      out << "Plan " << data.m_distanceFilterMeters << (data.m_isResting ? " resting" : "");
    else if constexpr (std::is_same_v<T, Motion>)
      out << (!data.m_isStill ? "Motion unknown" : (*data.m_isStill ? "Motion still" : "Motion moving"));
    else if constexpr (std::is_same_v<T, Progress>)
      out << "Progress " << (data.m_passedMeters ? std::to_string(*data.m_passedMeters) : "none");
    else if constexpr (std::is_same_v<T, Shown>)
      out << "Shown " << data.m_movingSeconds;
    else if constexpr (std::is_same_v<T, Terrain>)
      out << "Terrain " << data.m_lat << " " << data.m_lon << " " << data.m_meters;
    else if constexpr (std::is_same_v<T, Mark>)
      out << "Mark " << data.m_number << " " << data.m_lat << " " << data.m_lon << (data.m_isWaiting ? " waiting" : "");
    else if constexpr (std::is_same_v<T, Batch>)
      out << "Batch " << data.m_positions;
    else
      out << "Anchor " << data.m_wallMs << (data.m_isRelaunch ? " relaunch" : "");
  }, record.m_data);
  out << ")";
  return out.str();
}
}  // namespace activity_journal
}  // namespace wearable
