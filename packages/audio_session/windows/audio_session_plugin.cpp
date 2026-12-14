#ifndef INITGUID
#define INITGUID
#endif

#include "include/audio_session/audio_session_plugin.h"

#include <flutter/flutter_view.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propsys.h>
#include <wrl/client.h>

#include <algorithm>
#include <optional>
#include <unordered_map>
#include <utility>

namespace audio_session {
namespace {

using Microsoft::WRL::ComPtr;

constexpr char kChannelName[] = "com.ryanheise.audio_session";
constexpr UINT kRefreshMessage = WM_APP + 0x41;

std::string WideToUtf8(const std::wstring& wide) {
  if (wide.empty()) {
    return std::string();
  }
  const int length = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(),
                                         static_cast<int>(wide.size()),
                                         nullptr, 0, nullptr, nullptr);
  if (length <= 0) {
    return std::string();
  }
  std::string utf8(static_cast<size_t>(length), '\0');
  WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()),
                      utf8.data(), length, nullptr, nullptr);
  return utf8;
}

std::string EndpointType(EndpointFormFactor factor, bool is_input) {
  switch (factor) {
    case Headphones:
      return "wiredHeadphones";
    case Headset:
      return is_input ? "wiredHeadset" : "wiredHeadphones";
    case Microphone:
      return "builtInMic";
    case Speakers:
      return "builtInSpeaker";
    case LineLevel:
      return "lineAnalog";
    case SPDIF:
      return "lineDigital";
    case DigitalAudioDisplayDevice:
      return "hdmi";
    case Handset:
      return "builtInEarpiece";
    case RemoteNetworkDevice:
      return "virtual";
    default:
      return is_input ? "builtInMic" : "unknown";
  }
}

std::string ReadStringProperty(IPropertyStore* store,
                               REFPROPERTYKEY key) {
  if (store == nullptr) {
    return std::string();
  }
  PROPVARIANT value;
  PropVariantInit(&value);
  std::string result;
  if (SUCCEEDED(store->GetValue(key, &value)) &&
      value.vt == VT_LPWSTR && value.pwszVal != nullptr) {
    result = WideToUtf8(value.pwszVal);
  }
  PropVariantClear(&value);
  return result;
}

EndpointFormFactor ReadFormFactor(IPropertyStore* store) {
  if (store == nullptr) {
    return UnknownFormFactor;
  }
  PROPVARIANT value;
  PropVariantInit(&value);
  EndpointFormFactor factor = UnknownFormFactor;
  if (SUCCEEDED(store->GetValue(PKEY_AudioEndpoint_FormFactor, &value)) &&
      value.vt == VT_UI4) {
    factor = static_cast<EndpointFormFactor>(value.uintVal);
  }
  PropVariantClear(&value);
  return factor;
}

void AppendEndpoint(IMMDeviceEnumerator* enumerator, EDataFlow flow,
                    bool is_input, std::vector<DeviceInfo>* devices) {
  ComPtr<IMMDeviceCollection> collection;
  if (FAILED(enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE,
                                            &collection)) ||
      collection == nullptr) {
    return;
  }

  UINT count = 0;
  if (FAILED(collection->GetCount(&count))) {
    return;
  }

  for (UINT index = 0; index < count; ++index) {
    ComPtr<IMMDevice> device;
    if (FAILED(collection->Item(index, &device)) || device == nullptr) {
      continue;
    }

    LPWSTR id = nullptr;
    if (FAILED(device->GetId(&id)) || id == nullptr) {
      continue;
    }
    DeviceInfo info;
    info.id = WideToUtf8(id);
    CoTaskMemFree(id);

    ComPtr<IPropertyStore> store;
    if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store)) &&
        store != nullptr) {
      info.name = ReadStringProperty(store.Get(), PKEY_Device_FriendlyName);
      info.type = EndpointType(ReadFormFactor(store.Get()), is_input);
    } else {
      info.type = is_input ? "builtInMic" : "unknown";
    }
    if (info.name.empty()) {
      info.name = info.id;
    }
    info.is_input = is_input;
    info.is_output = !is_input;
    devices->push_back(std::move(info));
  }
}

flutter::EncodableMap DeviceMap(const DeviceInfo& device) {
  flutter::EncodableMap map;
  map[flutter::EncodableValue("id")] = flutter::EncodableValue(device.id);
  map[flutter::EncodableValue("name")] = flutter::EncodableValue(device.name);
  map[flutter::EncodableValue("isInput")] =
      flutter::EncodableValue(device.is_input);
  map[flutter::EncodableValue("isOutput")] =
      flutter::EncodableValue(device.is_output);
  map[flutter::EncodableValue("type")] = flutter::EncodableValue(device.type);
  return map;
}

}  // namespace

