#include "metadata_reader.h"

#include <windows.h>
#include <shobjidl.h>
#include <propkey.h>
#include <propvarutil.h>

#include <algorithm>
#include <cwctype>
#include <fstream>

namespace on_audio_query_windows {

using flutter::EncodableMap;
using flutter::EncodableValue;

namespace {

std::wstring Trim(const std::wstring& value) {
  const std::wstring::size_type begin = value.find_first_not_of(L" \t\r\n");
  if (begin == std::wstring::npos) {
    return {};
  }
  const std::wstring::size_type end = value.find_last_not_of(L" \t\r\n");
  return value.substr(begin, end - begin + 1);
}

// Parses "Artist - Title" style file names as a fallback for metadata.
void ParseFileName(const std::wstring& name_wo_ext, std::wstring* title,
                   std::wstring* artist) {
  const std::wstring::size_type dash = name_wo_ext.find(L" - ");
  if (dash != std::wstring::npos && dash > 0 &&
      dash + 3 < name_wo_ext.size()) {
    *artist = Trim(name_wo_ext.substr(0, dash));
    *title = Trim(name_wo_ext.substr(dash + 3));
  } else {
    *title = name_wo_ext;
  }
}

std::wstring PropVariantToWString(const PROPVARIANT& value) {
  PWSTR raw = nullptr;
  std::wstring result;
  if (SUCCEEDED(PropVariantToStringAlloc(value, &raw)) && raw != nullptr) {
    result = raw;
    CoTaskMemFree(raw);
  }
  return Trim(result);
}

// Ensures COM is initialized for the duration of the call. Returns true when
// this call is responsible for calling CoUninitialize.
bool EnsureCom() {
  const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  return hr == S_OK || hr == S_FALSE;
}

std::vector<uint8_t> ReadFileBytes(const std::wstring& path,
                                   size_t max_bytes) {
  std::ifstream stream(path, std::ios::binary);
  if (!stream) {
    return {};
  }
  stream.seekg(0, std::ios::end);
  const std::streamoff length = stream.tellg();
  if (length <= 0 || static_cast<uint64_t>(length) > max_bytes) {
    return {};
  }
  stream.seekg(0, std::ios::beg);
  std::vector<uint8_t> bytes(static_cast<size_t>(length));
  stream.read(reinterpret_cast<char*>(bytes.data()), length);
  if (!stream) {
    return {};
  }
  return bytes;
}

// Reads `cover.jpg`, `folder.png` and friends from the audio file's folder.
// Embedded artwork is preferred, but many libraries only ship sidecar images.
std::vector<uint8_t> ReadSidecarArtwork(const std::wstring& audio_path) {
  const std::wstring::size_type slash = audio_path.find_last_of(L"\\/");
  if (slash == std::wstring::npos) {
    return {};
  }
  const std::wstring directory = audio_path.substr(0, slash + 1);
  static const wchar_t* const kNames[] = {
      L"cover.jpg",    L"cover.jpeg",    L"cover.png",
      L"folder.jpg",   L"folder.jpeg",   L"folder.png",
      L"front.jpg",    L"front.jpeg",    L"front.png",
      L"album.jpg",    L"album.png",     L"albumart.jpg",
      L"albumart.png",
  };
  for (const wchar_t* name : kNames) {
    const std::wstring candidate = directory + name;
    if (GetFileAttributesW(candidate.c_str()) == INVALID_FILE_ATTRIBUTES) {
      continue;
    }
    std::vector<uint8_t> bytes =
        ReadFileBytes(candidate, static_cast<size_t>(8 * 1024 * 1024));
    if (!bytes.empty()) {
      return bytes;
    }
  }
  return {};
}

}  // namespace

int32_t StableId(const std::wstring& seed) {
  // FNV-1a over the UTF-8 representation, matching the macOS/Linux
  // implementations so the same path or name yields the same id on every
  // desktop platform.
  const std::string bytes = WideToUtf8(seed);
  uint32_t hash = 2166136261u;
  for (const unsigned char byte : bytes) {
    hash ^= byte;
    hash *= 16777619u;
  }
  // Keep the value positive and non-zero.
  const int32_t id = static_cast<int32_t>(hash & 0x7FFFFFFF);
  return id == 0 ? 1 : id;
}

AudioMetadata ReadMetadata(const std::wstring& path) {
  AudioMetadata metadata;
  if (path.empty()) {
    return metadata;
  }

  const bool owns_com = EnsureCom();
  IPropertyStore* store = nullptr;
  const HRESULT hr = SHGetPropertyStoreFromParsingName(
      path.c_str(), nullptr, GPS_DEFAULT, IID_PPV_ARGS(&store));
  if (FAILED(hr) || store == nullptr) {
    if (owns_com) {
      CoUninitialize();
    }
    return metadata;
  }

  auto read_string = [store](const PROPERTYKEY& key) {
    PROPVARIANT value;
    PropVariantInit(&value);
    std::wstring result;
    if (SUCCEEDED(store->GetValue(key, &value))) {
      result = PropVariantToWString(value);
    }
    PropVariantClear(&value);
    return result;
  };

  metadata.title = read_string(PKEY_Title);
  metadata.artist = read_string(PKEY_Music_Artist);
  metadata.album = read_string(PKEY_Music_AlbumTitle);
  metadata.album_artist = read_string(PKEY_Music_AlbumArtist);
  metadata.genre = read_string(PKEY_Music_Genre);
  metadata.composer = read_string(PKEY_Music_Composer);

  PROPVARIANT value;
  PropVariantInit(&value);
  if (SUCCEEDED(store->GetValue(PKEY_Music_TrackNumber, &value))) {
    UINT32 track = 0;
    if (SUCCEEDED(PropVariantToUInt32(value, &track))) {
      metadata.track = static_cast<int>(track);
    }
  }
  PropVariantClear(&value);

  PropVariantInit(&value);
  if (SUCCEEDED(store->GetValue(PKEY_Media_Duration, &value))) {
    ULONGLONG duration_100ns = 0;
    if (SUCCEEDED(PropVariantToUInt64(value, &duration_100ns))) {
      metadata.duration_ms =
          static_cast<long long>(duration_100ns / 10000ULL);
    }
  }
  PropVariantClear(&value);

  store->Release();
  if (owns_com) {
    CoUninitialize();
  }
  return metadata;
}

std::vector<uint8_t> ReadArtwork(const std::wstring& path) {
  std::vector<uint8_t> artwork;
  if (path.empty()) {
    return artwork;
  }

  const bool owns_com = EnsureCom();
  IPropertyStore* store = nullptr;
  const HRESULT hr = SHGetPropertyStoreFromParsingName(
      path.c_str(), nullptr, GPS_DEFAULT, IID_PPV_ARGS(&store));
  if (FAILED(hr) || store == nullptr) {
    if (owns_com) {
      CoUninitialize();
    }
    return artwork;
  }

  PROPVARIANT value;
  PropVariantInit(&value);
  if (SUCCEEDED(store->GetValue(PKEY_ThumbnailStream, &value)) &&
      V_VT(&value) == VT_STREAM && value.pStream != nullptr) {
    STATSTG stat{};
    if (SUCCEEDED(value.pStream->Stat(&stat, STATFLAG_NONAME))) {
      ULONGLONG remaining = stat.cbSize.QuadPart;
      artwork.reserve(static_cast<size_t>(
          std::min<ULONGLONG>(remaining, 8 * 1024 * 1024)));
      uint8_t buffer[8192];
      while (remaining > 0) {
        ULONG read = 0;
        const ULONG to_read =
            static_cast<ULONG>(std::min<ULONGLONG>(remaining, sizeof(buffer)));
        if (FAILED(value.pStream->Read(buffer, to_read, &read)) || read == 0) {
          break;
        }
        artwork.insert(artwork.end(), buffer, buffer + read);
        remaining -= read;
        if (artwork.size() > 8 * 1024 * 1024) {
          break;
        }
      }
    }
  }
  PropVariantClear(&value);

  store->Release();
  if (owns_com) {
    CoUninitialize();
  }

  if (artwork.empty()) {
    artwork = ReadSidecarArtwork(path);
  }
  return artwork;
}

flutter::EncodableValue MakeSongMap(const ScannedFile& file, int id) {
  const AudioMetadata metadata = ReadMetadata(file.path);

  std::wstring title = metadata.title;
  std::wstring artist = metadata.artist;
  if (title.empty() || artist.empty()) {
    std::wstring fallback_title;
    std::wstring fallback_artist;
    ParseFileName(file.display_name_wo_ext, &fallback_title, &fallback_artist);
    if (title.empty()) {
      title = fallback_title;
    }
    if (artist.empty()) {
      artist = fallback_artist;
    }
  }

  const std::wstring album = metadata.album;
  const std::wstring album_artist =
      metadata.album_artist.empty() ? artist : metadata.album_artist;
  const std::wstring genre = metadata.genre;

  const int32_t album_id =
      album.empty() ? 0 : StableId(L"album\x1f" + album + L"\x1f" + album_artist);
  const int32_t artist_id =
      artist.empty() ? 0 : StableId(L"artist\x1f" + artist);
  const int32_t genre_id =
      genre.empty() ? 0 : StableId(L"genre\x1f" + genre);

  EncodableMap map;
  map[EncodableValue("_id")] = EncodableValue(id);
  map[EncodableValue("_data")] = EncodableValue(WideToUtf8(file.path));
  map[EncodableValue("_uri")] = EncodableValue(WideToUtf8(file.path));
  map[EncodableValue("_display_name")] =
      EncodableValue(WideToUtf8(file.file_name));
  map[EncodableValue("_display_name_wo_ext")] =
      EncodableValue(WideToUtf8(file.display_name_wo_ext));
  map[EncodableValue("_size")] =
      EncodableValue(static_cast<int64_t>(file.size));
  map[EncodableValue("album")] =
      album.empty() ? EncodableValue() : EncodableValue(WideToUtf8(album));
  map[EncodableValue("album_id")] =
      album.empty() ? EncodableValue() : EncodableValue(album_id);
  map[EncodableValue("artist")] =
      artist.empty() ? EncodableValue() : EncodableValue(WideToUtf8(artist));
  map[EncodableValue("artist_id")] =
      artist.empty() ? EncodableValue() : EncodableValue(artist_id);
  map[EncodableValue("genre")] =
      genre.empty() ? EncodableValue() : EncodableValue(WideToUtf8(genre));
  map[EncodableValue("genre_id")] =
      genre.empty() ? EncodableValue() : EncodableValue(genre_id);
  map[EncodableValue("bookmark")] = EncodableValue();
  map[EncodableValue("composer")] =
      metadata.composer.empty() ? EncodableValue()
                                : EncodableValue(WideToUtf8(metadata.composer));
  map[EncodableValue("date_added")] =
      EncodableValue(static_cast<int64_t>(file.date_added_seconds));
  map[EncodableValue("date_modified")] =
      EncodableValue(static_cast<int64_t>(file.date_modified_seconds));
  map[EncodableValue("duration")] =
      EncodableValue(static_cast<int64_t>(metadata.duration_ms));
  map[EncodableValue("title")] = EncodableValue(WideToUtf8(title));
  map[EncodableValue("track")] =
      metadata.track > 0 ? EncodableValue(metadata.track) : EncodableValue();
  map[EncodableValue("file_extension")] =
      EncodableValue(WideToUtf8(file.extension));
  map[EncodableValue("is_alarm")] = EncodableValue(false);
  map[EncodableValue("is_audiobook")] = EncodableValue(false);
  map[EncodableValue("is_music")] = EncodableValue(true);
  map[EncodableValue("is_notification")] = EncodableValue(false);
  map[EncodableValue("is_podcast")] = EncodableValue(false);
  map[EncodableValue("is_ringtone")] = EncodableValue(false);
  return EncodableValue(map);
}

flutter::EncodableValue MakeAlbumMap(int id, const std::wstring& album,
                                     const std::wstring& artist,
                                     int num_songs) {
  EncodableMap map;
  map[EncodableValue("_id")] = EncodableValue(id);
  map[EncodableValue("album")] = EncodableValue(WideToUtf8(album));
  map[EncodableValue("artist")] =
      artist.empty() ? EncodableValue() : EncodableValue(WideToUtf8(artist));
  map[EncodableValue("artist_id")] = EncodableValue();
  map[EncodableValue("numsongs")] = EncodableValue(num_songs);
  return EncodableValue(map);
}

flutter::EncodableValue MakeArtistMap(int id, const std::wstring& artist,
                                      int num_albums, int num_tracks) {
  EncodableMap map;
  map[EncodableValue("_id")] = EncodableValue(id);
  map[EncodableValue("artist")] = EncodableValue(WideToUtf8(artist));
  map[EncodableValue("number_of_albums")] = EncodableValue(num_albums);
  map[EncodableValue("number_of_tracks")] = EncodableValue(num_tracks);
  return EncodableValue(map);
}

flutter::EncodableValue MakeGenreMap(int id, const std::wstring& genre,
                                     int num_songs) {
  EncodableMap map;
  map[EncodableValue("_id")] = EncodableValue(id);
  map[EncodableValue("name")] = EncodableValue(WideToUtf8(genre));
  map[EncodableValue("num_of_songs")] = EncodableValue(num_songs);
  return EncodableValue(map);
}

}  // namespace on_audio_query_windows
