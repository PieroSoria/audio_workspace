# audio_workspace

Monorepositorio con los plugins de audio usados por mis apps Flutter, actualizados
para **Flutter 3.50** (Dart 3.14). Todo el código vive en un único workspace de
Dart/Melos y las dependencias internas se resuelven por `path:`.

## Paquetes

| Paquete | Ruta | Versión |
| --- | --- | --- |
| `audio_work` (fachada) | `.` | 1.0.0 |
| `audio_service` | `packages/audio_service/audio_service` | 0.18.19 |
| `audio_session` | `packages/audio_session` | 0.2.4 |
| `just_audio` | `packages/just_audio/just_audio` | 0.10.6 |
| `just_waveform` | `packages/just_waveform` | 0.0.7 |
| `on_audio_query` | `packages/on_audio_query/packages/on_audio_query` | 2.9.0 |

Cada plugin incluye sus implementaciones de plataforma y su app de ejemplo:

- `packages/audio_service/audio_service_platform_interface`, `packages/audio_service/audio_service_web`,
  `packages/audio_service/audio_service_win`, `packages/audio_service/audio_service_mpris`
- `packages/just_audio/just_audio_platform_interface`, `packages/just_audio/just_audio_web`, `packages/just_audio/just_audio_background`
- `packages/on_audio_query/packages/on_audio_query_android`,
  `packages/on_audio_query/packages/on_audio_query_ios`,
  `packages/on_audio_query/packages/on_audio_query_web`,
  `packages/on_audio_query/packages/on_audio_query_windows`,
  `packages/on_audio_query/packages/on_audio_query_macos`,
  `packages/on_audio_query/packages/on_audio_query_linux`,
  `packages/on_audio_query/packages/on_audio_query_platform_interface`

> `audio_work` es el nombre del paquete fachada; el repositorio y el workspace
> Melos se llaman `audio_workspace`.

### Paquetes de escritorio vendorizados

Para no depender de versiones publicadas en pub.dev, estos paquetes se copiaron
al repo y se adaptaron para el workspace (`resolution: workspace`,
`publish_to: none`, dependencias internas por `path:`):

| Paquete | Ruta | Uso |
| --- | --- | --- |
| `just_audio_windows` | `packages/just_audio/just_audio_windows` | `just_audio` en Windows (WinRT) |
| `just_audio_media_kit` | `packages/just_audio/just_audio_media_kit` | `just_audio` en Linux (GStreamer) |
| `media_kit_libs_linux` | `packages/just_audio/media_kit_libs_linux` | Librerías nativas de media_kit en Linux |
| `media_kit_libs_windows_audio` | `packages/just_audio/media_kit_libs_windows_audio` | Librerías nativas de media_kit en Windows |
| `audio_service_win` | `packages/audio_service/audio_service_win` | `audio_service` en Windows (SMTC) |

## Requisitos

- Flutter `>=3.50.0` (probado con 3.50.2)
- Dart `^3.14.0`
- Android: compileSdk 36, minSdk 24, AGP 9.3.1, Gradle 9.5.0, Kotlin 2.4.20, Java 17
- iOS 15.0 / macOS 12.0
- **Swift Package Manager únicamente**: no hay `Podfile`, `Podfile.lock` ni
  `Pods/` en ningún proyecto.
- Windows: MSVC (VS 2026/18); el CMake del ejemplo define
  `_SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS` (ver
  [ARQUITECTURA.md](./ARQUITECTURA.md))
- Linux: GStreamer (vía `media_kit_libs_linux`) y, opcionalmente, TagLib para
  que `on_audio_query_linux` lea etiquetas reales. Si TagLib no está instalado,
  el plugin usa el nombre del archivo.

## Soporte por plataforma

| Plataforma | just_audio | audio_service | audio_session | on_audio_query | just_waveform |
| --- | --- | --- | --- | --- | --- |
| Android | ✅ | ✅ | ✅ | ✅ | ✅ |
| iOS | ✅ | ✅ | ✅ | ✅ | ✅ |
| Web | ✅ | ✅ | ✅ | ✅ | ❌ |
| Windows | ✅ (WinRT) | ✅ (SMTC) | ⚪ no-op | ✅ | ❌ |
| Linux | ✅ (GStreamer) | ✅ (MPRIS D-Bus) | ⚪ no-op | ✅ (sin artwork) | ❌ |
| macOS | ✅ | ✅ | ✅ | ✅ | ✅ |

`audio_session` en Windows/Linux corre sin canal nativo: la configuración queda
en memoria y la reproducción funciona en primer plano. `audio_service` en Linux
usa `audio_service_mpris` (servicio `org.mpris.MediaPlayer2` en D-Bus), por lo
que los controles de medios del escritorio funcionan; en Windows usa SMTC.

### `on_audio_query` en escritorio

Las implementaciones de Windows, macOS y Linux son nativas y comparten el mismo
canal (`com.lucasjosino.on_audio_query`) y los mismos modelos que Android/iOS:

- Escanean recursivamente las carpetas de música del usuario (`Music` en
  Windows/Linux, `~/Music` y `/Users/Shared/Music` en macOS).
- Leen metadatos reales: propiedades del sistema/AVFoundation/TagLib.
- Los IDs de canciones, álbumes, artistas y géneros son hashes FNV-1a estables
  calculados a partir de la ruta o del nombre, de modo que no cambian entre
  llamadas.
- Las playlists se mantienen **en memoria durante la sesión de la app**; no se
  persisten en disco. El CRUD completo funciona, pero se pierde al cerrar.
- `on_audio_query_linux` devuelve `null` en `queryArtwork` (sin extracción de
  carátulas por ahora); Windows y macOS sí devuelven artwork embebido.

