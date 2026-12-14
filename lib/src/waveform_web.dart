import 'dart:typed_data';

import 'package:just_waveform/just_waveform.dart';

/// Web has no file system access, so only the in-memory entry point works.
Stream<WaveformProgress> extract({
  required Uri input,
  required Uri output,
  WaveformZoom zoom = const WaveformZoom.pixelsPerSecond(100),
}) {
  throw UnsupportedError(
    'JustWaveform.extract needs file paths and is unavailable on web. '
    'Use JustWaveform.extractFromBytes instead.',
  );
}

Stream<WaveformProgress> extractFromBytes(
  Uint8List bytes, {
  WaveformZoom zoom = const WaveformZoom.pixelsPerSecond(100),
}) {
  return JustWaveform.extractFromBytes(bytes, zoom: zoom);
}
