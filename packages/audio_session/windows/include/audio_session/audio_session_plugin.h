#pragma once

#include <flutter/method_channel.h>
#include <flutter/plugin_registrar_windows.h>
#include <flutter/standard_method_codec.h>
#include <flutter_plugin_registrar.h>
#include <mmdeviceapi.h>
#include <windows.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#ifdef FLUTTER_PLUGIN_IMPL
#define FLUTTER_PLUGIN_EXPORT __declspec(dllexport)
#else
#define FLUTTER_PLUGIN_EXPORT __declspec(dllimport)
#endif

#if defined(__cplusplus)
extern "C" {
#endif

FLUTTER_PLUGIN_EXPORT void AudioSessionPluginRegisterWithRegistrar(
    FlutterDesktopPluginRegistrarRef registrar);

#if defined(__cplusplus)
}  // extern "C"
#endif

namespace audio_session {

struct DeviceInfo {
  std::string id;
  std::string name;
  bool is_input = false;
  bool is_output = false;
  std::string type;
};

class AudioSessionPlugin : public flutter::Plugin {
 public:
  static void RegisterWithRegistrar(flutter::PluginRegistrarWindows* registrar);

  AudioSessionPlugin();
  ~AudioSessionPlugin() override;

  AudioSessionPlugin(const AudioSessionPlugin&) = delete;
  AudioSessionPlugin& operator=(const AudioSessionPlugin&) = delete;

  // Called from the Core Audio notification thread.
  void RequestRefresh();
  void RequestRemoval(const std::wstring& device_id);

 private:
  class NotificationClient;

  using EncodableValue = flutter::EncodableValue;

  void Initialize(HWND hwnd);
  void HandleMethodCall(const flutter::MethodCall<EncodableValue>& call,
                        std::unique_ptr<flutter::MethodResult<EncodableValue>>
                            result);
  std::vector<DeviceInfo> EnumerateDevices() const;
  void Dispatch();
  std::optional<LRESULT> OnWindowProc(HWND hwnd, UINT message, WPARAM wparam,
                                      LPARAM lparam);

  flutter::PluginRegistrarWindows* registrar_ = nullptr;
  std::unique_ptr<flutter::MethodChannel<EncodableValue>> channel_;
  NotificationClient* notification_client_ = nullptr;

  mutable std::mutex mutex_;
  HWND hwnd_ = nullptr;
  bool com_initialized_ = false;
  bool refresh_pending_ = false;
  std::vector<std::string> removed_ids_;
  std::vector<DeviceInfo> previous_devices_;
  bool has_snapshot_ = false;
  int window_proc_id_ = -1;
};

}  // namespace audio_session
