import 'package:on_audio_query_platform_interface/method_channel_on_audio_query.dart';
import 'package:on_audio_query_platform_interface/on_audio_query_platform_interface.dart';

export 'package:on_audio_query_platform_interface/on_audio_query_platform_interface.dart'
    hide OnAudioQueryPlatform;

/// Windows implementation of `on_audio_query`.
///
/// It reuses [MethodChannelOnAudioQuery] so the method names and arguments are
/// identical to the Android/iOS implementations. The native side scans the
/// user's Music folders (the current user's Music known folder and the public
/// Music folder), reads metadata through the Windows shell property system and
/// answers using the same model maps.
class OnAudioQueryWindows extends MethodChannelOnAudioQuery {
  /// Registers this class as the default instance of [OnAudioQueryPlatform].
  static void registerWith() {
    OnAudioQueryPlatform.instance = OnAudioQueryWindows();
  }
}
