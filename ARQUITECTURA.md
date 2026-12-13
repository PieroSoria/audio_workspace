# Documentación técnica — `audio_workspace`

Este documento describe la arquitectura del monorepositorio `audio_workspace`
y explica cómo está organizado y funciona el código.

## 1. Visión general

`audio_workspace` es un **monorepositorio Flutter** que agrupa los plugins de
audio usados por las apps del autor, actualizados para **Flutter 3.50 / Dart
3.14**. Utiliza dos sistemas de trabajo combinados:

- **Dart workspaces** (declarados en el `pubspec.yaml` raíz con la clave
  `workspace:`), que resuelven las dependencias entre los 31 paquetes y
  ejemplos del repo de forma local.
- **Melos** (sección `melos:` del mismo `pubspec.yaml`), que orquesta tareas
  transversales como `analyze`, `test` y `format`.

No existe un `melos.yaml` ni workspaces anidados: toda la configuración vive en
el `pubspec.yaml` raíz.

## 2. Estructura del repositorio

```
audio_workspace/
├── pubspec.yaml            # Workspace raíz + configuración de Melos
├── lib/audio_work.dart     # Paquete unificador "audio_work"
├── example/                # App de ejemplo del paquete unificador
├── packages/
│   ├── audio_service/               # Reproducción en segundo plano
│   │   ├── audio_service/           # API principal ( federación de plugins )
│   │   ├── audio_service_platform_interface/
│   │   ├── audio_service_web/
│   │   └── audio_service_win/       # Implementación Windows (SMTC, vendorizada)
│   ├── audio_session/               # Configuración de sesión de audio (AVAudioSession)
│   ├── just_audio/                  # Reproductor de audio multiplataforma
│   │   ├── just_audio/              # API principal (player)
│   │   ├── just_audio_background/   # Integración con audio_service
│   │   ├── just_audio_platform_interface/
│   │   ├── just_audio_web/
│   │   ├── just_audio_windows/      # Implementación Windows (vendorizada)
│   │   ├── just_audio_media_kit/    # Implementación Linux (vendorizada)
│   │   ├── media_kit_libs_linux/    # Librerías nativas Linux (vendorizada)
│   │   └── media_kit_libs_windows_audio/  # Librerías nativas Windows (vendorizada)
│   ├── just_waveform/               # Extracción de formas de onda
│   └── on_audio_query/              # Consulta de la biblioteca musical del dispositivo
│       └── packages/
│           ├── on_audio_query/                 # API principal
│           ├── on_audio_query_android/         # Implementación Android
│           ├── on_audio_query_ios/             # Implementación iOS
│           ├── on_audio_query_web/             # Implementación Web
│           ├── on_audio_query_windows/         # Implementación Windows (WinRT/Win32)
│           ├── on_audio_query_macos/           # Implementación macOS (AVFoundation)
│           ├── on_audio_query_linux/           # Implementación Linux (GLib/TagLib)
│           └── on_audio_query_platform_interface/
```

Cada plugin sigue el patrón **federado** típico de Flutter:

1. **Paquete de API principal** — dependencias de `flutter` y de su
   *platform interface*, expone la API pública.
2. **`*_platform_interface`** — define la interfaz de plataforma mediante
   `PlatformInterface` y los métodos de canal (`MethodChannel`).
3. **Implementaciones de plataforma** — módulos Android (Kotlin), iOS/macOS
   (Swift), Windows/Linux (C++), o web (`package:web`), registrados tras
   `registerWith()`.

Las dependencias entre paquetes son siempre por **ruta local** (`path:`), y los
paquetes que dependen por ruta llevan `publish_to: none`. Los paquetes de
escritorio de terceros (`just_audio_windows`, `just_audio_media_kit`,
`media_kit_libs_linux`, `media_kit_libs_windows_audio` y `audio_service_win`)
están copiados dentro del repo con la misma configuración de workspace.

## 3. Los paquetes

