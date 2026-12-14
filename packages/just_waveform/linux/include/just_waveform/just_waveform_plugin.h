#ifndef FLUTTER_PLUGIN_JUST_WAVEFORM_PLUGIN_H_
#define FLUTTER_PLUGIN_JUST_WAVEFORM_PLUGIN_H_

#include <flutter_linux/flutter_linux.h>

#ifdef FLUTTER_PLUGIN_IMPL
#define FLUTTER_PLUGIN_EXPORT __attribute__((visibility("default")))
#else
#define FLUTTER_PLUGIN_EXPORT
#endif

G_BEGIN_DECLS

FLUTTER_PLUGIN_EXPORT void just_waveform_plugin_register_with_registrar(
    FlPluginRegistrar* registrar);

G_END_DECLS

#endif  // FLUTTER_PLUGIN_JUST_WAVEFORM_PLUGIN_H_
