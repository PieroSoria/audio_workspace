// This file is generated and does not register plugins by itself; Flutter's
// tool generates the real registrant in the app's windows/ folder.
#include <flutter/plugin_registrar_windows.h>

#include "on_audio_query_windows_plugin.h"

void OnAudioQueryWindowsPluginRegisterWithRegistrar(
    FlutterDesktopPluginRegistrarRef registrar) {
  on_audio_query_windows::OnAudioQueryWindowsPlugin::RegisterWithRegistrar(
      flutter::PluginRegistrarManager::GetInstance()
          ->GetRegistrar<flutter::PluginRegistrarWindows>(registrar));
}