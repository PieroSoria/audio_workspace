// This file is generated and does not register plugins by itself; Flutter's
// tool generates the real registrant in the app's windows/ folder.
#include <flutter/plugin_registrar_windows.h>

#include "just_waveform_plugin.h"

void JustWaveformPluginRegisterWithRegistrar(
    FlutterDesktopPluginRegistrarRef registrar) {
  just_waveform::JustWaveformPlugin::RegisterWithRegistrar(
      flutter::PluginRegistrarManager::GetInstance()
          ->GetRegistrar<flutter::PluginRegistrarWindows>(registrar));
}
