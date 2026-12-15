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
jclass g_stringsClass = nullptr;
jmethodID g_localizedTypeMethod = nullptr;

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

JavaVM * GetJavaVM()
{
  return g_vm;
}

JNIEnv * GetAttachedEnv()
{
  JNIEnv * env = nullptr;
  if (!g_vm)
    return nullptr;
  if (g_vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) == JNI_OK)
    return env;
  // Detached when the thread ends: a thread that exits attached aborts the app.
  thread_local struct Attachment
  {
    JNIEnv * m_env = nullptr;
    ~Attachment()
    {
      if (m_env)
        g_vm->DetachCurrentThread();
    }
  } attachment;
  if (g_vm->AttachCurrentThread(&attachment.m_env, nullptr) != JNI_OK)
    return nullptr;
  return attachment.m_env;
}

bool SetJavaVM(JavaVM * vm, JNIEnv * env)
{
  g_vm = vm;
  jclass const strings = env->FindClass("app/organicmaps/wear/core/WearStrings");
  if (!strings)
    return false;
  g_stringsClass = static_cast<jclass>(env->NewGlobalRef(strings));
  env->DeleteLocalRef(strings);
  g_localizedTypeMethod =
      env->GetStaticMethodID(g_stringsClass, "localizedType", "(Ljava/lang/String;)Ljava/lang/String;");
  return g_localizedTypeMethod != nullptr;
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
// As the phone's Utils.getLocalizedFeatureType: from types_strings.xml, the type itself when there is no name.
std::string GetLocalizedTypeName(std::string const & type)
{
  // Also from the search engine's threads, for the types of found places.
  JNIEnv * env = wear::GetAttachedEnv();
  if (!env)
    return type;
  jstring const jType = env->NewStringUTF(type.c_str());
  auto const jName =
      static_cast<jstring>(env->CallStaticObjectMethod(wear::g_stringsClass, wear::g_localizedTypeMethod, jType));
  env->DeleteLocalRef(jType);
  if (!jName)
    return type;
  char const * chars = env->GetStringUTFChars(jName, nullptr);
  std::string name(chars);
  env->ReleaseStringUTFChars(jName, chars);
  env->DeleteLocalRef(jName);
  return name;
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
