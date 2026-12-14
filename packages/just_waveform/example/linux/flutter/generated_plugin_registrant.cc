//
//  Generated file. Do not edit.
//

// clang-format off

#include "generated_plugin_registrant.h"

#include <just_waveform/just_waveform_plugin.h>

void fl_register_plugins(FlPluginRegistry* registry) {
  g_autoptr(FlPluginRegistrar) just_waveform_registrar =
      fl_plugin_registry_get_registrar_for_plugin(registry, "JustWaveformPlugin");
  just_waveform_plugin_register_with_registrar(just_waveform_registrar);
}
