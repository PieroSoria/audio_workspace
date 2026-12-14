// Second phase of the desktop playlist check: run this after
// `desktop_library_test.dart` in a *new* process. If the playlist created by
// the previous run is still there, the native persistence works.
//
// Run with:
//   flutter test integration_test/desktop_playlist_test.dart -d windows
import 'package:flutter/foundation.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';
import 'package:on_audio_query/on_audio_query.dart';

const playlistName = 'Audio Work Integration';

void main() {
  IntegrationTestWidgetsFlutterBinding.ensureInitialized();

  testWidgets('loads the playlist persisted by the previous run', (
    tester,
  ) async {
    final query = OnAudioQuery();
    final playlists = await query.queryPlaylists();
    debugPrint(
      'queryPlaylists -> ${playlists.map((p) => '${p.playlist}#${p.numOfSongs}').join(', ')}',
    );

    final stored = playlists.where(
      (playlist) => playlist.playlist == playlistName,
    );
    expect(stored, hasLength(1), reason: 'playlist was not persisted to disk');
    expect(stored.single.numOfSongs, 1);

    // Clean up so the test can run again.
    expect(await query.removePlaylist(stored.single.id), isTrue);
  });
}
