/// The progress of the [Waveform] extraction.
class WaveformProgress {
  /// The progress value between 0.0 to 1.0.
  final double progress;

  /// The finished [Waveform] when extraction is complete.
  final Waveform? waveform;

  WaveformProgress(this.progress, this.waveform);
}

/// Audio waveform data in the
/// [audiowaveform](https://github.com/bbc/audiowaveform) format, suitable for
/// visual rendering.
class Waveform {
  /// The format version.
  final int version;

  /// A bit field where bit 0 indicates the resolution of each pixel value. 0
  /// indicates 16-bit resolution, while 1 indicates 8-bit resolution.
  final int flags;

  /// The sample rate in Hertz of the original audio.
  final int sampleRate;

  /// The number of samples captured for each pixel.
  final int samplesPerPixel;

  /// The number of pixels in the data.
  final int length;

  /// A list of min/max pairs, each representing a pixel. For each pixel, the
  /// min/max pair represents the minimum and maximum sample over the
  /// [samplesPerPixel] range.
  final List<int> data;

  Waveform({
    required this.version,
    required this.flags,
    required this.sampleRate,
    required this.samplesPerPixel,
    required this.length,
    required this.data,
  });

  /// Returns the [data] at index [i], or zero when out of bounds.
  int operator [](int i) => i >= 0 && i < data.length ? data[i] : 0;

  /// Returns the minimum sample for pixel [i].
  int getPixelMin(int i) => this[2 * i];

  /// Returns the maximum sample for pixel [i].
  int getPixelMax(int i) => this[2 * i + 1];

  /// The duration of audio, inferred from the length of the waveform data.
  Duration get duration => Duration(
    microseconds: 1000 * 1000 * length * samplesPerPixel ~/ sampleRate,
  );

  /// Converts an audio position to a pixel position. The returned position is a
  /// [double] for accuracy, but can be converted `toInt` and used to access the
  /// nearest pixel value via [getPixelMin]/[getPixelMax].
  double positionToPixel(Duration position) =>
      position.inMicroseconds * sampleRate / (samplesPerPixel * 1000000);
}

/// The resolution at which a [Waveform] should be generated.
class WaveformZoom {
  final int? _samplesPerPixel;
  final int? _pixelsPerSecond;

  /// Specify a zoom level via samples per pixel.
  const WaveformZoom.samplesPerPixel(int samplesPerPixel)
    : _samplesPerPixel = samplesPerPixel,
      _pixelsPerSecond = null;

  /// Specify a zoom level via pixels per second.
  const WaveformZoom.pixelsPerSecond(int pixelsPerSecond)
    : _pixelsPerSecond = pixelsPerSecond,
      _samplesPerPixel = null;

  /// The explicitly configured samples per pixel, or `null` when the zoom was
  /// specified in pixels per second.
  int? get samplesPerPixel => _samplesPerPixel;

  /// The explicitly configured pixels per second, or `null` when the zoom was
  /// specified in samples per pixel.
  int? get pixelsPerSecond => _pixelsPerSecond;

  /// Resolves the number of samples that each pixel must aggregate for an
  /// audio stream with [sampleRate] Hertz.
  ///
  /// This is used by the platform implementations to build the waveform data.
  int resolveSamplesPerPixel(int sampleRate) {
    final explicit = _samplesPerPixel;
    if (explicit != null && explicit > 0) {
      return explicit;
    }
    final perSecond = _pixelsPerSecond ?? 100;
    if (perSecond <= 0) {
      return 1;
    }
    final resolved = sampleRate ~/ perSecond;
    return resolved < 1 ? 1 : resolved;
  }
}
