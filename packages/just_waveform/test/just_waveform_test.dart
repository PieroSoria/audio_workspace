import 'package:flutter_test/flutter_test.dart';
import 'package:just_waveform/just_waveform.dart';

void main() {
  test('exposes waveform metadata', () {
    final waveform = Waveform(
      version: 1,
      flags: 0,
      sampleRate: 44100,
      samplesPerPixel: 512,
      length: 2,
      data: const [-100, 100, -200, 200],
    );

    expect(waveform.version, 1);
    expect(waveform.flags, 0);
    expect(waveform.sampleRate, 44100);
    expect(waveform.samplesPerPixel, 512);
    expect(waveform.length, 2);
    expect(waveform.data, const [-100, 100, -200, 200]);
  });

  test('reads pixels and out-of-bounds values', () {
    final waveform = Waveform(
      version: 1,
      flags: 0,
      sampleRate: 44100,
      samplesPerPixel: 512,
      length: 2,
      data: const [-100, 100, -200, 200],
    );

    expect(waveform.getPixelMin(0), -100);
    expect(waveform.getPixelMax(0), 100);
    expect(waveform.getPixelMin(1), -200);
    expect(waveform.getPixelMax(1), 200);
    expect(waveform[-1], 0);
    expect(waveform[4], 0);
    expect(waveform.getPixelMin(2), 0);
  });

  test('infers duration from the waveform data', () {
    final waveform = Waveform(
      version: 1,
      flags: 0,
      sampleRate: 44100,
      samplesPerPixel: 44100,
      length: 2,
      data: const [0, 0, 0, 0],
    );

    expect(waveform.duration, const Duration(seconds: 2));
  });

  test('converts a position to a pixel', () {
    final waveform = Waveform(
      version: 1,
      flags: 0,
      sampleRate: 44100,
      samplesPerPixel: 44100,
      length: 2,
      data: const [0, 0, 0, 0],
    );

    expect(waveform.positionToPixel(const Duration(seconds: 1)), 1.0);
  });
}