class AudioSessionPlugin::NotificationClient : public IMMNotificationClient {
 public:
  explicit NotificationClient(AudioSessionPlugin* plugin) : plugin_(plugin) {}

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid,
                                           void** object) override {
    if (object == nullptr) {
      return E_POINTER;
    }
    if (riid == __uuidof(IUnknown) ||
        riid == __uuidof(IMMNotificationClient)) {
      *object = static_cast<IMMNotificationClient*>(this);
      AddRef();
      return S_OK;
    }
    *object = nullptr;
    return E_NOINTERFACE;
  }

  ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }

  ULONG STDMETHODCALLTYPE Release() override {
    const ULONG count = --references_;
    if (count == 0) {
      delete this;
    }
    return count;
  }

  HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR device_id) override {
    (void)device_id;
    if (plugin_ != nullptr) {
      plugin_->RequestRefresh();
    }
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR device_id) override {
    if (plugin_ != nullptr && device_id != nullptr) {
      plugin_->RequestRemoval(device_id);
    }
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR device_id,
                                                 DWORD state) override {
    if (plugin_ == nullptr || device_id == nullptr) {
      return S_OK;
    }
    if (state == DEVICE_STATE_ACTIVE) {
      plugin_->RequestRefresh();
    } else {
      plugin_->RequestRemoval(device_id);
    }
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow,
                                                   ERole role,
                                                   LPCWSTR device_id) override {
    (void)flow;
    (void)role;
    (void)device_id;
    if (plugin_ != nullptr) {
      plugin_->RequestRefresh();
    }
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR device_id,
                                                   const PROPERTYKEY key) override {
    (void)device_id;
    (void)key;
    if (plugin_ != nullptr) {
      plugin_->RequestRefresh();
    }
    return S_OK;
  }

 private:
  ~NotificationClient() = default;

  std::atomic<ULONG> references_{1};
  AudioSessionPlugin* plugin_ = nullptr;
};

void AudioSessionPlugin::RegisterWithRegistrar(
    flutter::PluginRegistrarWindows* registrar) {
  auto plugin = std::make_unique<AudioSessionPlugin>();
  AudioSessionPlugin* raw_plugin = plugin.get();

  auto channel = std::make_unique<flutter::MethodChannel<EncodableValue>>(
      registrar->messenger(), kChannelName,
      &flutter::StandardMethodCodec::GetInstance());
  flutter::MethodChannel<EncodableValue>* raw_channel = channel.get();
  raw_plugin->channel_ = std::move(channel);
  raw_plugin->registrar_ = registrar;

  flutter::FlutterView* view = registrar->GetView();
  if (view != nullptr) {
    raw_plugin->Initialize(view->GetNativeWindow());
  }

  raw_channel->SetMethodCallHandler(
      [raw_plugin](const flutter::MethodCall<EncodableValue>& call,
                   std::unique_ptr<flutter::MethodResult<EncodableValue>>
                       result) {
        raw_plugin->HandleMethodCall(call, std::move(result));
      });

  registrar->AddPlugin(std::move(plugin));
}

AudioSessionPlugin::AudioSessionPlugin() {
  const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  com_initialized_ = SUCCEEDED(hr);
}

AudioSessionPlugin::~AudioSessionPlugin() {
  if (registrar_ != nullptr) {
    if (notification_client_ != nullptr) {
      ComPtr<IMMDeviceEnumerator> enumerator;
      // The client unregisters itself when the enumerator is released, so a
      // best-effort unregister avoids callbacks into a destroyed plugin.
      if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr,
                                     CLSCTX_ALL, IID_PPV_ARGS(&enumerator)))) {
        enumerator->UnregisterEndpointNotificationCallback(
            notification_client_);
      }
    }
    if (window_proc_id_ >= 0) {
      registrar_->UnregisterTopLevelWindowProcDelegate(window_proc_id_);
    }
  }
  if (notification_client_ != nullptr) {
    notification_client_->Release();
    notification_client_ = nullptr;
  }
  if (channel_ != nullptr) {
    channel_->SetMethodCallHandler(nullptr);
  }
  if (com_initialized_) {
    CoUninitialize();
  }
}

void AudioSessionPlugin::Initialize(HWND hwnd) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    hwnd_ = hwnd;
  }
  if (registrar_ != nullptr) {
    window_proc_id_ = registrar_->RegisterTopLevelWindowProcDelegate(
        [this](HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
          return OnWindowProc(window, message, wparam, lparam);
        });
  }

  ComPtr<IMMDeviceEnumerator> enumerator;
  if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                              IID_PPV_ARGS(&enumerator)))) {
    return;
  }
  notification_client_ = new NotificationClient(this);
  if (FAILED(enumerator->RegisterEndpointNotificationCallback(
          notification_client_))) {
    notification_client_->Release();
    notification_client_ = nullptr;
  }
}

