#pragma once

#include "library_scanner.h"

#include <flutter/standard_method_codec.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace on_audio_query_windows {

// Metadata read from the Windows shell property system for a single file.
struct AudioMetadata {
  std::wstring title;
  std::wstring artist;
  std::wstring album;
  std::wstring album_artist;
  std::wstring genre;
  std::wstring composer;
  int track = 0;
  long long duration_ms = 0;
};

// Stable, positive 31-bit identifier derived from [seed]. Using a hash keeps
// ids stable between runs (and between query calls), which matters because the
// Dart side stores them in playlists and uses them in `queryAudiosFrom`.
int32_t StableId(const std::wstring& seed);

// Reads best-effort metadata for [path]. Missing values stay empty.
AudioMetadata ReadMetadata(const std::wstring& path);

// Reads the embedded artwork (if any) for [path]. Empty when unavailable.
std::vector<uint8_t> ReadArtwork(const std::wstring& path);

// Builds the EncodableValue map for a song, using the same keys as the
// Android implementation so the Dart models work unchanged.
flutter::EncodableValue MakeSongMap(const ScannedFile& file, int id);

// Builds aggregated album/artist/genre maps from a scanned song list.
flutter::EncodableValue MakeAlbumMap(int id, const std::wstring& album,
                                     const std::wstring& artist,
                                     int num_songs);
flutter::EncodableValue MakeArtistMap(int id, const std::wstring& artist,
                                      int num_albums, int num_tracks);
flutter::EncodableValue MakeGenreMap(int id, const std::wstring& genre,
                                     int num_songs);

}  // namespace on_audio_query_windows
