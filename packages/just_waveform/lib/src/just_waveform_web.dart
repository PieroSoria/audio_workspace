import 'dart:async';
import 'dart:js_interop';
import 'dart:typed_data';

import 'package:web/web.dart' as web;

import 'models.dart';

/// A utility for extracting a [Waveform] from an audio file suitable for visual
/// rendering.
///
/// On web the extraction is performed in Dart on top of WebAudio
/// (`AudioContext.decodeAudioData`), so there is no native plugin involved.
/// The supported containers are the ones the browser can decode (MP3, WAV,
/// FLAC, Ogg, AAC/M4A, ...).
class JustWaveform {
  /// Extract a [Waveform] from an in-memory audio file.
  ///
  /// This is the cross-platform entry point: it works on Android, iOS, macOS,
  /// Windows, Linux and web. Temporary files are created and removed
  /// automatically.
  static Stream<WaveformProgress> extractFromBytes(
    Uint8List audioBytes, {
    WaveformZoom zoom = const WaveformZoom.pixelsPerSecond(100),
  }) async* {
    yield WaveformProgress(0.0, null);

    final context = web.AudioContext();
    try {
      final buffer = await context
          .decodeAudioData(Uint8List.fromList(audioBytes).buffer.toJS)
          .toDart;
      yield* _buildWaveform(buffer, zoom);
    } finally {
      unawaited(_close(context));
    }
  }

  static Future<void> _close(web.AudioContext context) async {
    try {
      await context.close().toDart;
    } catch (_) {
      // The context may already be closed.
    }
  }

  /// Converts a WebAudio [buffer] into [Waveform] data, emitting progress while
  /// the min/max pairs are computed.
  static Stream<WaveformProgress> _buildWaveform(
    web.AudioBuffer buffer,
    WaveformZoom zoom,
  ) async* {
    final sampleRate = buffer.sampleRate.round();
    final channels = buffer.numberOfChannels;
    final frames = buffer.length;
    final samplesPerPixel = zoom.resolveSamplesPerPixel(sampleRate);
    final pixelCount = frames ~/ samplesPerPixel;

    final channelData = List<Float32List>.generate(
      channels,
      (index) => buffer.getChannelData(index).toDart,
    );

    final data = Int16List(pixelCount * 2);
    const progressStep = 1 << 20;
    var nextProgressFrame = progressStep;

    for (var pixel = 0; pixel < pixelCount; pixel++) {
      final start = pixel * samplesPerPixel;
      final end = start + samplesPerPixel;
      var minSample = 32767.0;
      var maxSample = -32768.0;
      for (var frame = start; frame < end; frame++) {
        var sample = 0.0;
        for (final channel in channelData) {
          sample += channel[frame];
        }
        sample /= channels;
        if (sample < minSample) minSample = sample;
        if (sample > maxSample) maxSample = sample;
      }
      data[pixel * 2] = (minSample * 32767.0).round().clamp(-32768, 32767);
      data[pixel * 2 + 1] = (maxSample * 32767.0).round().clamp(-32768, 32767);

      if (end >= nextProgressFrame) {
        nextProgressFrame = end + progressStep;
        yield WaveformProgress(
          pixelCount == 0 ? 1.0 : pixel / pixelCount,
          null,
        );
        await Future<void>.delayed(Duration.zero);
      }
    }

    yield WaveformProgress(
      1.0,
      Waveform(
        version: 1,
        flags: 0,
        sampleRate: sampleRate,
        samplesPerPixel: samplesPerPixel,
        length: pixelCount,
        data: data,
      ),
    );
  }
}
