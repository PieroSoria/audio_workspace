#include "include/just_waveform/just_waveform_plugin.h"

#include "waveform_extractor.h"

#include <flutter/flutter_view.h>

#include <cstdint>
#include <optional>
#include <utility>

namespace just_waveform {
namespace {

using flutter::EncodableMap;
using flutter::EncodableValue;

constexpr char kChannelName[] = "com.ryanheise.just_waveform";
constexpr UINT kUpdateMessage = WM_APP + 0x51;

std::string StringOf(const EncodableValue* value) {
  if (value == nullptr) {
    return std::string();
  }
  if (const auto* text = std::get_if<std::string>(value)) {
    return *text;
  }
  return std::string();
}

int IntOf(const EncodableValue* value, int fallback) {
  if (value == nullptr) {
    return fallback;
  }
  if (const auto* number = std::get_if<int32_t>(value)) {
    return *number;
  }
  if (const auto* number = std::get_if<int64_t>(value)) {
    return static_cast<int>(*number);
  }
  return fallback;
}

const EncodableValue* FindKey(const EncodableValue& arguments,
                              const char* key) {
  const auto* map = std::get_if<flutter::EncodableMap>(&arguments);
  if (map == nullptr) {
    return nullptr;
  }
  const auto it = map->find(EncodableValue(key));
  return it == map->end() ? nullptr : &it->second;
}

}  // namespace

void JustWaveformPlugin::RegisterWithRegistrar(
    flutter::PluginRegistrarWindows* registrar) {
  auto plugin = std::make_unique<JustWaveformPlugin>();
  JustWaveformPlugin* raw_plugin = plugin.get();

  auto channel =
      std::make_unique<flutter::MethodChannel<EncodableValue>>(
          registrar->messenger(), kChannelName,
          &flutter::StandardMethodCodec::GetInstance());
  flutter::MethodChannel<EncodableValue>* raw_channel = channel.get();
  raw_plugin->channel_ = std::move(channel);
  raw_plugin->registrar_ = registrar;

  flutter::FlutterView* view = registrar->GetView();
  if (view != nullptr) {
    raw_plugin->hwnd_ = view->GetNativeWindow();
  }
  if (raw_plugin->hwnd_ != nullptr) {
    raw_plugin->window_proc_id_ =
        registrar->RegisterTopLevelWindowProcDelegate(
            [raw_plugin](HWND hwnd, UINT message, WPARAM wparam,
                         LPARAM lparam) {
              return raw_plugin->OnWindowProc(hwnd, message, wparam, lparam);
            });
  }

  raw_channel->SetMethodCallHandler(
      [raw_plugin](const flutter::MethodCall<EncodableValue>& call,
                   std::unique_ptr<flutter::MethodResult<EncodableValue>>
                       result) {
        raw_plugin->HandleMethodCall(call, std::move(result));
      });

  registrar->AddPlugin(std::move(plugin));
}

JustWaveformPlugin::JustWaveformPlugin() = default;

JustWaveformPlugin::~JustWaveformPlugin() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    shutting_down_ = true;
  }
  for (std::thread& worker : workers_) {
    if (worker.joinable()) {
      worker.join();
    }
  }
  if (registrar_ != nullptr && window_proc_id_ >= 0) {
    registrar_->UnregisterTopLevelWindowProcDelegate(window_proc_id_);
  }
  if (channel_ != nullptr) {
    channel_->SetMethodCallHandler(nullptr);
  }
}

