import 'dart:async';
import 'dart:developer';

import 'package:audio_service_platform_interface/audio_service_platform_interface.dart';
import 'package:dbus/dbus.dart';

import 'src/mpris_player.dart';

/// Linux MPRIS implementation of `audio_service`.
///
/// Registers the `org.mpris.MediaPlayer2` service on the Linux D-Bus session bus
/// so system media overlays, lock screen widgets, and hardware media keys can
/// display metadata and control audio playback.
class AudioServiceMpris extends AudioServicePlatform {
  static void registerWith() {
    AudioServicePlatform.instance = AudioServiceMpris();
  }

  DBusClient? _client;
  MprisMediaPlayerObject? _mprisObject;
  AudioHandlerCallbacks? _callbacks;

  String _currentTitle = '';
  String _currentArtist = '';
  String _currentAlbum = '';
  String _currentArtUrl = '';
  int _currentDurationUs = 0;
  String _currentId = '0';
  bool _playing = false;

  @override
  Future<void> configure(ConfigureRequest request) async {
    try {
      _client ??= DBusClient.session();
      final appName = request.config.androidNotificationChannelName.isNotEmpty
          ? request.config.androidNotificationChannelName
          : 'AudioService';

      _mprisObject ??= MprisMediaPlayerObject(
        identityName: appName,
        callbacks: _buildMprisCallbacks(),
      );

      await _client!.registerObject(_mprisObject!);
      final busName = 'org.mpris.MediaPlayer2.${_sanitizeBusName(appName)}';
      await _client!.requestName(busName, flags: {DBusRequestNameFlag.replaceExisting});
    } catch (e, stack) {
      log('AudioServiceMpris configure error: $e\n$stack');
    }
  }

  @override
  void setHandlerCallbacks(AudioHandlerCallbacks callbacks) {
    _callbacks = callbacks;
    _mprisObject?.updateCallbacks(_buildMprisCallbacks());
  }

  MprisCallbacks _buildMprisCallbacks() {
    return MprisCallbacks(
      onPlay: () async => _callbacks?.play(const PlayRequest()),
      onPause: () async => _callbacks?.pause(const PauseRequest()),
      onPlayPause: () async {
        if (_playing) {
          await _callbacks?.pause(const PauseRequest());
        } else {
          await _callbacks?.play(const PlayRequest());
        }
      },
      onStop: () async => _callbacks?.stop(const StopRequest()),
      onSkipToNext: () async => _callbacks?.skipToNext(const SkipToNextRequest()),
      onSkipToPrevious: () async => _callbacks?.skipToPrevious(const SkipToPreviousRequest()),
      onSeek: (position) async => _callbacks?.seek(SeekRequest(position: position)),
    );
  }

  @override
  Future<void> setState(SetStateRequest request) async {
    final state = request.state;
    final playing = state.playing;
    _playing = playing;
    final status = playing
        ? 'Playing'
        : (state.processingState == AudioProcessingStateMessage.idle ||
                state.processingState == AudioProcessingStateMessage.completed)
            ? 'Stopped'
            : 'Paused';

    final controls = state.controls.map((c) => c.action).toSet();
    final canPlay = controls.contains(MediaActionMessage.play);
    final canPause = controls.contains(MediaActionMessage.pause);
    final canGoNext = controls.contains(MediaActionMessage.skipToNext);
    final canGoPrevious = controls.contains(MediaActionMessage.skipToPrevious);
    final canSeek = controls.contains(MediaActionMessage.seek);

    _mprisObject?.updatePlaybackState(
      playbackStatus: status,
      positionUs: state.updatePosition.inMicroseconds,
      rate: state.speed,
      canPlay: canPlay,
      canPause: canPause,
      canGoNext: canGoNext,
      canGoPrevious: canGoPrevious,
      canSeek: canSeek,
    );
  }

  @override
  Future<void> setMediaItem(SetMediaItemRequest request) async {
    final item = request.mediaItem;

    _currentId = item.id;
    _currentTitle = item.title;
    _currentArtist = item.artist ?? '';
    _currentAlbum = item.album ?? '';
    _currentArtUrl = item.artUri?.toString() ?? '';
    _currentDurationUs = item.duration?.inMicroseconds ?? 0;

    _mprisObject?.updateMetadata(
      id: _currentId,
      title: _currentTitle,
      artist: _currentArtist,
      album: _currentAlbum,
      artUrl: _currentArtUrl,
      durationUs: _currentDurationUs,
    );
  }

  @override
  Future<void> setQueue(SetQueueRequest request) async {}

  @override
  Future<void> stopService(StopServiceRequest request) async {
    _playing = false;
    _mprisObject?.updatePlaybackState(
      playbackStatus: 'Stopped',
      positionUs: 0,
      rate: 1.0,
      canPlay: true,
      canPause: false,
      canGoNext: false,
      canGoPrevious: false,
      canSeek: false,
    );
  }

  String _sanitizeBusName(String name) {
    return name
        .replaceAll(RegExp(r'[^a-zA-Z0-9_]'), '_')
        .toLowerCase();
  }
}
