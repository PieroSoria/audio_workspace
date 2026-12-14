#include "include/just_waveform/just_waveform_plugin.h"

#include "waveform_extractor.h"

#include <cstring>
#include <memory>
#include <string>

namespace {

constexpr char kChannelName[] = "com.ryanheise.just_waveform";

/// Holds everything needed to finish an extraction whose platform call has
/// already returned to Dart. The channel and the method call are kept alive
/// with their own references so the job does not depend on the plugin object.
struct Job {
  FlMethodChannel* channel = nullptr;
  FlMethodCall* call = nullptr;
  std::string wave_path;
};

struct Message {
  Job* job = nullptr;
  int progress = 0;
  gboolean finished = FALSE;
  gchar* error = nullptr;
};

void DestroyMessage(gpointer data) {
  auto* message = static_cast<Message*>(data);
  g_free(message->error);
  delete message;
}

gboolean HandleMessage(gpointer data) {
  auto* message = static_cast<Message*>(data);
  Job* job = message->job;

  if (!message->finished) {
    FlValue* arguments = fl_value_new_map();
    fl_value_set_string_take(arguments, "progress",
                             fl_value_new_int(message->progress));
    fl_value_set_string_take(arguments, "waveOutFile",
                             fl_value_new_string(job->wave_path.c_str()));
    fl_method_channel_invoke_method(job->channel, "onProgress", arguments,
                                    nullptr, nullptr, nullptr);
    fl_value_unref(arguments);
    return G_SOURCE_REMOVE;
  }

  if (message->error == nullptr) {
    FlValue* progress_arguments = fl_value_new_map();
    fl_value_set_string_take(progress_arguments, "progress",
                             fl_value_new_int(100));
    fl_value_set_string_take(progress_arguments, "waveOutFile",
                             fl_value_new_string(job->wave_path.c_str()));
    fl_method_channel_invoke_method(job->channel, "onProgress",
                                    progress_arguments, nullptr, nullptr,
                                    nullptr);
    fl_value_unref(progress_arguments);
    fl_method_call_respond_success(job->call, fl_value_new_null(), nullptr);
  } else {
    fl_method_call_respond_error(job->call, "extract_error", message->error,
                                 nullptr, nullptr);
    FlValue* arguments = fl_value_new_string(message->error);
    fl_method_channel_invoke_method(job->channel, "onError", arguments, nullptr,
                                    nullptr, nullptr);
    fl_value_unref(arguments);
  }

  g_object_unref(job->call);
  g_object_unref(job->channel);
  delete job;
  return G_SOURCE_REMOVE;
}

void PostMessage(Job* job, int progress, gboolean finished,
                 const std::string& error) {
  auto* message = new Message();
  message->job = job;
  message->progress = progress;
  message->finished = finished;
  if (!error.empty()) {
    message->error = g_strdup(error.c_str());
  }
  g_idle_add_full(G_PRIORITY_DEFAULT, HandleMessage, message, DestroyMessage);
}

struct WorkerArgs {
  Job* job = nullptr;
  std::string audio_path;
  int samples_per_pixel = 0;
  int pixels_per_second = 0;
};

gpointer WorkerThread(gpointer data) {
  std::unique_ptr<WorkerArgs> args(static_cast<WorkerArgs*>(data));
  Job* job = args->job;

  const std::string error = just_waveform::ExtractWaveform(
      args->audio_path, job->wave_path, args->samples_per_pixel,
      args->pixels_per_second,
      [job](int progress) { PostMessage(job, progress, FALSE, std::string()); });

  PostMessage(job, 100, TRUE, error);
  return nullptr;
}

std::string StringArgument(FlValue* args, const char* key) {
  if (args == nullptr || fl_value_get_type(args) != FL_VALUE_TYPE_MAP) {
    return std::string();
  }
  FlValue* value = fl_value_lookup_string(args, key);
  if (value == nullptr || fl_value_get_type(value) != FL_VALUE_TYPE_STRING) {
    return std::string();
  }
  return std::string(fl_value_get_string(value));
}

int IntArgument(FlValue* args, const char* key, int fallback) {
  if (args == nullptr || fl_value_get_type(args) != FL_VALUE_TYPE_MAP) {
    return fallback;
  }
  FlValue* value = fl_value_lookup_string(args, key);
  if (value == nullptr || fl_value_get_type(value) != FL_VALUE_TYPE_INT) {
    return fallback;
  }
  return static_cast<int>(fl_value_get_int(value));
}

void MethodCallHandler(FlMethodChannel* channel, FlMethodCall* method_call,
                       gpointer user_data) {
  (void)user_data;
  if (std::strcmp(fl_method_call_get_name(method_call), "extract") != 0) {
    fl_method_call_respond_not_implemented(method_call, nullptr);
    return;
  }

  FlValue* args = fl_method_call_get_args(method_call);
  const std::string audio_path = StringArgument(args, "audioInPath");
  const std::string wave_path = StringArgument(args, "waveOutPath");
  if (audio_path.empty() || wave_path.empty()) {
    fl_method_call_respond_error(method_call, "invalid_args",
                                 "audioInPath and waveOutPath are required",
                                 nullptr, nullptr);
    return;
  }

  auto* job = new Job();
  job->channel = FL_METHOD_CHANNEL(g_object_ref(channel));
  job->call = FL_METHOD_CALL(g_object_ref(method_call));
  job->wave_path = wave_path;

  auto* worker_args = new WorkerArgs();
  worker_args->job = job;
  worker_args->audio_path = audio_path;
  worker_args->samples_per_pixel = IntArgument(args, "samplesPerPixel", 0);
  worker_args->pixels_per_second = IntArgument(args, "pixelsPerSecond", 0);

  GThread* thread = g_thread_new("just-waveform", WorkerThread, worker_args);
  g_thread_unref(thread);
}

}  // namespace

void just_waveform_plugin_register_with_registrar(
    FlPluginRegistrar* registrar) {
  g_autoptr(FlStandardMethodCodec) codec = fl_standard_method_codec_new();
  FlMethodChannel* channel = fl_method_channel_new(
      fl_plugin_registrar_get_messenger(registrar), kChannelName,
      FL_METHOD_CODEC(codec));
  fl_method_channel_set_method_call_handler(channel, MethodCallHandler, nullptr,
                                            nullptr);
  g_object_unref(channel);
}
