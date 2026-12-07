import 'package:audio_work/audio_work.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('AudioWork exposes the unified plugin facades', () {
    expect(AudioWork.audioQuery.create(), isA<OnAudioQuery>());
    expect(AudioWork.justAudio, isA<JustAudioNamespace>());
    expect(AudioWork.audioSession, isA<AudioSessionNamespace>());
    expect(AudioWork.audioService, isA<AudioServiceNamespace>());
    expect(AudioWork.waveform, isA<JustWaveformNamespace>());
  });
}