La matriz ampliada y la explicación de cada implementación están en
[ARQUITECTURA.md](./ARQUITECTURA.md).

## Cambios principales de la migración

- Imports migrados de `package:flutter/material.dart` a `package:material_ui/material_ui.dart`
  y de `package:flutter/cupertino.dart` a `package:cupertino_ui/cupertino_ui.dart`.
- Eliminadas APIs deprecadas: `onReorder` → `onReorderItem`, `withOpacity` → `withValues`,
  `dart:html` → `package:web`.
- Configuraciones Android modernizadas a AGP 9.3.1 / Gradle 9.5.0 / Kotlin 2.4.20.
- Mínimos de iOS/macOS actualizados en `Package.swift` y proyectos Xcode.
- CocoaPods eliminado por completo; la integración Apple es solo SPM.
- `flutter analyze` limpio y tests/builds de ejemplo verificados.

> Nota: `audio_session` mantiene `compileSdk 35` para poder compilar junto a
> `just_audio 0.10.x`. Se puede subir a 36 cuando ambos se actualicen a la vez.

## Desarrollo en el monorepo

Todo el repo es un único workspace de Dart/Melos. La configuración vive en el
`pubspec.yaml` raíz:

- `workspace:` lista los 31 paquetes y ejemplos.
- La sección `melos:` define el nombre, el repositorio y los scripts.

No hay `melos.yaml` ni workspaces anidados. Los paquetes y ejemplos dependen
entre sí por `path:` y las implementaciones de plataforma también salen del
repo (pub resuelve los miembros del workspace localmente).

```powershell
dart run melos bootstrap   # resuelve todo el workspace
dart run melos run analyze
dart run melos run test
dart run melos run format
```

Los paquetes con dependencias `path:` llevan `publish_to: none`, ya que no se
pueden publicar tal cual en pub.dev.

## Uso desde una app Flutter

### Paquete unificado con `audio_work`

Desde otra aplicación, declara una sola dependencia Git:

```yaml
dependencies:
  audio_work:
    git:
      url: https://github.com/PieroSoria/audio_workspace.git
      ref: main
```

Importa el paquete y accede a cada plugin desde `AudioWork`:

```dart
import 'package:audio_work/audio_work.dart';

final player = AudioWork.justAudio.createPlayer();
final query = AudioWork.audioQuery.create();
final session = await AudioWork.audioSession.instance();
```

Cada entrada conserva los tipos y APIs exportados por su plugin original.
También puedes importar directamente cualquier API original mediante el mismo
paquete, sin dividir dependencias.

El proyecto [example/](./example/) muestra reproducción, servicio en segundo
plano, consulta de canciones y extracción de waveform:

```powershell
cd example
flutter run
```

Clona este repositorio y apunta las dependencias a las carpetas locales. Por ejemplo,
en el `pubspec.yaml` de tu app:

```yaml
dependencies:
  audio_service:
    path: ../audio_workspace/packages/audio_service/audio_service
  audio_session:
    path: ../audio_workspace/packages/audio_session
  just_audio:
    path: ../audio_workspace/packages/just_audio/just_audio
  just_audio_background:
    path: ../audio_workspace/packages/just_audio/just_audio_background
  just_waveform:
    path: ../audio_workspace/packages/just_waveform
  on_audio_query:
    path: ../audio_workspace/packages/on_audio_query/packages/on_audio_query
```

Cada plugin ya depende por ruta de sus implementaciones de plataforma, así que
las versiones locales de `audio_service_web`, `audio_service_platform_interface`,
`audio_service_win`, `just_audio_web`, `just_audio_platform_interface`,
`just_audio_windows`, `just_audio_media_kit`, `media_kit_libs_linux`,
`media_kit_libs_windows_audio`, `on_audio_query_android`, `on_audio_query_ios`,
`on_audio_query_web`, `on_audio_query_windows`, `on_audio_query_macos`,
`on_audio_query_linux` y `on_audio_query_platform_interface` se usan
automáticamente.

También puedes consumirlo como dependencia git indicando la ruta del paquete:

```yaml
dependencies:
  just_audio:
    git:
      url: https://github.com/PieroSoria/audio_workspace.git
      path: packages/just_audio/just_audio
```

## Ejemplos

Todos los ejemplos pertenecen al workspace. Tras `dart run melos bootstrap`,
puedes ejecutar cualquiera de ellos:

```bash
cd packages/just_audio/just_audio/example && flutter run
cd packages/audio_service/audio_service/example && flutter run
cd packages/audio_session/example && flutter run
cd packages/just_waveform/example && flutter run
cd packages/just_audio/just_audio_background/example && flutter run
cd packages/on_audio_query/packages/on_audio_query/example && flutter run
```

## Verificación

- `dart run melos run analyze` limpio en los 31 miembros del workspace.
- `dart run melos run test` correcto en todos los paquetes con tests.
- `flutter build apk --debug` correcto en el ejemplo raíz.
- `flutter build windows --debug` correcto en el ejemplo raíz (incluye
  `just_audio_windows`, `media_kit_libs_windows_audio`, `audio_service_win` y
  `on_audio_query_windows`).
- `flutter build linux --debug` correcto en WSL2 (Ubuntu 26.04, Flutter 3.50.3)
  para el ejemplo raíz (incluye `on_audio_query_linux`,
  `media_kit_libs_linux` y `audio_service_mpris`) y para el ejemplo de
  `audio_session`.
- `flutter build web` correcto en el ejemplo de `on_audio_query`.
- macOS/iOS no se pueden compilar en esta máquina (Windows); su código se validó
  de forma estática. Linux se compiló, aunque no se ejecutó la app por no haber
  servidor gráfico en WSL2.
