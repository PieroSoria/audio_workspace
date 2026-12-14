#include "include/audio_session/audio_session_plugin.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

constexpr char kChannelName[] = "com.ryanheise.audio_session";
constexpr guint kRefreshIntervalSeconds = 2;

struct DeviceInfo {
  std::string id;
  std::string name;
  bool is_input = false;
  bool is_output = false;
  std::string type;
};

struct AudioSessionLinuxPlugin {
  FlMethodChannel* channel = nullptr;
  guint refresh_source = 0;
  std::vector<DeviceInfo> previous_devices;
  bool has_snapshot = false;
};

std::string Trim(const std::string& value) {
  const std::string::size_type begin = value.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos) {
    return {};
  }
  const std::string::size_type end = value.find_last_not_of(" \t\r\n");
  return value.substr(begin, end - begin + 1);
}

std::string ToLower(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return value;
}

bool Contains(const std::string& haystack, const char* needle) {
  return haystack.find(needle) != std::string::npos;
}

std::string DeviceType(const std::string& name) {
  const std::string lower = ToLower(name);
  if (Contains(lower, "hdmi") || Contains(lower, "displayport")) {
    return "hdmi";
  }
  if (Contains(lower, "bluetooth")) {
    return "bluetoothA2dp";
  }
  if (Contains(lower, "usb")) {
    return "usbAudio";
  }
  if (Contains(lower, "headset")) {
    return "wiredHeadset";
  }
  if (Contains(lower, "headphone")) {
    return "wiredHeadphones";
  }
  if (Contains(lower, "mic")) {
    return "builtInMic";
  }
  if (Contains(lower, "speaker")) {
    return "builtInSpeaker";
  }
  return "unknown";
}

void AddDevice(std::vector<DeviceInfo>* devices, std::unordered_map<std::string,
                                                              size_t>* index,
               DeviceInfo device) {
  const auto it = index->find(device.id);
  if (it != index->end()) {
    DeviceInfo& existing = (*devices)[it->second];
    existing.is_input = existing.is_input || device.is_input;
    existing.is_output = existing.is_output || device.is_output;
    if (existing.name.empty()) {
      existing.name = device.name;
    }
    return;
  }
  (*index)[device.id] = devices->size();
  devices->push_back(std::move(device));
}

std::vector<DeviceInfo> ScanDevices() {
  std::vector<DeviceInfo> devices;
  std::unordered_map<std::string, size_t> index;

  // /proc/asound/pcm lists every playback and capture PCM together with the
  // card/device numbers, so it is the best dependency-free source of devices.
  std::ifstream pcm("/proc/asound/pcm");
  std::string line;
  while (pcm && std::getline(pcm, line)) {
    if (line.empty()) {
      continue;
    }
    const std::string::size_type first_colon = line.find(':');
    if (first_colon == std::string::npos) {
      continue;
    }
    const std::string pcm_id = Trim(line.substr(0, first_colon));
    const std::string rest = line.substr(first_colon + 1);
    const std::string::size_type second_colon = rest.find(':');
    const std::string name = Trim(rest.substr(0, second_colon));

    DeviceInfo device;
    device.id = "alsa:pcm:" + pcm_id;
    device.name = name.empty() ? line : name;
    device.is_input = Contains(line, "capture");
    device.is_output = Contains(line, "playback");
    if (!device.is_input && !device.is_output) {
      continue;
    }
    device.type = DeviceType(device.name);
    AddDevice(&devices, &index, std::move(device));
  }

  // /proc/asound/cards is the fallback when no PCM entries are exposed.
  std::ifstream cards("/proc/asound/cards");
  while (devices.empty() && cards && std::getline(cards, line)) {
    const std::string::size_type open = line.find('[');
    const std::string::size_type close = line.find(']');
    if (open == std::string::npos || close == std::string::npos || close <= open) {
      continue;
    }
    const std::string card_id = Trim(line.substr(open + 1, close - open - 1));
    if (card_id.empty()) {
      continue;
    }
    DeviceInfo device;
    device.id = "alsa:card:" + card_id;
    device.name = card_id;
    device.is_input = true;
    device.is_output = true;
    device.type = DeviceType(card_id);
    AddDevice(&devices, &index, std::move(device));
  }

  return devices;
}

FlValue* DeviceMap(const DeviceInfo& device) {
  FlValue* map = fl_value_new_map();
  fl_value_set_string_take(map, "id", fl_value_new_string(device.id.c_str()));
  fl_value_set_string_take(map, "name",
                           fl_value_new_string(device.name.c_str()));
  fl_value_set_string_take(map, "isInput", fl_value_new_bool(device.is_input));
  fl_value_set_string_take(map, "isOutput",
                           fl_value_new_bool(device.is_output));
  fl_value_set_string_take(map, "type",
                           fl_value_new_string(device.type.c_str()));
  return map;
}

