//
//  Generated file. Do not edit.
//

// clang-format off

#include "generated_plugin_registrant.h"

#include <audio_session/audio_session_plugin.h>
#include <just_waveform/just_waveform_plugin.h>
#include <media_kit_libs_linux/media_kit_libs_linux_plugin.h>
#include <on_audio_query_linux/on_audio_query_linux_plugin.h>

void fl_register_plugins(FlPluginRegistry* registry) {
  g_autoptr(FlPluginRegistrar) audio_session_registrar =
      fl_plugin_registry_get_registrar_for_plugin(registry, "AudioSessionPlugin");
  audio_session_plugin_register_with_registrar(audio_session_registrar);
  g_autoptr(FlPluginRegistrar) just_waveform_registrar =
      fl_plugin_registry_get_registrar_for_plugin(registry, "JustWaveformPlugin");
  just_waveform_plugin_register_with_registrar(just_waveform_registrar);
  g_autoptr(FlPluginRegistrar) media_kit_libs_linux_registrar =
      fl_plugin_registry_get_registrar_for_plugin(registry, "MediaKitLibsLinuxPlugin");
  media_kit_libs_linux_plugin_register_with_registrar(media_kit_libs_linux_registrar);
  g_autoptr(FlPluginRegistrar) on_audio_query_linux_registrar =
      fl_plugin_registry_get_registrar_for_plugin(registry, "OnAudioQueryLinuxPlugin");
  on_audio_query_linux_plugin_register_with_registrar(on_audio_query_linux_registrar);
}
