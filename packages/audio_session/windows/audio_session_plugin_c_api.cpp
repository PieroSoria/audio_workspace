// This file is generated and does not register plugins by itself; Flutter's
// tool generates the real registrant in the app's windows/ folder.
#include <flutter/plugin_registrar_windows.h>

#include "audio_session_plugin.h"

void AudioSessionPluginRegisterWithRegistrar(
    FlutterDesktopPluginRegistrarRef registrar) {
  audio_session::AudioSessionPlugin::RegisterWithRegistrar(
      flutter::PluginRegistrarManager::GetInstance()
          ->GetRegistrar<flutter::PluginRegistrarWindows>(registrar));
}
