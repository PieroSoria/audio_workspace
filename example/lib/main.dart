import 'dart:async';
import 'dart:io';

import 'package:audio_work/audio_work.dart' as audio;
import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';

const _audioAsset = 'assets/nature.mp3';

Future<void> main() async {
  WidgetsFlutterBinding.ensureInitialized();
  await audio.AudioWork.audioSession.configure(
    const audio.AudioSessionConfiguration.music(),
  );

  final player = audio.AudioWork.justAudio.createPlayer();
  String? message;
  try {
    await player.setAudioSource(audio.AudioSource.asset(_audioAsset));
  } catch (error) {
    // En Linux el backend de `just_audio` necesita `libmpv`; si falta, la app
    // sigue funcionando y muestra el error en vez de terminar.
    message = 'Could not load the bundled audio: $error';
  }

  final handler = await audio.AudioWork.audioService.initialize(
    builder: () => ExampleAudioHandler(player),
    config: const audio.AudioServiceConfig(
      androidNotificationChannelId: 'com.pierosoria.audio_work.channel',
      androidNotificationChannelName: 'Audio Work example',
      androidNotificationOngoing: true,
    ),
  );

  runApp(AudioWorkExample(handler: handler, message: message));
}

class AudioWorkExample extends StatelessWidget {
  const AudioWorkExample({required this.handler, this.message, super.key});

  final ExampleAudioHandler handler;
  final String? message;

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'Audio Work example',
      theme: ThemeData(colorSchemeSeed: Colors.deepPurple),
      home: ExamplePage(handler: handler, initialMessage: message),
    );
  }
}

class ExamplePage extends StatefulWidget {
  const ExamplePage({required this.handler, this.initialMessage, super.key});

  final ExampleAudioHandler handler;
  final String? initialMessage;

  @override
  State<ExamplePage> createState() => _ExamplePageState();
}

class _ExamplePageState extends State<ExamplePage> {
  final _query = audio.AudioWork.audioQuery.create();
  List<audio.SongModel> _songs = const [];
  StreamSubscription<audio.WaveformProgress>? _waveformSubscription;
  double _waveformProgress = 0;
  int? _waveformSamples;
  String? _message;
  bool _loadingSongs = false;
  bool _loadingWaveform = false;

  @override
  void initState() {
    super.initState();
    _message = widget.initialMessage;
  }

  Future<void> _loadSongs() async {
    setState(() {
      _loadingSongs = true;
      _message = null;
    });

    try {
      final hasPermission = await _query.checkAndRequest();
      if (!hasPermission) {
        setState(() => _message = 'Music library permission was not granted.');
        return;
      }

      final songs = await _query.querySongs();
      setState(() {
        _songs = songs;
        _message = songs.isEmpty ? 'No songs were found on this device.' : null;
      });
    } catch (error) {
      if (mounted) {
        setState(() => _message = 'Could not query the music library: $error');
      }
    } finally {
      if (mounted) setState(() => _loadingSongs = false);
    }
  }

  Future<void> _extractWaveform() async {
    setState(() {
      _loadingWaveform = true;
      _waveformProgress = 0;
      _waveformSamples = null;
      _message = null;
    });

    try {
      final asset = await rootBundle.load(_audioAsset);
      final input = File('${Directory.systemTemp.path}/audio_work_sample.mp3');
      final output = File(
        '${Directory.systemTemp.path}/audio_work_sample.wave',
      );
      await input.writeAsBytes(
        asset.buffer.asUint8List(asset.offsetInBytes, asset.lengthInBytes),
        flush: true,
      );

      await _waveformSubscription?.cancel();
      _waveformSubscription = audio.AudioWork.waveform
          .extract(input: input.uri, output: output.uri)
          .listen(
            (event) {
              if (!mounted) return;
              setState(() {
                _waveformProgress = event.progress;
                _waveformSamples = event.waveform?.length ?? _waveformSamples;
                if (event.waveform != null) _loadingWaveform = false;
              });
            },
            onError: (Object error) {
              if (!mounted) return;
              setState(() {
                _loadingWaveform = false;
                _message = 'Could not extract waveform: $error';
              });
            },
            onDone: () {
              if (mounted) setState(() => _loadingWaveform = false);
            },
          );
    } catch (error) {
      if (mounted) {
        setState(() {
          _loadingWaveform = false;
          _message = 'Could not prepare waveform input: $error';
        });
      }
    }
  }