| Paquete | Rol | Versión |
| --- | --- | --- |
| `audio_work` | Fachada unificadora que re-exporta todos los plugins y ofrece namespaces estáticos | 1.0.0 |
| `audio_service` | Control de reproducción en segundo plano, notificaciones Android y controles remotos | 0.18.19 |
| `audio_session` | Configuración de la sesión de audio (modo, categoría, activación) en iOS/macOS/Android | 0.2.4 |
| `just_audio` | Reproductor completo (sources, playlists, gaps, shuffle, pipelines) | 0.10.6 |
| `just_waveform` | Extracción de forma de onda (WAV) a partir de un archivo de audio | 0.0.7 |
| `on_audio_query` | Consulta de metadatos de la biblioteca musical del dispositivo | 2.9.0 |

## 4. El paquete unificador `audio_work`

El archivo [audio_work.dart](./lib/audio_work.dart) es el corazón de la capa de
abstracción del workspace. Hace tres cosas:

### 4.1 Re-exportación

Re-exporta la API pública de los cinco plugins para que el consumidor solo
necesite una dependencia:

```dart
export 'package:audio_service/audio_service.dart';
export 'package:audio_session/audio_session.dart';
export 'package:just_audio/just_audio.dart';
export 'package:just_waveform/just_waveform.dart';
export 'package:on_audio_query/on_audio_query.dart';
```

Los tipos originales (`AudioPlayer`, `AudioHandler`, `SongModel`, etc.) siguen
disponibles bajo sus nombres de siempre.

### 4.2 Clase `AudioWork` (fachada estática)

`AudioWork` es una clase `abstract final` que expone cinco namespaces `const`,
cada uno responsable de un plugin:

| Namespace | Plugin subyacente | Método principal |
| --- | --- | --- |
| `AudioWork.justAudio` | `just_audio` | `createPlayer(...)` — construye un `AudioPlayer` con parámetros razonables por defecto |
| `AudioWork.audioQuery` | `on_audio_query` | `create()` — instancia `OnAudioQuery` |
| `AudioWork.waveform` | `just_waveform` | `extract(input:, output:, zoom:)` — devuelve un `Stream<WaveformProgress>` |
| `AudioWork.audioSession` | `audio_session` | `instance()` / `configure(...)` — obtiene o configura la sesión |
| `AudioWork.audioService` | `audio_service` | `initialize<T>(builder:, config:)` — arranca el servicio con un handler |

### 4.3 Namespaces (clases `*Namespace`)

Cada namespace es una clase `const` con estado cero que adapta la API del
plugin original:

- **`JustAudioNamespace.createPlayer`** — delega en `just_audio.AudioPlayer`
  propagando parámetros (`userAgent`, `handleInterruptions`, `audioPipeline`,
  `maxSkipsOnError`, …). Los tipos de parámetros provienen del paquete
  original, así que no se pierde funcionalidad.
- **`AudioQueryNamespace.create`** — simple factoría de `OnAudioQuery()`.
- **`JustWaveformNamespace.extract`** — convierte `Uri` a `File` (con
  `toFilePath()`) y llama a `JustWaveform.extract`.
- **`AudioSessionNamespace`** — encapsula el hecho de que
  `AudioSession.instance` es nullable en algunas plataformas: `configure`
  lanza `StateError` si la sesión no está disponible.
- **`AudioServiceNamespace`** — expone `initialize` y el getter `config` del
  servicio, tipados contra `audio_service` para mantener compatibilidad de
  tipos.

El diseño de namespaces permite acceder a todo desde un solo objeto
(`AudioWork.justAudio.createPlayer()`) sin ocultar las APIs subyacentes: todo
está también exportado directamente.

## 5. Ejemplo de aplicación (`example/`)

[main.dart](./example/lib/main.dart) demuestra el flujo completo:

1. **Configuración de sesión**: `AudioWork.audioSession.configure(...)` con
   `AudioSessionConfiguration.music()` antes de reproducir.
2. **Reproducción**: crea un `AudioPlayer` con `AudioWork.justAudio.createPlayer()`
   y establece una fuente desde un asset (`AudioSource.asset`).
3. **Servicio en segundo plano**: inicializa `audio_service` con un
   `ExampleAudioHandler` (que envuelve al `AudioPlayer`) y una
   `AudioServiceConfig` con canal de notificación Android.
