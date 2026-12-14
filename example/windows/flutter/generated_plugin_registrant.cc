//
//  Generated file. Do not edit.
//

// clang-format off

#include "generated_plugin_registrant.h"

#include <audio_service_win/audio_service_win_plugin_c_api.h>
#include <audio_session/audio_session_plugin.h>
#include <just_audio_windows/just_audio_windows_plugin.h>
#include <just_waveform/just_waveform_plugin.h>
#include <media_kit_libs_windows_audio/media_kit_libs_windows_audio_plugin_c_api.h>
#include <on_audio_query_windows/on_audio_query_windows_plugin.h>

void RegisterPlugins(flutter::PluginRegistry* registry) {
  AudioServiceWinPluginCApiRegisterWithRegistrar(
      registry->GetRegistrarForPlugin("AudioServiceWinPluginCApi"));
  AudioSessionPluginRegisterWithRegistrar(
      registry->GetRegistrarForPlugin("AudioSessionPlugin"));
  JustAudioWindowsPluginRegisterWithRegistrar(
      registry->GetRegistrarForPlugin("JustAudioWindowsPlugin"));
  JustWaveformPluginRegisterWithRegistrar(
      registry->GetRegistrarForPlugin("JustWaveformPlugin"));
  MediaKitLibsWindowsAudioPluginCApiRegisterWithRegistrar(
      registry->GetRegistrarForPlugin("MediaKitLibsWindowsAudioPluginCApi"));
  OnAudioQueryWindowsPluginRegisterWithRegistrar(
      registry->GetRegistrarForPlugin("OnAudioQueryWindowsPlugin"));
}
