#include "app/organicmaps/wear/core/WearPlatform.hpp"

#include "platform/gui_thread.hpp"
#include "platform/http_client.hpp"
#include "platform/locale.hpp"
#include "platform/localization.hpp"

#include "indexer/transliteration_loader.hpp"

#include "base/logging.hpp"

#include <android/log.h>

#include <memory>

namespace wear
{
namespace
{
JavaVM * g_vm = nullptr;

void LogToLogcat(base::LogLevel level, base::SrcPoint const & src, std::string const & message)
{
  int priority = ANDROID_LOG_INFO;
  switch (level)
  {
  case LDEBUG: priority = ANDROID_LOG_DEBUG; break;
  case LINFO: priority = ANDROID_LOG_INFO; break;
  case LWARNING: priority = ANDROID_LOG_WARN; break;
  case LERROR:
  case LCRITICAL: priority = ANDROID_LOG_ERROR; break;
  case NUM_LOG_LEVELS: break;
  }
  __android_log_print(priority, "OMWearCore", "%s%s", DebugPrint(src).c_str(), message.c_str());
  CHECK_LESS(level, base::g_LogAbortLevel, ("Abort. Log level is too serious", level));
}
}  // namespace

WearPlatform & WearPlatform::Instance()
{
  static WearPlatform platform;
  return platform;
}

void WearPlatform::Initialize(std::string const & apkPath, std::string const & writableDir, std::string const & tmpDir,
                              std::string const & language)
{
  base::SetLogMessageFn(&LogToLogcat);
  m_resourcesDir = apkPath;
  m_writableDir = writableDir;
  m_settingsDir = writableDir;
  m_tmpDir = tmpDir;
  m_language = language;
  LOG(LINFO, ("Resources", m_resourcesDir, "writable", m_writableDir));
  // ICU data is unpacked from the APK; the core's later Init with the resources dir is then a no-op.
  InitTransliterationInstanceWithDefaultDirs();
}

void SetJavaVM(JavaVM * vm)
{
  g_vm = vm;
}
}  // namespace wear

Platform & GetPlatform()
{
  return wear::WearPlatform::Instance();
}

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
  return {};
}

int32_t Platform::IntVersion() const
{
  return 0;
}

// Not asked by the map; downloads (docs/WEARABLES_WEAROS.md, step W2) will tell the real state.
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

// Core threads never call Java: they need not be attached to the VM.
void AndroidThreadAttachToJVM() {}
void AndroidThreadDetachFromJVM() {}

std::string GetAndroidSystemLanguage()
{
  return wear::WearPlatform::Instance().Language();
}

namespace platform
{
Locale GetCurrentLocale()
{
  return {wear::WearPlatform::Instance().Language(), "", "", ".", ","};
}

std::unique_ptr<StringCollator> CreateStringCollator(std::string const &)
{
  struct ByteCollator : StringCollator
  {
    bool Less(std::string const & lhs, std::string const & rhs) const override { return lhs < rhs; }
  };
  return std::make_unique<ByteCollator>();
}

// Place pages and search come later; until then the core's keys are shown as they are.
std::string GetLocalizedTypeName(std::string const & type)
{
  return type;
}

std::string GetLocalizedBrandName(std::string const & brand)
{
  return brand;
}

std::string GetLocalizedString(std::string const & key)
{
  return key;
}

// The core's GUI thread serves downloads only (step W2).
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
