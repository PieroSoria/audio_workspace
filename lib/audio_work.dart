library;

import 'dart:io';

import 'package:audio_service/audio_service.dart' as audio_service;
import 'package:audio_session/audio_session.dart' as audio_session;
import 'package:just_audio/just_audio.dart' as just_audio;
import 'package:just_audio_media_kit/just_audio_media_kit.dart'
    as just_audio_media_kit;
import 'package:just_waveform/just_waveform.dart' as just_waveform;
import 'package:on_audio_query/on_audio_query.dart' as on_audio_query;

export 'package:audio_service/audio_service.dart';
export 'package:audio_session/audio_session.dart';
export 'package:just_audio/just_audio.dart';
export 'package:just_waveform/just_waveform.dart';
export 'package:on_audio_query/on_audio_query.dart';

abstract final class AudioWork {
  static const justAudio = JustAudioNamespace();
  static const audioQuery = AudioQueryNamespace();
  static const waveform = JustWaveformNamespace();
  static const audioSession = AudioSessionNamespace();
  static const audioService = AudioServiceNamespace();
}

class JustAudioNamespace {
  const JustAudioNamespace();

  static bool _desktopInitialized = false;

  /// En Linux el backend de `just_audio` es `media_kit` (GStreamer), que
  /// requiere inicializarse antes de crear el primer reproductor. En Windows
  /// se usa el plugin nativo `just_audio_windows`, que no necesita esto.
  static void _ensureDesktopBackend() {
    if (_desktopInitialized) {
      return;
    }
    _desktopInitialized = true;
    if (Platform.isLinux) {
      just_audio_media_kit.JustAudioMediaKit.ensureInitialized(
        linux: true,
        windows: false,
      );
    }
  }

  just_audio.AudioPlayer createPlayer({
    String? userAgent,
    bool handleInterruptions = true,
    bool androidApplyAudioAttributes = true,
    bool handleAudioSessionActivation = true,
    just_audio.AudioPipeline? audioPipeline,
    bool useLazyPreparation = true,
    just_audio.ShuffleOrder? shuffleOrder,
    int maxSkipsOnError = 0,
  }) {
    _ensureDesktopBackend();
    return just_audio.AudioPlayer(
      userAgent: userAgent,
      handleInterruptions: handleInterruptions,
      androidApplyAudioAttributes: androidApplyAudioAttributes,
      handleAudioSessionActivation: handleAudioSessionActivation,
      audioPipeline: audioPipeline,
      useLazyPreparation: useLazyPreparation,
      shuffleOrder: shuffleOrder,
      maxSkipsOnError: maxSkipsOnError,
    );
  }
}

class AudioQueryNamespace {
  const AudioQueryNamespace();

  on_audio_query.OnAudioQuery create() => on_audio_query.OnAudioQuery();
}

class JustWaveformNamespace {
  const JustWaveformNamespace();

  Stream<just_waveform.WaveformProgress> extract({
    required Uri input,
    required Uri output,
    just_waveform.WaveformZoom zoom =
        const just_waveform.WaveformZoom.pixelsPerSecond(100),
  }) {
    return just_waveform.JustWaveform.extract(
      audioInFile: File(input.toFilePath()),
      waveOutFile: File(output.toFilePath()),
      zoom: zoom,
    );
  }
}

class AudioSessionNamespace {
  const AudioSessionNamespace();

  Future<audio_session.AudioSession?> instance() =>
      audio_session.AudioSession.instance;

  Future<audio_session.AudioSessionConfiguration> configure(
    audio_session.AudioSessionConfiguration configuration,
  ) async {
    final session = await instance();
    if (session == null) {
      throw StateError('AudioSession is unavailable on this platform.');
    }
    await session.configure(configuration);
    return configuration;
  }
}

class AudioServiceNamespace {
  const AudioServiceNamespace();

  Future<T> initialize<T extends audio_service.AudioHandler>({
    required T Function() builder,
    audio_service.AudioServiceConfig? config,
  }) {
    return audio_service.AudioService.init<T>(builder: builder, config: config);
  }

  audio_service.AudioServiceConfig get config =>
      audio_service.AudioService.config;
}
