# audio_workspace

Monorepositorio con los plugins de audio usados por mis apps Flutter, actualizados
para **Flutter 3.50** (Dart 3.14).

## Paquetes

| Paquete | Ruta | Versión |
| --- | --- | --- |
| `audio_work` | `.` | 1.0.0 |
| `audio_service` | `packages/audio_service/audio_service` | 0.18.19 |
| `audio_session` | `packages/audio_session` | 0.2.4 |
| `just_audio` | `packages/just_audio/just_audio` | 0.10.6 |
| `just_waveform` | `packages/just_waveform` | 0.0.7 |
| `on_audio_query` | `packages/on_audio_query/packages/on_audio_query` | 2.9.0 |

Cada plugin incluye sus implementaciones de plataforma y su app de ejemplo:

- `packages/audio_service/audio_service_platform_interface`, `packages/audio_service/audio_service_web`
- `packages/just_audio/just_audio_platform_interface`, `packages/just_audio/just_audio_web`, `packages/just_audio/just_audio_background`
- `packages/on_audio_query/packages/on_audio_query_android`,
  `packages/on_audio_query/packages/on_audio_query_ios`,
  `packages/on_audio_query/packages/on_audio_query_platform_interface`,
  `packages/on_audio_query/packages/on_audio_query_web`

## Requisitos

- Flutter `>=3.50.0` (probado con 3.50.2)
- Dart `^3.14.0`
- Android: compileSdk 36, minSdk 24, AGP 9.3.1, Gradle 9.5.0, Kotlin 2.4.20, Java 17
- iOS 15.0 / macOS 12.0

## Cambios principales de la migración

- Imports migrados de `package:flutter/material.dart` a `package:material_ui/material_ui.dart`
  y de `package:flutter/cupertino.dart` a `package:cupertino_ui/cupertino_ui.dart`.
- Eliminadas APIs deprecadas: `onReorder` → `onReorderItem`, `withOpacity` → `withValues`,
  `dart:html` → `package:web`.
- Configuraciones Android modernizadas a AGP 9.3.1 / Gradle 9.5.0 / Kotlin 2.4.20.
- Mínimos de iOS/macOS actualizados en podspecs, `Package.swift`, Podfiles y proyectos Xcode.
- `flutter analyze` limpio y tests/builds de ejemplo verificados.

> Nota: `audio_session` mantiene `compileSdk 35` para poder compilar junto a
> `just_audio 0.10.x`. Se puede subir a 36 cuando ambos se actualicen a la vez.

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
Tambien puedes importar directamente cualquier API original mediante el mismo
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

Si necesitas que las implementaciones de plataforma también salgan de este repo,
añade `dependency_overrides` con las rutas de
`packages/audio_service/audio_service_platform_interface`,
`packages/just_audio/just_audio_platform_interface`,
`packages/on_audio_query/packages/on_audio_query_web`, etc.

También puedes consumirlo como dependencia git indicando la ruta del paquete:

```yaml
dependencies:
  just_audio:
    git:
      url: https://github.com/PieroSoria/audio_workspace.git
      path: packages/just_audio/just_audio
```

## Ejemplos

```bash
cd packages/just_audio/just_audio/example && flutter run
cd packages/audio_service/audio_service/example && flutter run
cd packages/audio_session/example && flutter run
cd packages/just_waveform/example && flutter run
cd packages/on_audio_query/packages/on_audio_query/example && flutter run
```

## Verificación

- `flutter analyze` limpio en todos los paquetes y ejemplos.
- `flutter test` correcto en `audio_service`, `audio_service_platform_interface`,
  `just_audio`, `just_waveform`, `audio_session` y los ejemplos.
- `flutter build apk --debug` correcto en los ejemplos Android.
- `flutter build web` correcto en los ejemplos con soporte web.