  @override
  void dispose() {
    unawaited(_waveformSubscription?.cancel());
    unawaited(widget.handler.dispose());
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(title: const Text('Audio Work example')),
      body: ListView(
        padding: const EdgeInsets.all(16),
        children: [
          Text(
            'Unified package',
            style: Theme.of(context).textTheme.titleLarge,
          ),
          const Text(
            'This app imports audio_work once and uses AudioWork to reach '
            'the audio plugins.',
          ),
          const SizedBox(height: 20),
          _Section(
            title: 'just_audio + audio_service',
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                const Text('Bundled sample: nature.mp3'),
                StreamBuilder<audio.PlaybackState>(
                  stream: widget.handler.playbackState,
                  builder: (context, snapshot) {
                    final playing = snapshot.data?.playing ?? false;
                    return Row(
                      children: [
                        IconButton(
                          tooltip: playing ? 'Pause' : 'Play',
                          onPressed: playing
                              ? widget.handler.pause
                              : widget.handler.play,
                          icon: Icon(playing ? Icons.pause : Icons.play_arrow),
                        ),
                        IconButton(
                          tooltip: 'Stop',
                          onPressed: widget.handler.stop,
                          icon: const Icon(Icons.stop),
                        ),
                        Text(playing ? 'Playing' : 'Paused'),
                      ],
                    );
                  },
                ),
                Text(
                  'Notification channel: '
                  '${audio.AudioWork.audioService.config.androidNotificationChannelName}',
                ),
              ],
            ),
          ),
          _Section(
            title: 'on_audio_query',
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                FilledButton.icon(
                  onPressed: _loadingSongs ? null : _loadSongs,
                  icon: const Icon(Icons.library_music),
                  label: Text(
                    _loadingSongs ? 'Loading library…' : 'Query device songs',
                  ),
                ),
                if (_songs.isNotEmpty)
                  ..._songs
                      .take(5)
                      .map(
                        (song) => ListTile(
                          contentPadding: EdgeInsets.zero,
                          title: Text(song.title),
                          subtitle: Text(song.artist ?? 'Unknown artist'),
                        ),
                      ),
              ],
            ),
          ),
          _Section(
            title: 'just_waveform',
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                FilledButton.icon(
                  onPressed: _loadingWaveform ? null : _extractWaveform,
                  icon: const Icon(Icons.graphic_eq),
                  label: Text(
                    _loadingWaveform
                        ? 'Extracting…'
                        : 'Extract sample waveform',
                  ),
                ),
                if (_loadingWaveform)
                  LinearProgressIndicator(value: _waveformProgress),
                if (_waveformSamples != null)
                  Text('Waveform pixels: $_waveformSamples'),
              ],
            ),
          ),
          if (_message != null)
            Padding(
              padding: const EdgeInsets.only(top: 12),
              child: Text(_message!),
            ),
          const SizedBox(height: 20),
          const Text(
            'audio_session is configured on startup. The app also shows the '
            'AudioService configuration after initialization.',
          ),
        ],
      ),
    );
  }
}

class _Section extends StatelessWidget {
  const _Section({required this.title, required this.child});

  final String title;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    return Card(
      margin: const EdgeInsets.only(top: 16),
      child: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Text(title, style: Theme.of(context).textTheme.titleMedium),
            const SizedBox(height: 8),
            child,
          ],
        ),
      ),
    );
  }
}

class ExampleAudioHandler extends audio.BaseAudioHandler
    with audio.SeekHandler {
  ExampleAudioHandler(this._player) {
    _playbackSubscription = _player.playbackEventStream.listen(
      (event) => playbackState.add(_transformEvent(event)),
      onError: (Object error, StackTrace stackTrace) {
        playbackState.addError(error, stackTrace);
      },
    );
    mediaItem.add(
      audio.MediaItem(
        id: _audioAsset,
        title: 'Nature sample',
        album: 'Audio Work example',
      ),
    );
  }

  final audio.AudioPlayer _player;
  late final StreamSubscription<audio.PlaybackEvent> _playbackSubscription;

  @override
  Future<void> play() => _player.play();

  @override
  Future<void> pause() => _player.pause();

  @override
  Future<void> seek(Duration position) => _player.seek(position);

  @override
  Future<void> stop() async {
    await _player.stop();
    await super.stop();
  }

  Future<void> dispose() async {
    await _playbackSubscription.cancel();
    await _player.dispose();
  }

  audio.PlaybackState _transformEvent(audio.PlaybackEvent event) {
    final processingState = switch (_player.processingState) {
      audio.ProcessingState.idle => audio.AudioProcessingState.idle,
      audio.ProcessingState.loading => audio.AudioProcessingState.loading,
      audio.ProcessingState.buffering => audio.AudioProcessingState.buffering,
      audio.ProcessingState.ready => audio.AudioProcessingState.ready,
      audio.ProcessingState.completed => audio.AudioProcessingState.completed,
    };

    return audio.PlaybackState(
      controls: [
        audio.MediaControl.rewind,
        _player.playing ? audio.MediaControl.pause : audio.MediaControl.play,
        audio.MediaControl.stop,
        audio.MediaControl.fastForward,
      ],
      systemActions: const {
        audio.MediaAction.seek,
        audio.MediaAction.seekForward,
        audio.MediaAction.seekBackward,
      },
      androidCompactActionIndices: const [0, 1, 3],
      processingState: processingState,
      playing: _player.playing,
      updatePosition: _player.position,
      bufferedPosition: _player.bufferedPosition,
      speed: _player.speed,
      queueIndex: event.currentIndex,
    );
  }
}
