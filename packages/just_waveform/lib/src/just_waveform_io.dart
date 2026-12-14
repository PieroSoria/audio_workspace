import 'dart:async';
import 'dart:io';
import 'dart:typed_data';

import 'package:flutter/services.dart';
import 'package:path/path.dart' as p;

import 'models.dart';

/// A utility for extracting a [Waveform] from an audio file suitable for visual
/// rendering.
///
/// On Android, iOS, macOS, Windows and Linux the audio is decoded by the
/// platform implementation. Web uses the `just_waveform_web` counterpart of
/// this library (selected automatically), which decodes through WebAudio.
class JustWaveform {
  static final _channel = const MethodChannel('com.ryanheise.just_waveform')
    ..setMethodCallHandler((MethodCall call) async {
      switch (call.method) {
        case 'onProgress':
          final args = call.arguments;
          int progress = args['progress'] as int;
          String waveOutFilePath = args['waveOutFile'] as String;
          final progressController = _progressControllers[waveOutFilePath];
          if (progressController == null) break;
          if (progressController.isClosed) break;

          Waveform? waveform;

          try {
            if (progress == 100) {
              waveform = await parse(File(waveOutFilePath));
            }

            progressController.add(WaveformProgress(progress / 100, waveform));
            if (progress == 100) {
              progressController.close();
              _progressControllers.remove(waveOutFilePath);
            }
          } on RangeError {
            // If the waveform file is too short.
            progressController.add(WaveformProgress(progress / 100, waveform));
            progressController.close();
            _progressControllers.remove(waveOutFilePath);
          } catch (e, stackTrace) {
            progressController.addError(e, stackTrace);
            progressController.close();
            _progressControllers.remove(waveOutFilePath);
          }
          break;
      }
    });

  static final _progressControllers =
      <String, StreamController<WaveformProgress>>{};

  /// Extract a [Waveform] from [audioInFile] and write it to [waveOutFile] at
  /// the specified [zoom] level.
  // XXX: It would be better to return a stream of the actual [Waveform], with
  // progress => wave.data.length / (wave.length*2)
  static Stream<WaveformProgress> extract({
    required File audioInFile,
    required File waveOutFile,
    WaveformZoom zoom = const WaveformZoom.pixelsPerSecond(100),
  }) {
    final progressController = StreamController<WaveformProgress>.broadcast();
    _progressControllers[waveOutFile.path] = progressController;

    progressController.add(WaveformProgress(0.0, null));
    _channel
        .invokeMethod<void>('extract', {
          'audioInPath': audioInFile.path,
          'waveOutPath': waveOutFile.path,
          'samplesPerPixel': zoom.samplesPerPixel,
          'pixelsPerSecond': zoom.pixelsPerSecond,
        })
        .then<void>(
          (_) {},
          onError: (Object error, StackTrace stackTrace) {
            if (!progressController.isClosed) {
              progressController.addError(error, stackTrace);
              progressController.close();
            }
            _progressControllers.remove(waveOutFile.path);
          },
        );
    return progressController.stream;
  }

  /// Extract a [Waveform] from an in-memory audio file.
  ///
  /// This is the cross-platform entry point: it works on Android, iOS, macOS,
  /// Windows, Linux and web. Temporary files are created and removed
  /// automatically.
  static Stream<WaveformProgress> extractFromBytes(
    Uint8List audioBytes, {
    WaveformZoom zoom = const WaveformZoom.pixelsPerSecond(100),
  }) async* {
    final directory = await Directory.systemTemp.createTemp('just_waveform_');
    try {
      final audioFile = File(
        p.join(directory.path, 'input${_extensionFor(audioBytes)}'),
      );
      await audioFile.writeAsBytes(audioBytes, flush: true);
      final waveFile = File(p.join(directory.path, 'waveform.wave'));
      yield* extract(audioInFile: audioFile, waveOutFile: waveFile, zoom: zoom);
    } finally {
      try {
        await directory.delete(recursive: true);
      } catch (_) {
        // Nothing to clean up if the directory is already gone.
      }
    }
  }

  /// Reads [Waveform] data from an audiowaveform-formatted data file.
  static Future<Waveform> parse(File waveformFile) async {
    final bytes = Uint8List.fromList(await waveformFile.readAsBytes()).buffer;
    const headerLength = 20;
    final header = Uint32List.view(bytes, 0, headerLength);
    final flags = header[1];
    final data = flags == 0
        ? Int16List.view(bytes, headerLength ~/ 2)
        : Int8List.view(bytes, headerLength);
    return Waveform(
      version: header[0],
      flags: flags,
      sampleRate: header[2],
      samplesPerPixel: header[3],
      length: header[4],
      data: data,
    );
  }

  /// Guesses a file extension from the audio container magic bytes so that
  /// platform extractors that rely on the extension keep working.
  static String _extensionFor(Uint8List bytes) {
    bool startsWith(List<int> signature, [int offset = 0]) {
      if (bytes.length < offset + signature.length) return false;
      for (var i = 0; i < signature.length; i++) {
        if (bytes[offset + i] != signature[i]) return false;
      }
      return true;
    }

    if (startsWith(const [0x49, 0x44, 0x33])) return '.mp3'; // ID3
    if (bytes.length > 1 && bytes[0] == 0xFF && (bytes[1] & 0xE0) == 0xE0) {
      return '.mp3';
    }
    if (startsWith(const [0x66, 0x4C, 0x61, 0x43])) return '.flac'; // fLaC
    if (startsWith(const [0x52, 0x49, 0x46, 0x46])) return '.wav'; // RIFF
    if (startsWith(const [0x4F, 0x67, 0x67, 0x53])) return '.ogg'; // OggS
    if (startsWith(const [0x66, 0x74, 0x79, 0x70], 4)) return '.m4a'; // ftyp
    if (startsWith(const [0x23, 0x21, 0x41, 0x4D, 0x52])) return '.amr';
    return '.audio';
  }
}
