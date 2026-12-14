#pragma once

#include <flutter/encodable_value.h>
#include <flutter/method_channel.h>
#include <flutter/method_result.h>
#include <flutter/plugin_registrar_windows.h>
#include <flutter/standard_method_codec.h>
#include <flutter_plugin_registrar.h>

#ifdef FLUTTER_PLUGIN_IMPL
#define FLUTTER_PLUGIN_EXPORT __declspec(dllexport)
#else
#define FLUTTER_PLUGIN_EXPORT __declspec(dllimport)
#endif

#if defined(__cplusplus)
extern "C" {
#endif

FLUTTER_PLUGIN_EXPORT void OnAudioQueryWindowsPluginRegisterWithRegistrar(
    FlutterDesktopPluginRegistrarRef registrar);

#if defined(__cplusplus)
}  // extern "C"
#endif

#include <chrono>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "library_scanner.h"

namespace on_audio_query_windows {

class OnAudioQueryWindowsPlugin : public flutter::Plugin {
 public:
  static void RegisterWithRegistrar(flutter::PluginRegistrarWindows* registrar);

  OnAudioQueryWindowsPlugin();
  ~OnAudioQueryWindowsPlugin() override;

  // Registers the method channel handler.
  void SetupChannel();

  flutter::PluginRegistrarWindows* registrar_ = nullptr;

 private:
  // A playlist persisted on disk in %APPDATA%\on_audio_query\playlists.dat.
  struct Playlist {
    int id = 0;
    std::string name;
    std::string author;
    std::string description;
    long long date_added = 0;
    long long date_modified = 0;
    std::vector<int> audio_ids;
  };

  void HandleMethodCall(
      const flutter::MethodCall<flutter::EncodableValue>& method_call,
      std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result);

  // Scans the music library once and caches the resulting song maps.
  void EnsureLibrary();
  void InvalidateLibrary();

  // Reads and writes the persisted playlist database.
  void LoadPlaylists();
  void SavePlaylists() const;

  // Builds the EncodableMap list for every file found under [folder].
  flutter::EncodableList QueryFolder(const std::wstring& folder);

  std::unique_ptr<flutter::MethodChannel<flutter::EncodableValue>> channel_;

  std::vector<ScannedFile> files_;
  flutter::EncodableList songs_;
  std::unordered_map<int, std::wstring> id_to_path_;
  bool library_loaded_ = false;
  std::chrono::steady_clock::time_point library_time_;

  std::vector<Playlist> playlists_;
  int next_playlist_id_ = 1;
};

}  // namespace on_audio_query_windows
