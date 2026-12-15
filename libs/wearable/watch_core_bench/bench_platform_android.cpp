// The parts of Platform that the Android app implements over JNI (android/sdk/.../AndroidPlatform.cpp),
// for running watch_core_bench as a plain executable on a Wear OS watch or emulator through adb.

#include "platform/gui_thread.hpp"
#include "platform/http_client.hpp"
#include "platform/locale.hpp"
#include "platform/localization.hpp"
#include "platform/platform.hpp"

#include <memory>
#include <string>

// Threads and languages that the app gets from the JVM.
void AndroidThreadAttachToJVM() {}
void AndroidThreadDetachFromJVM() {}
std::string GetAndroidSystemLanguage()
{
  return "en";
}

namespace platform
{
Locale GetCurrentLocale()
{
  return {"en", "US", "USD", ".", ","};
}

std::unique_ptr<StringCollator> CreateStringCollator(std::string const &)
{
  struct ByteCollator : StringCollator
  {
    bool Less(std::string const & lhs, std::string const & rhs) const override { return lhs < rhs; }
  };
  return std::make_unique<ByteCollator>();
}

std::string GetLocalizedTypeName(std::string const & type)
{
  return type;
}

std::string GetLocalizedString(std::string const & key)
{
  return key;
}

// The bench neither posts to a GUI thread nor downloads.
base::TaskLoop::PushResult GuiThread::Push(Task &&)
{
  return {};
}

base::TaskLoop::PushResult GuiThread::Push(Task const &)
{
  return {};
}

HttpClient::RequestHandle HttpClient::RunHttpRequestAsync(CompletionHandler handler)
{
  handler(Result{});
  return {};
}
}  // namespace platform

std::string Platform::DeviceName() const
{
  return "Wear OS";
}

std::string Platform::DeviceModel() const
{
  return {};
}

std::string Platform::Version() const
{
  return "watch_core_bench";
}

int32_t Platform::IntVersion() const
{
  return 0;
}

Platform::EConnectionType Platform::ConnectionStatus()
{
  return EConnectionType::CONNECTION_NONE;
}

Platform::ChargingStatus Platform::GetChargingStatus()
{
  return ChargingStatus::Unknown;
}

uint8_t Platform::GetBatteryLevel()
{
  return 100;
}

Platform & GetPlatform()
{
  static Platform platform;
  return platform;
}
