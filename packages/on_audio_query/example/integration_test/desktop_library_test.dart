// Verifies the native desktop implementations of `on_audio_query` by creating a
// tiny music library on disk (from the bundled assets), querying it, reading
// its artwork and writing a playlist that must survive an app restart (see
// `desktop_playlist_test.dart`).
//
// Run with:
//   flutter test integration_test/desktop_library_test.dart -d windows
//   flutter test integration_test/desktop_playlist_test.dart -d windows
// On Linux use `-d linux`. The temporary library is removed when the test
// finishes.
import 'dart:io';

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:integration_test/integration_test.dart';
import 'package:on_audio_query/on_audio_query.dart';

const playlistName = 'Audio Work Integration';
const libraryFolderName = '_audio_work_integration';

/// Music folder used by the plugin on Windows (`%USERPROFILE%\Music`) and
/// Linux (`$HOME/Music`).
Directory _libraryDirectory() {
  final home =
      Platform.environment['USERPROFILE'] ?? Platform.environment['HOME'];
  return Directory(
    '$home${Platform.pathSeparator}Music${Platform.pathSeparator}$libraryFolderName',
  );
}

Future<void> _writeAsset(String asset, File file) async {
  final data = await rootBundle.load(asset);
  await file.writeAsBytes(
    data.buffer.asUint8List(data.offsetInBytes, data.lengthInBytes),
    flush: true,
  );
}

Future<Directory> _prepareLibrary() async {
  final directory = _libraryDirectory();
  await directory.create(recursive: true);
  final separator = Platform.pathSeparator;
  await _writeAsset(
    'assets/nature.mp3',
    File('${directory.path}${separator}nature.mp3'),
  );
  await _writeAsset(
    'assets/folder.png',
    File('${directory.path}${separator}folder.png'),
  );
  return directory;
}

void main() {
  IntegrationTestWidgetsFlutterBinding.ensureInitialized();

  late Directory library;

  setUpAll(() async {
    library = await _prepareLibrary();
  });

  tearDownAll(() async {
    if (await library.exists()) {
      await library.delete(recursive: true);
    }
  });

  testWidgets('queries the library, artwork and writes a playlist', (
    tester,
  ) async {
    final query = OnAudioQuery();
    expect(await query.checkAndRequest(), isTrue);

    final songs = await query.querySongs(ignoreCase: true);
    debugPrint('querySongs -> ${songs.length} songs');
    expect(songs, isNotEmpty);

    final artwork = await query.queryArtwork(songs.first.id, ArtworkType.AUDIO);
    debugPrint('queryArtwork -> ${artwork?.length ?? 0} bytes');
    expect(artwork, isNotNull);
    expect(artwork!.length, greaterThan(100));

    // Start from a clean state so the second test only sees what we wrote.
    for (final playlist in await query.queryPlaylists()) {
      if (playlist.playlist == playlistName) {
        expect(await query.removePlaylist(playlist.id), isTrue);
      }
    }

    expect(
      await query.createPlaylist(playlistName, author: 'audio_work'),
      isTrue,
    );
    final created = (await query.queryPlaylists()).firstWhere(
      (playlist) => playlist.playlist == playlistName,
    );
    expect(await query.addToPlaylist(created.id, songs.first.id), isTrue);

    final stored = (await query.queryPlaylists()).firstWhere(
      (playlist) => playlist.playlist == playlistName,
    );
    debugPrint('playlist -> id=${stored.id} songs=${stored.numOfSongs}');
    expect(stored.numOfSongs, 1);
  });
}
