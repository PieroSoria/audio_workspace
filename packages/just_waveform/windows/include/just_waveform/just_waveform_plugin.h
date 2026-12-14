#ifndef FLUTTER_PLUGIN_JUST_WAVEFORM_PLUGIN_H_
#define FLUTTER_PLUGIN_JUST_WAVEFORM_PLUGIN_H_

#include <flutter/method_channel.h>
#include <flutter/plugin_registrar_windows.h>
#include <flutter/standard_method_codec.h>
#include <flutter_plugin_registrar.h>
#include <windows.h>

#ifdef FLUTTER_PLUGIN_IMPL
#define FLUTTER_PLUGIN_EXPORT __declspec(dllexport)
#else
#define FLUTTER_PLUGIN_EXPORT __declspec(dllimport)
#endif

#if defined(__cplusplus)
extern "C" {
#endif

FLUTTER_PLUGIN_EXPORT void JustWaveformPluginRegisterWithRegistrar(
    FlutterDesktopPluginRegistrarRef registrar);

#if defined(__cplusplus)
}  // extern "C"
#endif

#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace just_waveform {

class JustWaveformPlugin : public flutter::Plugin {
 public:
  static void RegisterWithRegistrar(flutter::PluginRegistrarWindows* registrar);

  JustWaveformPlugin();
  ~JustWaveformPlugin() override;

  JustWaveformPlugin(const JustWaveformPlugin&) = delete;
  JustWaveformPlugin& operator=(const JustWaveformPlugin&) = delete;

 private:
  using EncodableValue = flutter::EncodableValue;

  struct Job {
    std::string wave_path;
    std::unique_ptr<flutter::MethodResult<EncodableValue>> result;
  };

  struct Update {
    int job_id = 0;
    bool finished = false;
    bool failed = false;
    int progress = 0;
    std::string message;
    std::string wave_path;
  };

  void HandleMethodCall(const flutter::MethodCall<EncodableValue>& call,
                        std::unique_ptr<flutter::MethodResult<EncodableValue>>
                            result);
  void RunExtraction(int job_id, const std::string& audio_path,
                     const std::string& wave_path, int samples_per_pixel,
                     int pixels_per_second);
  void PostUpdate(Update update);
  std::optional<LRESULT> OnWindowProc(HWND hwnd, UINT message, WPARAM wparam,
                                      LPARAM lparam);
  void DispatchUpdates();

  flutter::PluginRegistrarWindows* registrar_ = nullptr;
  std::unique_ptr<flutter::MethodChannel<EncodableValue>> channel_;
  int window_proc_id_ = -1;
  HWND hwnd_ = nullptr;

  std::mutex mutex_;
  int next_job_id_ = 1;
  std::unordered_map<int, Job> jobs_;
  std::vector<Update> updates_;
  std::vector<std::thread> workers_;
  bool shutting_down_ = false;
};

}  // namespace just_waveform

#endif  // FLUTTER_PLUGIN_JUST_WAVEFORM_PLUGIN_H_
