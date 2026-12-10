import 'package:on_audio_query_platform_interface/method_channel_on_audio_query.dart';
import 'package:on_audio_query_platform_interface/on_audio_query_platform_interface.dart';

export 'package:on_audio_query_platform_interface/on_audio_query_platform_interface.dart'
    hide OnAudioQueryPlatform;

/// macOS implementation of `on_audio_query`.
///
/// It reuses [MethodChannelOnAudioQuery] so the Dart API and arguments are
/// identical to the Android/iOS implementations. The native side scans the
/// user's Music libraries and reads metadata through AVFoundation.
class OnAudioQueryMacOS extends MethodChannelOnAudioQuery {
  /// Registers this class as the default instance of [OnAudioQueryPlatform].
  static void registerWith() {
    OnAudioQueryPlatform.instance = OnAudioQueryMacOS();
  }
}