void JustWaveformPlugin::HandleMethodCall(
    const flutter::MethodCall<EncodableValue>& call,
    std::unique_ptr<flutter::MethodResult<EncodableValue>> result) {
  if (call.method_name() != "extract") {
    result->NotImplemented();
    return;
  }

  const EncodableValue* arguments = call.arguments();
  if (arguments == nullptr) {
    result->Error("invalid_args", "Arguments are required");
    return;
  }

  const std::string audio_path = StringOf(FindKey(*arguments, "audioInPath"));
  const std::string wave_path = StringOf(FindKey(*arguments, "waveOutPath"));  if (audio_path.empty() || wave_path.empty()) {
    result->Error("invalid_args", "audioInPath and waveOutPath are required");
    return;
  }
  const int samples_per_pixel = IntOf(FindKey(*arguments, "samplesPerPixel"), 0);
  const int pixels_per_second =
      IntOf(FindKey(*arguments, "pixelsPerSecond"), 0);

  int job_id;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    job_id = next_job_id_++;
    jobs_.insert(std::make_pair(
        job_id, Job{wave_path, std::move(result)}));
  }

  if (hwnd_ == nullptr) {
    // Without a view there is no way to marshal work back to the platform
    // thread, so fall back to a synchronous extraction.
    const std::string error =
        ExtractWaveform(audio_path, wave_path, samples_per_pixel,
                        pixels_per_second, nullptr);
    Job job;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      const auto it = jobs_.find(job_id);
      if (it == jobs_.end()) {
        return;
      }
      job = std::move(it->second);
      jobs_.erase(it);
    }
    if (error.empty()) {
      job.result->Success(EncodableValue());
    } else {
      job.result->Error("extract_error", error);
    }
    return;
  }

  workers_.emplace_back(&JustWaveformPlugin::RunExtraction, this, job_id,
                        audio_path, wave_path, samples_per_pixel,
                        pixels_per_second);
}

void JustWaveformPlugin::RunExtraction(int job_id, const std::string& audio_path,
                                       const std::string& wave_path,
                                       int samples_per_pixel,
                                       int pixels_per_second) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (shutting_down_) {
      return;
    }
  }

  const std::string error = ExtractWaveform(
      audio_path, wave_path, samples_per_pixel, pixels_per_second,
      [this, job_id, wave_path](int progress) {
        Update update;
        update.job_id = job_id;
        update.wave_path = wave_path;
        update.progress = progress;
        PostUpdate(std::move(update));
      });

  Update update;
  update.job_id = job_id;
  update.finished = true;
  update.failed = !error.empty();
  update.message = error;
  update.wave_path = wave_path;
  PostUpdate(std::move(update));
}

void JustWaveformPlugin::PostUpdate(Update update) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (shutting_down_) {
      return;
    }
    updates_.push_back(std::move(update));
  }
  if (hwnd_ != nullptr) {
    ::PostMessage(hwnd_, kUpdateMessage, 0, 0);
  }
}

std::optional<LRESULT> JustWaveformPlugin::OnWindowProc(
    HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
  (void)hwnd;
  (void)wparam;
  (void)lparam;
  if (message != kUpdateMessage) {
    return std::nullopt;
  }
  DispatchUpdates();
  return 0;
}

void JustWaveformPlugin::DispatchUpdates() {
  std::vector<Update> updates;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    updates.swap(updates_);
  }

  for (const Update& update : updates) {
    if (!update.finished) {
      if (channel_ == nullptr) {
        continue;
      }
      flutter::EncodableMap arguments;
      arguments[EncodableValue("progress")] =
          EncodableValue(update.progress);
      arguments[EncodableValue("waveOutFile")] =
          EncodableValue(update.wave_path);
      channel_->InvokeMethod(
          "onProgress",
          std::make_unique<EncodableValue>(EncodableValue(arguments)));
      continue;
    }

    Job job;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      const auto it = jobs_.find(update.job_id);
      if (it == jobs_.end()) {
        continue;
      }
      job = std::move(it->second);
      jobs_.erase(it);
    }

    if (!update.failed) {
      if (channel_ != nullptr) {
        flutter::EncodableMap arguments;
        arguments[EncodableValue("progress")] = EncodableValue(100);
        arguments[EncodableValue("waveOutFile")] =
            EncodableValue(update.wave_path);
        channel_->InvokeMethod(
            "onProgress",
            std::make_unique<EncodableValue>(EncodableValue(arguments)));
      }
      job.result->Success(EncodableValue());
      continue;
    }

    if (channel_ != nullptr) {
      channel_->InvokeMethod(
          "onError",
          std::make_unique<EncodableValue>(EncodableValue(update.message)));
    }
    job.result->Error("extract_error", update.message);
  }
}

}  // namespace just_waveform