4. **Consulta de biblioteca**: `_query.checkAndRequest()` para pedir permiso y
   `querySongs()` para listar las canciones del dispositivo
   (`List<SongModel>`).
5. **Waveform**: copia el asset a un archivo temporal y consume el
   `Stream<WaveformProgress>` de `AudioWork.waveform.extract` para mostrar el
   progreso de extracción y los samples resultantes.

La UI usa `package:material_ui/material_ui.dart` (no `flutter/material.dart`),
parte de los cambios de la migración a Flutter 3.50.

## 6. Cambios de la migración a Flutter 3.50

- Imports de UI migrados: `flutter/material.dart` → `material_ui/material_ui.dart`
  y `flutter/cupertino.dart` → `cupertino_ui/cupertino_ui.dart`.
- APIs deprecadas reemplazadas: `onReorder` → `onReorderItem`,
  `withOpacity` → `withValues`, `dart:html` → `package:web`.
- Android: compileSdk 36, minSdk 24, AGP 9.3.1, Gradle 9.5.0, Kotlin 2.4.20,
  Java 17 (excepción: `audio_session` mantiene compileSdk 35 por compatibilidad
  con `just_audio` 0.10.x).
- iOS 15.0 / macOS 12.0 mínimos, actualizados en `Package.swift` y proyectos
  Xcode. La integración Apple es **solo Swift Package Manager**: no hay
  `Podfile`, `Podfile.lock`, `Pods/` ni referencias a CocoaPods.

## 7. Flujo de dependencias

```
audio_work (raíz, lib/)
 ├─→ audio_service ──→ audio_service_platform_interface, audio_service_web, audio_service_win
 ├─→ audio_session
 ├─→ just_audio ──→ just_audio_background, just_audio_platform_interface, just_audio_web,
 │                  just_audio_windows, just_audio_media_kit,
 │                  media_kit_libs_linux, media_kit_libs_windows_audio
 ├─→ just_waveform
 └─→ on_audio_query ──→ on_audio_query_android / _ios / _web / _windows / _macos / _linux
                        / _platform_interface
```

Todas las flechas son dependencias `path:` locales; `pub` resuelve los miembros
del workspace localmente. Un consumidor externo puede tomar solo el paquete
unificador (`audio_work`) o cualquier paquete individual vía Git con `path:`.

## 8. Matriz de soporte por plataforma

| Plataforma | just_audio | audio_service | audio_session | on_audio_query | just_waveform |
| --- | --- | --- | --- | --- | --- |
| Android | ✅ nativo | ✅ nativo | ✅ nativo | ✅ nativo | ✅ nativo |
| iOS | ✅ nativo | ✅ nativo | ✅ nativo | ✅ nativo | ✅ nativo (Darwin) |
| Web | ✅ just_audio_web | ✅ audio_service_web | ✅ (web API) | ✅ on_audio_query_web | ❌ solo MethodChannel móvil |
| Windows | ✅ just_audio_windows (WinRT) | ✅ audio_service_win (SMTC) | ⚪ sin impl (no-op en Dart) | ✅ on_audio_query_windows | ❌ sin impl desktop |
| Linux | ✅ just_audio_media_kit (GStreamer) | ✅ audio_service_mpris (MPRIS) | ⚪ sin impl (no-op en Dart) | ✅ on_audio_query_linux | ❌ sin impl desktop |
| macOS | ✅ nativo | ✅ nativo | ✅ nativo | ✅ on_audio_query_macos | ✅ vía Darwin |

Cómo se resuelve cada plataforma:

- **just_audio Windows**: `just_audio_windows` (C++/WinRT MediaPlayer) se
  registra sobre el mismo canal `com.ryanheise.just_audio.methods` que usa
  `MethodChannelJustAudio`, por lo que funciona con la platform interface local.
- **just_audio Linux**: `just_audio_media_kit` (GStreamer vía `media_kit`)
  implementa la misma `JustAudioPlatform` y se une al workspace por
  `resolution: workspace`, de modo que el token de `PlatformInterface`
  se verifica contra la interface local. `AudioWork.justAudio.createPlayer`
  inicializa el backend la primera vez que se crea un reproductor en Linux.