void AudioSessionPlugin::RequestRefresh() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    refresh_pending_ = true;
    if (hwnd_ == nullptr) {
      return;
    }
  }
  PostMessage(hwnd_, kRefreshMessage, 0, 0);
}

void AudioSessionPlugin::RequestRemoval(const std::wstring& device_id) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    removed_ids_.push_back(WideToUtf8(device_id));
    refresh_pending_ = true;
    if (hwnd_ == nullptr) {
      return;
    }
  }
  PostMessage(hwnd_, kRefreshMessage, 0, 0);
}

std::vector<DeviceInfo> AudioSessionPlugin::EnumerateDevices() const {
  std::vector<DeviceInfo> devices;
  ComPtr<IMMDeviceEnumerator> enumerator;
  if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                              IID_PPV_ARGS(&enumerator)))) {
    return devices;
  }
  AppendEndpoint(enumerator.Get(), eRender, false, &devices);
  AppendEndpoint(enumerator.Get(), eCapture, true, &devices);
  return devices;
}

void AudioSessionPlugin::HandleMethodCall(
    const flutter::MethodCall<EncodableValue>& call,
    std::unique_ptr<flutter::MethodResult<EncodableValue>> result) {
  const std::string& method = call.method_name();
  if (method == "getConfiguration") {
    result->Success(EncodableValue());
    return;
  }
  if (method == "setConfiguration") {
    result->Success(EncodableValue());
    return;
  }
  if (method == "setActive") {
    result->Success(EncodableValue(true));
    return;
  }
  if (method == "getDevices") {
    const auto* arguments = call.arguments();
    bool include_inputs = true;
    bool include_outputs = true;
    if (arguments != nullptr) {
      if (const auto* map = std::get_if<flutter::EncodableMap>(arguments)) {
        const auto input = map->find(EncodableValue("includeInputs"));
        if (input != map->end()) {
          if (const auto* value = std::get_if<bool>(&input->second)) {
            include_inputs = *value;
          }
        }
        const auto output = map->find(EncodableValue("includeOutputs"));
        if (output != map->end()) {
          if (const auto* value = std::get_if<bool>(&output->second)) {
            include_outputs = *value;
          }
        }
      }
    }

    flutter::EncodableList list;
    for (const DeviceInfo& device : EnumerateDevices()) {
      if ((device.is_input && !include_inputs) ||
          (device.is_output && !include_outputs)) {
        continue;
      }
      list.push_back(EncodableValue(DeviceMap(device)));
    }
    result->Success(EncodableValue(list));
    return;
  }
  result->NotImplemented();
}

std::optional<LRESULT> AudioSessionPlugin::OnWindowProc(HWND hwnd,
                                                        UINT message,
                                                        WPARAM wparam,
                                                        LPARAM lparam) {
  (void)hwnd;
  (void)wparam;
  (void)lparam;
  if (message != kRefreshMessage) {
    return std::nullopt;
  }
  Dispatch();
  return 0;
}

void AudioSessionPlugin::Dispatch() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!refresh_pending_) {
      return;
    }
    refresh_pending_ = false;
  }

  const std::vector<DeviceInfo> devices = EnumerateDevices();
  std::unordered_map<std::string, const DeviceInfo*> current;
  for (const DeviceInfo& device : devices) {
    current[device.id] = &device;
  }
  std::unordered_map<std::string, const DeviceInfo*> previous;
  for (const DeviceInfo& device : previous_devices_) {
    previous[device.id] = &device;
  }

  if (has_snapshot_ && channel_ != nullptr) {
    flutter::EncodableList added;
    flutter::EncodableList removed;
    for (const DeviceInfo& device : devices) {
      if (previous.count(device.id) == 0) {
        added.push_back(EncodableValue(DeviceMap(device)));
      }
    }
    for (const DeviceInfo& device : previous_devices_) {
      if (current.count(device.id) == 0) {
        removed.push_back(EncodableValue(DeviceMap(device)));
      }
    }
    if (!added.empty() || !removed.empty()) {
      flutter::EncodableMap arguments;
      arguments[EncodableValue("devicesAdded")] = EncodableValue(added);
      arguments[EncodableValue("devicesRemoved")] = EncodableValue(removed);
      channel_->InvokeMethod(
          "onDevicesChanged",
          std::make_unique<EncodableValue>(EncodableValue(arguments)));
    }
  }

  bool noisy = false;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const std::string& id : removed_ids_) {
      const auto it = previous.find(id);
      if (it != previous.end() && it->second->is_output) {
        noisy = true;
      }
    }
    removed_ids_.clear();
  }
  if (noisy && channel_ != nullptr) {
    channel_->InvokeMethod(
        "onBecomingNoisy",
        std::make_unique<EncodableValue>(EncodableValue()));
  }

  previous_devices_ = devices;
  has_snapshot_ = true;
}

}  // namespace audio_session
