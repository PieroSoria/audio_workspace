/// Extracts waveform data from an audio file, suitable for visual rendering.
///
/// The same API is available on every platform:
///
/// ```dart
/// final bytes = await File('song.mp3').readAsBytes();
/// await for (final progress
///     in JustWaveform.extractFromBytes(bytes)) {
///   print(progress.progress);
///   if (progress.waveform != null) {
///     // Render progress.waveform!.
///   }
/// }
/// ```
///
/// Android, iOS, macOS, Windows and Linux decode with the native plugin, while
/// web decodes through WebAudio. The original `File`-based
/// [JustWaveform.extract] API remains available on every non-web platform.
library;

export 'src/models.dart';
export 'src/just_waveform_io.dart'
    if (dart.library.js_interop) 'src/just_waveform_web.dart';
