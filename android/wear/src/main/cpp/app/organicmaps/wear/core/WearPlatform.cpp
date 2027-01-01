#include "app/organicmaps/wear/core/WearPlatform.hpp"

#include "platform/gui_thread.hpp"
#include "platform/http_client.hpp"
#include "platform/locale.hpp"
#include "platform/localization.hpp"
#include "platform/preferred_languages.hpp"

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
jmethodID g_localizedStringMethod = nullptr;
jmethodID g_numberSeparatorsMethod = nullptr;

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
                              std::string const & languageTag)
{
  base::SetLogMessageFn(&LogToLogcat);
  m_resourcesDir = apkPath;
  m_writableDir = writableDir;
  m_settingsDir = writableDir;
  m_tmpDir = tmpDir;
  m_language = languages::GetTwine(languageTag);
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
  g_localizedStringMethod =
      env->GetStaticMethodID(g_stringsClass, "localizedString", "(Ljava/lang/String;)Ljava/lang/String;");
  g_numberSeparatorsMethod =
      env->GetStaticMethodID(g_stringsClass, "numberSeparators", "(Ljava/lang/String;)Ljava/lang/String;");
  return g_localizedTypeMethod && g_localizedStringMethod && g_numberSeparatorsMethod;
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

namespace wear
{
// Of WearStrings.kt, also from the search engine's threads; the argument itself without a VM.
std::string GetJavaString(jmethodID method, std::string const & argument)
{
  JNIEnv * env = GetAttachedEnv();
  if (!env)
    return argument;
  jstring const jArgument = env->NewStringUTF(argument.c_str());
  auto const jResult = static_cast<jstring>(env->CallStaticObjectMethod(g_stringsClass, method, jArgument));
  env->DeleteLocalRef(jArgument);
  if (!jResult)
    return argument;
  char const * chars = env->GetStringUTFChars(jResult, nullptr);
  std::string result(chars);
  env->ReleaseStringUTFChars(jResult, chars);
  env->DeleteLocalRef(jResult);
  return result;
}
}  // namespace wear

namespace platform
{
Locale GetCurrentLocale()
{
  auto const & language = wear::WearPlatform::Instance().Language();
  // The decimal one, then the grouping one in the next line.
  std::string const separators = wear::GetJavaString(wear::g_numberSeparatorsMethod, language);
  auto const decimalSize = separators.find('\n');
  // The core tells languages by the first part only: "zh" of "zh-Hant".
  return {languages::Normalize(language), "", "", separators.substr(0, decimalSize),
          separators.substr(decimalSize + 1)};
}

std::unique_ptr<StringCollator> CreateStringCollator(std::string const &)
{
  struct ByteCollator : StringCollator
  {
    bool Less(std::string const & lhs, std::string const & rhs) const override { return lhs < rhs; }
  };
  return std::make_unique<ByteCollator>();
}

// As the phone's Utils.getLocalizedFeatureType: from types_strings.xml, the type itself when there is no name.
std::string GetLocalizedTypeName(std::string const & type)
{
  return wear::GetJavaString(wear::g_localizedTypeMethod, type);
}

std::string GetLocalizedBrandName(std::string const & brand)
{
  return brand;
}

std::string GetLocalizedString(std::string const & key)
{
  return wear::GetJavaString(wear::g_localizedStringMethod, key);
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