void RespondSuccess(FlMethodCall* call, FlValue* value) {
  fl_method_call_respond_success(call, value, nullptr);
  fl_value_unref(value);
}

void NotifyDevicesChanged(AudioSessionLinuxPlugin* plugin) {
  const std::vector<DeviceInfo> devices = ScanDevices();

  std::unordered_map<std::string, const DeviceInfo*> current;
  for (const DeviceInfo& device : devices) {
    current[device.id] = &device;
  }
  std::unordered_map<std::string, const DeviceInfo*> previous;
  for (const DeviceInfo& device : plugin->previous_devices) {
    previous[device.id] = &device;
  }

  bool changed = false;
  FlValue* added = fl_value_new_list();
  FlValue* removed = fl_value_new_list();
  for (const DeviceInfo& device : devices) {
    if (previous.count(device.id) == 0) {
      fl_value_append_take(added, DeviceMap(device));
      changed = true;
    }
  }
  bool noisy = false;
  for (const DeviceInfo& device : plugin->previous_devices) {
    if (current.count(device.id) == 0) {
      fl_value_append_take(removed, DeviceMap(device));
      changed = true;
      if (device.is_output) {
        noisy = true;
      }
    }
  }

  if (plugin->has_snapshot && changed) {
    FlValue* arguments = fl_value_new_map();
    fl_value_set_string_take(arguments, "devicesAdded", added);
    fl_value_set_string_take(arguments, "devicesRemoved", removed);
    fl_method_channel_invoke_method(plugin->channel, "onDevicesChanged",
                                    arguments, nullptr, nullptr, nullptr);
    fl_value_unref(arguments);
  } else {
    fl_value_unref(added);
    fl_value_unref(removed);
  }

  if (plugin->has_snapshot && noisy) {
    FlValue* arguments = fl_value_new_null();
    fl_method_channel_invoke_method(plugin->channel, "onBecomingNoisy",
                                    arguments, nullptr, nullptr, nullptr);
    fl_value_unref(arguments);
  }

  plugin->previous_devices = devices;
  plugin->has_snapshot = true;
}

gboolean RefreshCallback(gpointer user_data) {
  auto* plugin = static_cast<AudioSessionLinuxPlugin*>(user_data);
  NotifyDevicesChanged(plugin);
  return G_SOURCE_CONTINUE;
}

void MethodCallHandler(FlMethodChannel* channel, FlMethodCall* method_call,
                       gpointer user_data) {
  (void)channel;
  (void)user_data;
  const std::string method(fl_method_call_get_name(method_call));

  if (method == "getConfiguration" || method == "setConfiguration") {
    RespondSuccess(method_call, fl_value_new_null());
    return;
  }
  if (method == "setActive") {
    RespondSuccess(method_call, fl_value_new_bool(TRUE));
    return;
  }
  if (method == "getDevices") {
    const std::vector<DeviceInfo> devices = ScanDevices();
    FlValue* list = fl_value_new_list();
    for (const DeviceInfo& device : devices) {
      fl_value_append_take(list, DeviceMap(device));
    }
    RespondSuccess(method_call, list);
    return;
  }

  fl_method_call_respond_not_implemented(method_call, nullptr);
}

void DestroyPlugin(gpointer data) {
  auto* plugin = static_cast<AudioSessionLinuxPlugin*>(data);
  if (plugin->refresh_source != 0) {
    g_source_remove(plugin->refresh_source);
    plugin->refresh_source = 0;
  }
  delete plugin;
}

}  // namespace

void audio_session_plugin_register_with_registrar(
    FlPluginRegistrar* registrar) {
  auto* plugin = new AudioSessionLinuxPlugin();
  g_autoptr(FlStandardMethodCodec) codec = fl_standard_method_codec_new();
  plugin->channel = fl_method_channel_new(
      fl_plugin_registrar_get_messenger(registrar), kChannelName,
      FL_METHOD_CODEC(codec));
  fl_method_channel_set_method_call_handler(plugin->channel, MethodCallHandler,
                                            plugin, DestroyPlugin);
  g_object_unref(plugin->channel);

  plugin->previous_devices = ScanDevices();
  plugin->has_snapshot = true;
  plugin->refresh_source =
      g_timeout_add_seconds(kRefreshIntervalSeconds, RefreshCallback, plugin);
}