- **audio_service Windows**: `audio_service_win` declara
  `implements: audio_service` y registra `AudioServiceWin`
  (System Media Transport Controls: overlay de medios, teclas multimedia,
  pantalla de bloqueo) en `registerWith`.
- **audio_service Linux**: `audio_service_mpris` declara
  `implements: audio_service` y registra `AudioServiceMpris`, que publica el
  servicio `org.mpris.MediaPlayer2` en D-Bus. Los controles de medios, el
  teclado multimedia y la posición/estado se sincronizan con MPRIS.
- **audio_session en desktop**: no existe implementación nativa; `instance()`
  devuelve una sesión cuyo canal falla silenciosamente y la configuración queda
  solo en memoria. La reproducción no se ve afectada.
- **on_audio_query Windows**: plugin C++/Win32 que escanea las carpetas conocidas
  de música, lee propiedades del sistema (`PKEY_*`), duración, pista, compositor
  y artwork embebido (`PKEY_ThumbnailStream`). Las playlists viven en memoria.
- **on_audio_query macOS**: plugin Swift sobre AVFoundation. Escanea `~/Music` y
  `/Users/Shared/Music`, lee metadatos comunes y artwork, y expone el mismo canal
  y modelos. Las playlists viven en memoria.
- **on_audio_query Linux**: plugin C++/GTK-GLib. Escanea el directorio de música
  del usuario, lee etiquetas con TagLib si está disponible (si no, usa el nombre
  del archivo) y devuelve `null` en `queryArtwork`. Las playlists viven en
  memoria.
- **just_waveform en desktop**: no tiene implementación nativa de escritorio;
  `extract()` lanza `MissingPluginException` en Windows/Linux. macOS usa el
  código Darwin compartido con iOS.

Los IDs de `on_audio_query` en escritorio se calculan con FNV-1a de 31 bits sobre
la ruta del archivo o sobre `album\x1fnombre\x1fartista`, `artist\x1fnombre` y
`genre\x1fnombre`. Son deterministas y estables entre llamadas.

## 9. Desarrollo y verificación

```powershell
dart run melos bootstrap   # resuelve e instala todo el workspace
dart run melos run analyze # flutter analyze en los 31 miembros
dart run melos run test    # tests de cada paquete con directorio test/
dart run melos run format  # dart format en todos los paquetes
```

Estado de verificación documentado en el [README](./README.md): `analyze`
limpio, tests correctos, `flutter build apk --debug` correcto en los seis
ejemplos y `flutter build web` correcto donde hay soporte web.

Adicionalmente verificado en esta máquina (Windows):
`flutter build windows --debug` del ejemplo `example/` es correcto con
`just_audio_windows`, `media_kit_libs_windows_audio`, `audio_service_win` y
`on_audio_query_windows` conectados. El CMake del ejemplo define
`_SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS` porque MSVC 14.51
(VS 2026) marca como error los headers experimentales de coroutines que
`audio_service_win` arrastra transitivamente vía los headers de WinRT.

La implementación nativa de macOS no se pudo compilar en esta máquina; su
código se validó de forma estática (revisión de APIs, canal y modelos). Linux
sí quedó verificado en WSL2 (Ubuntu 26.04, Flutter 3.50.3 stable / Dart 3.14.3):
`flutter analyze` limpio, `flutter test` y `flutter build linux --debug`
correctos en `packages/audio_session/example`, y también
`flutter build linux --debug` correcto en `example/` (que ahora incluye su
carpeta `linux/` y enlaza `on_audio_query_linux`, `media_kit_libs_linux` y
`audio_service_mpris`). El binario GTK de `audio_session` arranca con
`AudioSession.instance`/`configure`/`setActive`/`getDevices` operando en
modo no-op (sin impl nativa de audio_session en Linux, por diseño). En
Linux, `on_audio_query_linux` detecta TagLib en tiempo de configuración de
CMake y es opcional; el ejemplo raíz no se ejecutó por no haber servidor
gráfico en WSL2.