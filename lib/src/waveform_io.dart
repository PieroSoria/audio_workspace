import 'dart:io';
import 'dart:typed_data';

import 'package:just_waveform/just_waveform.dart';

/// IO implementation of the waveform helpers exposed by `AudioWork`.
Stream<WaveformProgress> extract({
  required Uri input,
  required Uri output,
  WaveformZoom zoom = const WaveformZoom.pixelsPerSecond(100),
}) {
  return JustWaveform.extract(
    audioInFile: File(input.toFilePath()),
    waveOutFile: File(output.toFilePath()),
    zoom: zoom,
  );
}

Stream<WaveformProgress> extractFromBytes(
  Uint8List bytes, {
  WaveformZoom zoom = const WaveformZoom.pixelsPerSecond(100),
}) {
  return JustWaveform.extractFromBytes(bytes, zoom: zoom);
}
