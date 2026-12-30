#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "library_scanner.h"
#include "metadata_reader.h"
#include "on_audio_query_windows_plugin.h"

#include <flutter/encodable_value.h>
#include <flutter/method_channel.h>
#include <flutter/method_result.h>
#include <flutter/plugin_registrar_windows.h>
#include <flutter/standard_method_codec.h>
#include <shlobj.h>
#include <windows.h>
#include <winternl.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cwctype>
#include <fstream>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

namespace on_audio_query_windows {

using flutter::EncodableList;
using flutter::EncodableMap;
using flutter::EncodableValue;
using flutter::MethodCall;
using flutter::MethodResult;

namespace {

constexpr auto kLibraryTtl = std::chrono::seconds(60);

std::string LowerAscii(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(), [](char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  });
  return value;
}

bool ContainsIgnoreCase(const std::string& haystack,
                        const std::string& needle) {
  if (needle.empty()) {
    return true;
  }
  return LowerAscii(haystack).find(LowerAscii(needle)) != std::string::npos;
}

const EncodableValue* FindKey(const EncodableMap& map, const std::string& key) {
  const auto it = map.find(EncodableValue(key));
  return it == map.end() ? nullptr : &it->second;
}

std::string StringOf(const EncodableValue* value) {
  if (value == nullptr) {
    return {};
  }
  if (const auto* text = std::get_if<std::string>(value)) {
    return *text;
  }
  return {};
}

long long IntOf(const EncodableValue* value) {
  if (value == nullptr) {
    return 0;
  }
  if (const auto* number = std::get_if<int32_t>(value)) {
    return *number;
  }
  if (const auto* number = std::get_if<int64_t>(value)) {
    return *number;
  }
  return 0;
}

const EncodableMap* MapOf(const EncodableValue& value) {
  return std::get_if<EncodableMap>(&value);
}

int OptionalInt(const EncodableMap& args, const std::string& key,
                int fallback) {
  const EncodableValue* value = FindKey(args, key);
  if (value == nullptr) {
    return fallback;
  }
  if (const auto* number = std::get_if<int32_t>(value)) {
    return *number;
  }
  if (const auto* number = std::get_if<int64_t>(value)) {
    return static_cast<int>(*number);
  }
  return fallback;
}

bool OptionalBool(const EncodableMap& args, const std::string& key,
                  bool fallback) {
  const EncodableValue* value = FindKey(args, key);
  if (value == nullptr) {
    return fallback;
  }
  if (const auto* boolean = std::get_if<bool>(value)) {
    return *boolean;
  }
  return fallback;
}

std::string OptionalString(const EncodableMap& args, const std::string& key) {
  return StringOf(FindKey(args, key));
}

void SortByString(EncodableList& list, const std::string& key, bool descending,
                  bool ignore_case) {
  std::stable_sort(
      list.begin(), list.end(),
      [&](const EncodableValue& a, const EncodableValue& b) {
        const EncodableMap* map_a = MapOf(a);
        const EncodableMap* map_b = MapOf(b);
        std::string value_a =
            map_a == nullptr ? std::string() : StringOf(FindKey(*map_a, key));
        std::string value_b =
            map_b == nullptr ? std::string() : StringOf(FindKey(*map_b, key));
        if (ignore_case) {
          value_a = LowerAscii(value_a);
          value_b = LowerAscii(value_b);
        }
        const int comparison = value_a.compare(value_b);
        return descending ? comparison > 0 : comparison < 0;
      });
}

void SortByInt(EncodableList& list, const std::string& key, bool descending) {
  std::stable_sort(
      list.begin(), list.end(),
      [&](const EncodableValue& a, const EncodableValue& b) {
        const EncodableMap* map_a = MapOf(a);
        const EncodableMap* map_b = MapOf(b);
        const long long value_a =
            map_a == nullptr ? 0 : IntOf(FindKey(*map_a, key));
        const long long value_b =
            map_b == nullptr ? 0 : IntOf(FindKey(*map_b, key));
        return descending ? value_a > value_b : value_a < value_b;
      });
}

void SortSongs(EncodableList& songs, int sort_type, bool descending,
               bool ignore_case) {
  switch (sort_type) {
    case 3:  // DURATION
      SortByInt(songs, "duration", descending);
      break;
    case 4:  // DATE_ADDED
      SortByInt(songs, "date_added", descending);
      break;
    case 5:  // SIZE
      SortByInt(songs, "_size", descending);
      break;
    case 1:  // ARTIST
      SortByString(songs, "artist", descending, ignore_case);
      break;
    case 2:  // ALBUM
      SortByString(songs, "album", descending, ignore_case);
      break;
    case 6:  // DISPLAY_NAME
      SortByString(songs, "_display_name", descending, ignore_case);
      break;
    default:  // TITLE
      SortByString(songs, "title", descending, ignore_case);
      break;
  }
}

struct AlbumAggregate {
  std::string album;
  std::string artist;
  int count = 0;
};

EncodableList BuildAlbumMaps(const EncodableList& songs) {
  std::unordered_map<int, AlbumAggregate> groups;
  std::vector<int> order;

  for (const EncodableValue& song : songs) {
    const EncodableMap* map = MapOf(song);
    if (map == nullptr) {
      continue;
    }
    const EncodableValue* album_id_value = FindKey(*map, "album_id");
    if (album_id_value == nullptr ||
        !std::holds_alternative<int32_t>(*album_id_value)) {
      continue;
    }
    const int album_id = static_cast<int>(IntOf(album_id_value));
    auto it = groups.find(album_id);
    if (it == groups.end()) {
      AlbumAggregate aggregate;
      aggregate.album = StringOf(FindKey(*map, "album"));
      aggregate.artist = StringOf(FindKey(*map, "artist"));
      groups.emplace(album_id, std::move(aggregate));
      order.push_back(album_id);
    }
    groups[album_id].count += 1;
  }

  EncodableList albums;
  for (const int album_id : order) {
    const AlbumAggregate& aggregate = groups[album_id];
    EncodableMap album;
    album[EncodableValue("_id")] = EncodableValue(album_id);
    album[EncodableValue("album")] = EncodableValue(aggregate.album);
    album[EncodableValue("artist")] =
        aggregate.artist.empty() ? EncodableValue()
                                 : EncodableValue(aggregate.artist);
    album[EncodableValue("artist_id")] = EncodableValue();
    album[EncodableValue("numsongs")] = EncodableValue(aggregate.count);
    albums.push_back(EncodableValue(album));
  }
  return albums;
}

struct ArtistAggregate {
  std::string artist;
  std::unordered_set<int> albums;
  int tracks = 0;
};

EncodableList BuildArtistMaps(const EncodableList& songs) {
  std::unordered_map<int, ArtistAggregate> groups;
  std::vector<int> order;

  for (const EncodableValue& song : songs) {
    const EncodableMap* map = MapOf(song);
    if (map == nullptr) {
      continue;
    }
    const EncodableValue* artist_id_value = FindKey(*map, "artist_id");
    if (artist_id_value == nullptr ||
        !std::holds_alternative<int32_t>(*artist_id_value)) {
      continue;
    }
    const int artist_id = static_cast<int>(IntOf(artist_id_value));
    auto it = groups.find(artist_id);
    if (it == groups.end()) {
      ArtistAggregate aggregate;
      aggregate.artist = StringOf(FindKey(*map, "artist"));
      groups.emplace(artist_id, std::move(aggregate));
      order.push_back(artist_id);
    }
    ArtistAggregate& aggregate = groups[artist_id];
    aggregate.tracks += 1;
    const EncodableValue* album_id_value = FindKey(*map, "album_id");
    if (album_id_value != nullptr &&
        std::holds_alternative<int32_t>(*album_id_value)) {
      aggregate.albums.insert(static_cast<int>(IntOf(album_id_value)));
    }
  }

  EncodableList artists;
  for (const int artist_id : order) {
    const ArtistAggregate& aggregate = groups[artist_id];
    EncodableMap artist;
    artist[EncodableValue("_id")] = EncodableValue(artist_id);
    artist[EncodableValue("artist")] = EncodableValue(aggregate.artist);
    artist[EncodableValue("number_of_albums")] =
        EncodableValue(static_cast<int>(aggregate.albums.size()));
    artist[EncodableValue("number_of_tracks")] = EncodableValue(aggregate.tracks);
    artists.push_back(EncodableValue(artist));
  }
  return artists;
}

struct GenreAggregate {
  std::string name;
  int count = 0;
};

EncodableList BuildGenreMaps(const EncodableList& songs) {
  std::unordered_map<int, GenreAggregate> groups;
  std::vector<int> order;

  for (const EncodableValue& song : songs) {
    const EncodableMap* map = MapOf(song);
    if (map == nullptr) {
      continue;
    }
    const EncodableValue* genre_id_value = FindKey(*map, "genre_id");
    if (genre_id_value == nullptr ||
        !std::holds_alternative<int32_t>(*genre_id_value)) {
      continue;
    }
    const int genre_id = static_cast<int>(IntOf(genre_id_value));
    auto it = groups.find(genre_id);
    if (it == groups.end()) {
      GenreAggregate aggregate;
      aggregate.name = StringOf(FindKey(*map, "genre"));
      groups.emplace(genre_id, std::move(aggregate));
      order.push_back(genre_id);
    }
    groups[genre_id].count += 1;
  }

  EncodableList genres;
  for (const int genre_id : order) {
    const GenreAggregate& aggregate = groups[genre_id];
    EncodableMap genre;
    genre[EncodableValue("_id")] = EncodableValue(genre_id);
    genre[EncodableValue("name")] = EncodableValue(aggregate.name);
    genre[EncodableValue("num_of_songs")] = EncodableValue(aggregate.count);
    genres.push_back(EncodableValue(genre));
  }
  return genres;
}

void SortAlbums(EncodableList& albums, int sort_type, bool descending,
                bool ignore_case) {
  switch (sort_type) {
    case 1:  // ARTIST
      SortByString(albums, "artist", descending, ignore_case);
      break;
    case 2:  // NUM_OF_SONGS
      SortByInt(albums, "numsongs", descending);
      break;
    default:  // ALBUM
      SortByString(albums, "album", descending, ignore_case);
      break;
  }
}

void SortArtists(EncodableList& artists, int sort_type, bool descending,
                 bool ignore_case) {
  switch (sort_type) {
    case 1:  // NUM_OF_TRACKS
      SortByInt(artists, "number_of_tracks", descending);
      break;
    case 2:  // NUM_OF_ALBUMS
      SortByInt(artists, "number_of_albums", descending);
      break;
    default:  // ARTIST
      SortByString(artists, "artist", descending, ignore_case);
      break;
  }
}

long long NowSeconds() {
  return static_cast<long long>(
      std::chrono::duration_cast<std::chrono::seconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count());
}

constexpr char kBase64Alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string Base64Encode(const std::string& input) {
  std::string output;
  output.reserve(((input.size() + 2) / 3) * 4);
  size_t index = 0;
  while (index + 2 < input.size()) {
    const uint32_t value =
        (static_cast<uint32_t>(static_cast<uint8_t>(input[index])) << 16) |
        (static_cast<uint32_t>(static_cast<uint8_t>(input[index + 1])) << 8) |
        static_cast<uint32_t>(static_cast<uint8_t>(input[index + 2]));
    output.push_back(kBase64Alphabet[(value >> 18) & 0x3F]);
    output.push_back(kBase64Alphabet[(value >> 12) & 0x3F]);
    output.push_back(kBase64Alphabet[(value >> 6) & 0x3F]);
    output.push_back(kBase64Alphabet[value & 0x3F]);
    index += 3;
  }
  const size_t remaining = input.size() - index;
  if (remaining == 1) {
    const uint32_t value =
        static_cast<uint32_t>(static_cast<uint8_t>(input[index])) << 16;
    output.push_back(kBase64Alphabet[(value >> 18) & 0x3F]);
    output.push_back(kBase64Alphabet[(value >> 12) & 0x3F]);
    output.append("==");
  } else if (remaining == 2) {
    const uint32_t value =
        (static_cast<uint32_t>(static_cast<uint8_t>(input[index])) << 16) |
        (static_cast<uint32_t>(static_cast<uint8_t>(input[index + 1])) << 8);
    output.push_back(kBase64Alphabet[(value >> 18) & 0x3F]);
    output.push_back(kBase64Alphabet[(value >> 12) & 0x3F]);
    output.push_back(kBase64Alphabet[(value >> 6) & 0x3F]);
    output.push_back('=');
  }
  return output;
}

int Base64Value(char character) {
  if (character >= 'A' && character <= 'Z') {
    return character - 'A';
  }
  if (character >= 'a' && character <= 'z') {
    return character - 'a' + 26;
  }
  if (character >= '0' && character <= '9') {
    return character - '0' + 52;
  }
  if (character == '+') {
    return 62;
  }
  if (character == '/') {
    return 63;
  }
  return -1;
}

std::string Base64Decode(const std::string& input) {
  std::string output;
  output.reserve((input.size() / 4) * 3);
  uint32_t buffer = 0;
  int bits = 0;
  for (const char character : input) {
    const int value = Base64Value(character);
    if (value < 0) {
      continue;
    }
    buffer = (buffer << 6) | static_cast<uint32_t>(value);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      output.push_back(static_cast<char>((buffer >> bits) & 0xFF));
    }
  }
  return output;
}

std::vector<std::string> SplitBy(const std::string& text, char separator) {
  std::vector<std::string> parts;
  std::string current;
  for (const char character : text) {
    if (character == separator) {
      parts.push_back(current);
      current.clear();
    } else {
      current.push_back(character);
    }
  }
  parts.push_back(current);
  return parts;
}

long long ParseLong(const std::string& text, long long fallback) {
  if (text.empty()) {
    return fallback;
  }
  char* end = nullptr;
  const long long value = std::strtoll(text.c_str(), &end, 10);
  if (end == text.c_str()) {
    return fallback;
  }
  return value;
}

// %APPDATA%\on_audio_query\playlists.dat
std::wstring PlaylistsFilePath() {
  std::wstring directory;
  wchar_t buffer[MAX_PATH];
  const DWORD length = GetEnvironmentVariableW(L"APPDATA", buffer, MAX_PATH);
  if (length > 0 && length < MAX_PATH) {
    directory.assign(buffer, length);
  }
  if (directory.empty()) {
    PWSTR known_path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr,
                                       &known_path)) &&
        known_path != nullptr) {
      directory = known_path;
      CoTaskMemFree(known_path);
    }
  }
  if (directory.empty()) {
    return {};
  }
  directory += L"\\on_audio_query";
  CreateDirectoryW(directory.c_str(), nullptr);
  return directory + L"\\playlists.dat";
}

}  // namespace

// static
void OnAudioQueryWindowsPlugin::RegisterWithRegistrar(
    flutter::PluginRegistrarWindows* registrar) {
  auto* plugin = new OnAudioQueryWindowsPlugin();
  plugin->registrar_ = registrar;
  plugin->SetupChannel();
  registrar->AddPlugin(std::unique_ptr<OnAudioQueryWindowsPlugin>(plugin));
}

OnAudioQueryWindowsPlugin::OnAudioQueryWindowsPlugin() { LoadPlaylists(); }

OnAudioQueryWindowsPlugin::~OnAudioQueryWindowsPlugin() { SavePlaylists(); }

void OnAudioQueryWindowsPlugin::SetupChannel() {
  channel_ = std::make_unique<flutter::MethodChannel<EncodableValue>>(
      registrar_->messenger(), "com.lucasjosino.on_audio_query",
      &flutter::StandardMethodCodec::GetInstance());
  channel_->SetMethodCallHandler(
      [this](const MethodCall<EncodableValue>& call,
             std::unique_ptr<MethodResult<EncodableValue>> result) {
        HandleMethodCall(call, std::move(result));
      });
}

void OnAudioQueryWindowsPlugin::InvalidateLibrary() {
  library_loaded_ = false;
}

void OnAudioQueryWindowsPlugin::LoadPlaylists() {
  const std::wstring path = PlaylistsFilePath();
  if (path.empty()) {
    return;
  }
  std::ifstream stream(path, std::ios::binary);
  if (!stream) {
    return;
  }

  std::string line;
  std::getline(stream, line);
  while (std::getline(stream, line)) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (line.rfind("P\t", 0) != 0) {
      continue;
    }
    const std::vector<std::string> fields = SplitBy(line, '\t');
    if (fields.size() < 8) {
      continue;
    }
    Playlist playlist;
    playlist.id = static_cast<int>(ParseLong(fields[1], 0));
    playlist.date_added = ParseLong(fields[2], 0);
    playlist.date_modified = ParseLong(fields[3], playlist.date_added);
    playlist.name = Base64Decode(fields[4]);
    playlist.author = Base64Decode(fields[5]);
    playlist.description = Base64Decode(fields[6]);
    if (playlist.id <= 0 || playlist.name.empty()) {
      continue;
    }
    for (const std::string& id : SplitBy(fields[7], ',')) {
      if (id.empty()) {
        continue;
      }
      playlist.audio_ids.push_back(static_cast<int>(ParseLong(id, 0)));
    }
    playlists_.push_back(std::move(playlist));
    next_playlist_id_ = std::max(next_playlist_id_, playlists_.back().id + 1);
  }
}

void OnAudioQueryWindowsPlugin::SavePlaylists() const {
  const std::wstring path = PlaylistsFilePath();
  if (path.empty()) {
    return;
  }
  std::string contents = "ONAQUERY_PLAYLISTS 1\n";
  for (const Playlist& playlist : playlists_) {
    contents += "P\t";
    contents += std::to_string(playlist.id);
    contents += '\t';
    contents += std::to_string(playlist.date_added);
    contents += '\t';
    contents += std::to_string(playlist.date_modified);
    contents += '\t';
    contents += Base64Encode(playlist.name);
    contents += '\t';
    contents += Base64Encode(playlist.author);
    contents += '\t';
    contents += Base64Encode(playlist.description);
    contents += '\t';
    for (size_t i = 0; i < playlist.audio_ids.size(); ++i) {
      if (i > 0) {
        contents += ',';
      }
      contents += std::to_string(playlist.audio_ids[i]);
    }
    contents += '\n';
  }

  std::ofstream stream(path, std::ios::binary | std::ios::trunc);
  if (!stream) {
    return;
  }
  stream.write(contents.data(), static_cast<std::streamsize>(contents.size()));
}

void OnAudioQueryWindowsPlugin::EnsureLibrary() {
  if (library_loaded_ &&
      std::chrono::steady_clock::now() - library_time_ < kLibraryTtl) {
    return;
  }

  files_ = ScanFolders(MusicLibraryRoots());
  songs_.clear();
  id_to_path_.clear();

  for (const ScannedFile& file : files_) {
    int id = StableId(file.path);
    while (id_to_path_.count(id) > 0) {
      id = id == INT32_MAX ? 1 : id + 1;
    }
    id_to_path_[id] = file.path;
    songs_.push_back(MakeSongMap(file, id));
  }

  library_loaded_ = true;
  library_time_ = std::chrono::steady_clock::now();
}

EncodableList OnAudioQueryWindowsPlugin::QueryFolder(
    const std::wstring& folder) {
  const std::vector<ScannedFile> files =
      ScanFolders(std::vector<std::wstring>{folder});

  EncodableList songs;
  std::unordered_set<int> used_ids;
  for (const ScannedFile& file : files) {
    int id = StableId(file.path);
    while (used_ids.count(id) > 0) {
      id = id == INT32_MAX ? 1 : id + 1;
    }
    used_ids.insert(id);
    songs.push_back(MakeSongMap(file, id));
  }
  return songs;
}

void OnAudioQueryWindowsPlugin::HandleMethodCall(
    const MethodCall<EncodableValue>& method_call,
    std::unique_ptr<MethodResult<EncodableValue>> result) {
  const std::string& method = method_call.method_name();
  EncodableMap args;
  if (method_call.arguments() != nullptr) {
    if (const auto* map = std::get_if<EncodableMap>(method_call.arguments())) {
      args = *map;
    }
  }

  if (method == "querySongs") {
    const std::string path = OptionalString(args, "path");
    EncodableList songs;
    if (path.empty()) {
      EnsureLibrary();
      songs = songs_;
    } else {
      songs = QueryFolder(Utf8ToWide(path));
    }
    SortSongs(songs, OptionalInt(args, "sortType", 0),
              OptionalInt(args, "orderType", 0) == 1,
              OptionalBool(args, "ignoreCase", true));
    result->Success(EncodableValue(songs));
    return;
  }

  if (method == "queryFromFolder") {
    const std::string path = OptionalString(args, "path");
    EncodableList songs;
    if (!path.empty()) {
      songs = QueryFolder(Utf8ToWide(path));
    }
    SortSongs(songs, OptionalInt(args, "sortType", 0),
              OptionalInt(args, "orderType", 0) == 1,
              OptionalBool(args, "ignoreCase", true));
    result->Success(EncodableValue(songs));
    return;
  }

  if (method == "queryAlbums") {
    EnsureLibrary();

    EncodableList albums = BuildAlbumMaps(songs_);
    SortAlbums(albums, OptionalInt(args, "sortType", 0),
               OptionalInt(args, "orderType", 0) == 1,
               OptionalBool(args, "ignoreCase", true));
    result->Success(EncodableValue(albums));
    return;
  }

  if (method == "queryArtists") {
    EnsureLibrary();

    EncodableList artists = BuildArtistMaps(songs_);
    SortArtists(artists, OptionalInt(args, "sortType", 0),
                OptionalInt(args, "orderType", 0) == 1,
                OptionalBool(args, "ignoreCase", true));
    result->Success(EncodableValue(artists));
    return;
  }

  if (method == "queryGenres") {
    EnsureLibrary();

    EncodableList genres = BuildGenreMaps(songs_);
    SortByString(genres, "name", OptionalInt(args, "orderType", 0) == 1,
                 OptionalBool(args, "ignoreCase", true));
    result->Success(EncodableValue(genres));
    return;
  }

  if (method == "queryPlaylists") {
    EncodableList playlists;
    for (const Playlist& playlist : playlists_) {
      EncodableMap map;
      map[EncodableValue("_id")] = EncodableValue(playlist.id);
      map[EncodableValue("name")] = EncodableValue(playlist.name);
      map[EncodableValue("_data")] = EncodableValue(playlist.author);
      map[EncodableValue("date_added")] =
          EncodableValue(static_cast<int64_t>(playlist.date_added));
      map[EncodableValue("date_modified")] =
          EncodableValue(static_cast<int64_t>(playlist.date_modified));
      map[EncodableValue("num_of_songs")] =
          EncodableValue(static_cast<int>(playlist.audio_ids.size()));
      playlists.push_back(EncodableValue(map));
    }

    const bool descending = OptionalInt(args, "orderType", 0) == 1;
    if (OptionalInt(args, "sortType", 0) == 1) {
      SortByInt(playlists, "date_added", descending);
    } else {
      SortByString(playlists, "name", descending,
                   OptionalBool(args, "ignoreCase", true));
    }
    result->Success(EncodableValue(playlists));
    return;
  }

  if (method == "queryAudiosFrom") {
    EnsureLibrary();

    const int type = OptionalInt(args, "type", 0);
    const EncodableValue* where = FindKey(args, "where");
    const std::string where_text = StringOf(where);
    const long long where_number = IntOf(where);

    int playlist_index = -1;
    if (type == 6) {
      for (size_t i = 0; i < playlists_.size(); ++i) {
        if (playlists_[i].id == where_number) {
          playlist_index = static_cast<int>(i);
          break;
        }
      }
    }

    EncodableList songs;
    for (const EncodableValue& song : songs_) {
      const EncodableMap* map = MapOf(song);
      if (map == nullptr) {
        continue;
      }
      bool matches = false;
      switch (type) {
        case 0:  // ALBUM name
          matches = LowerAscii(StringOf(FindKey(*map, "album"))) ==
                    LowerAscii(where_text);
          break;
        case 1:  // ALBUM id
          matches = IntOf(FindKey(*map, "album_id")) == where_number;
          break;
        case 2:  // ARTIST name
          matches = LowerAscii(StringOf(FindKey(*map, "artist"))) ==
                    LowerAscii(where_text);
          break;
        case 3:  // ARTIST id
          matches = IntOf(FindKey(*map, "artist_id")) == where_number;
          break;
        case 4:  // GENRE name
          matches = LowerAscii(StringOf(FindKey(*map, "genre"))) ==
                    LowerAscii(where_text);
          break;
        case 5:  // GENRE id
          matches = IntOf(FindKey(*map, "genre_id")) == where_number;
          break;
        case 6:  // PLAYLIST id
          if (playlist_index >= 0) {
            const auto& ids = playlists_[playlist_index].audio_ids;
            matches = std::find(ids.begin(), ids.end(),
                                static_cast<int>(IntOf(FindKey(*map, "_id")))) !=
                      ids.end();
          }
          break;
        default:
          break;
      }
      if (matches) {
        songs.push_back(song);
      }
    }

    SortSongs(songs, OptionalInt(args, "sortType", 0),
              OptionalInt(args, "orderType", 0) == 1,
              OptionalBool(args, "ignoreCase", true));
    result->Success(EncodableValue(songs));
    return;
  }

  if (method == "queryWithFilters") {
    EnsureLibrary();

    const int with_type = OptionalInt(args, "withType", 0);
    const int arg_type = OptionalInt(args, "args", 0);
    const std::string value = OptionalString(args, "argsVal");

    EncodableList output;
    if (with_type == 2) {  // PLAYLISTS
      for (const Playlist& playlist : playlists_) {
        if (!ContainsIgnoreCase(playlist.name, value)) {
          continue;
        }
        EncodableMap map;
        map[EncodableValue("_id")] = EncodableValue(playlist.id);
        map[EncodableValue("name")] = EncodableValue(playlist.name);
        map[EncodableValue("_data")] = EncodableValue(playlist.author);
        map[EncodableValue("date_added")] =
            EncodableValue(static_cast<int64_t>(playlist.date_added));
        map[EncodableValue("date_modified")] =
            EncodableValue(static_cast<int64_t>(playlist.date_modified));
        map[EncodableValue("num_of_songs")] =
            EncodableValue(static_cast<int>(playlist.audio_ids.size()));
        output.push_back(EncodableValue(map));
      }
    } else if (with_type == 0) {  // AUDIOS
      const char* key = "title";
      switch (arg_type) {
        case 1:
          key = "_display_name";
          break;
        case 2:
          key = "album";
          break;
        case 3:
          key = "artist";
          break;
        default:
          break;
      }
      for (const EncodableValue& song : songs_) {
        const EncodableMap* map = MapOf(song);
        if (map != nullptr &&
            ContainsIgnoreCase(StringOf(FindKey(*map, key)), value)) {
          output.push_back(song);
        }
      }
    } else if (with_type == 1) {  // ALBUMS
      const char* key = arg_type == 1 ? "artist" : "album";
      const EncodableList albums = BuildAlbumMaps(songs_);
      for (const EncodableValue& album : albums) {
        const EncodableMap* map = MapOf(album);
        if (map != nullptr &&
            ContainsIgnoreCase(StringOf(FindKey(*map, key)), value)) {
          output.push_back(album);
        }
      }
    } else if (with_type == 3) {  // ARTISTS
      const EncodableList artists = BuildArtistMaps(songs_);
      for (const EncodableValue& artist : artists) {
        const EncodableMap* map = MapOf(artist);
        if (map != nullptr &&
            ContainsIgnoreCase(StringOf(FindKey(*map, "artist")), value)) {
          output.push_back(artist);
        }
      }
    } else {  // GENRES
      const EncodableList genres = BuildGenreMaps(songs_);
      for (const EncodableValue& genre : genres) {
        const EncodableMap* map = MapOf(genre);
        if (map != nullptr &&
            ContainsIgnoreCase(StringOf(FindKey(*map, "name")), value)) {
          output.push_back(genre);
        }
      }
    }

    result->Success(EncodableValue(output));
    return;
  }

  if (method == "queryArtwork") {
    EnsureLibrary();

    const int type = OptionalInt(args, "type", 0);
    const long long id = IntOf(FindKey(args, "id"));

    std::wstring path;
    if (type == 0) {
      const auto it = id_to_path_.find(static_cast<int>(id));
      if (it != id_to_path_.end()) {
        path = it->second;
      }
    } else if (type == 2) {
      for (const Playlist& playlist : playlists_) {
        if (playlist.id != id || playlist.audio_ids.empty()) {
          continue;
        }
        const auto it = id_to_path_.find(playlist.audio_ids.front());
        if (it != id_to_path_.end()) {
          path = it->second;
        }
        break;
      }
    } else {
      const char* key = "album_id";
      if (type == 3) {
        key = "artist_id";
      } else if (type == 4) {
        key = "genre_id";
      }
      for (const EncodableValue& song : songs_) {
        const EncodableMap* map = MapOf(song);
        if (map == nullptr || IntOf(FindKey(*map, key)) != id) {
          continue;
        }
        path = Utf8ToWide(StringOf(FindKey(*map, "_data")));
        break;
      }
    }

    const std::vector<uint8_t> artwork = ReadArtwork(path);
    if (artwork.empty()) {
      result->Success(EncodableValue());
    } else {
      result->Success(EncodableValue(artwork));
    }
    return;
  }

  if (method == "queryAllPath") {
    EncodableList paths;
    for (const std::wstring& root : MusicLibraryRoots()) {
      paths.push_back(EncodableValue(WideToUtf8(root)));
    }
    result->Success(EncodableValue(paths));
    return;
  }

  if (method == "queryDeviceInfo") {
    EncodableMap info;
    wchar_t computer_name[MAX_COMPUTERNAME_LENGTH + 1];
    DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
    if (GetComputerNameW(computer_name, &size)) {
      info[EncodableValue("device_model")] =
          EncodableValue(WideToUtf8(computer_name));
    } else {
      info[EncodableValue("device_model")] = EncodableValue("Windows");
    }
    info[EncodableValue("device_sys_type")] = EncodableValue("Windows");

    OSVERSIONINFOEXW version{};
    version.dwOSVersionInfoSize = sizeof(OSVERSIONINFOEXW);
    using RtlGetVersionFn = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll != nullptr) {
      const auto rtl_get_version =
          reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"));
      if (rtl_get_version != nullptr) {
        rtl_get_version(reinterpret_cast<PRTL_OSVERSIONINFOW>(&version));
      }
    }
    info[EncodableValue("device_sys_version")] =
        EncodableValue(static_cast<int>(version.dwMajorVersion));
    result->Success(EncodableValue(info));
    return;
  }

  if (method == "permissionsStatus" || method == "permissionsRequest") {
    result->Success(EncodableValue(true));
    return;
  }

  if (method == "setLogConfig") {
    result->Success(EncodableValue(true));
    return;
  }

  if (method == "scan") {
    InvalidateLibrary();
    result->Success(EncodableValue(true));
    return;
  }

  if (method == "createPlaylist") {
    const std::string name = OptionalString(args, "playlistName");
    if (name.empty()) {
      result->Success(EncodableValue(false));
      return;
    }
    for (const Playlist& playlist : playlists_) {
      if (LowerAscii(playlist.name) == LowerAscii(name)) {
        result->Success(EncodableValue(false));
        return;
      }
    }
    Playlist playlist;
    playlist.id = next_playlist_id_++;
    playlist.name = name;
    playlist.author = OptionalString(args, "playlistAuthor");
    playlist.description = OptionalString(args, "playlistDesc");
    playlist.date_added = NowSeconds();
    playlist.date_modified = playlist.date_added;
    playlists_.push_back(std::move(playlist));
    SavePlaylists();
    result->Success(EncodableValue(true));
    return;
  }

  if (method == "removePlaylist") {
    const long long playlist_id = IntOf(FindKey(args, "playlistId"));
    const auto it = std::find_if(
        playlists_.begin(), playlists_.end(),
        [playlist_id](const Playlist& p) { return p.id == playlist_id; });
    if (it == playlists_.end()) {
      result->Success(EncodableValue(false));
      return;
    }
    playlists_.erase(it);
    SavePlaylists();
    result->Success(EncodableValue(true));
    return;
  }

  if (method == "renamePlaylist") {
    const long long playlist_id = IntOf(FindKey(args, "playlistId"));
    const std::string new_name = OptionalString(args, "newPlName");
    for (Playlist& playlist : playlists_) {
      if (playlist.id != playlist_id) {
        continue;
      }
      if (new_name.empty()) {
        result->Success(EncodableValue(false));
        return;
      }
      playlist.name = new_name;
      playlist.date_modified = NowSeconds();
      SavePlaylists();
      result->Success(EncodableValue(true));
      return;
    }
    result->Success(EncodableValue(false));
    return;
  }

  if (method == "addToPlaylist") {
    EnsureLibrary();
    const long long playlist_id = IntOf(FindKey(args, "playlistId"));
    const long long audio_id = IntOf(FindKey(args, "audioId"));
    if (id_to_path_.count(static_cast<int>(audio_id)) == 0) {
      result->Success(EncodableValue(false));
      return;
    }
    for (Playlist& playlist : playlists_) {
      if (playlist.id != playlist_id) {
        continue;
      }
      const auto it =
          std::find(playlist.audio_ids.begin(), playlist.audio_ids.end(),
                    static_cast<int>(audio_id));
      if (it == playlist.audio_ids.end()) {
        playlist.audio_ids.push_back(static_cast<int>(audio_id));
        playlist.date_modified = NowSeconds();
        SavePlaylists();
      }
      result->Success(EncodableValue(true));
      return;
    }
    result->Success(EncodableValue(false));
    return;
  }

  if (method == "removeFromPlaylist") {
    const long long playlist_id = IntOf(FindKey(args, "playlistId"));
    const long long audio_id = IntOf(FindKey(args, "audioId"));
    for (Playlist& playlist : playlists_) {
      if (playlist.id != playlist_id) {
        continue;
      }
      const auto it =
          std::find(playlist.audio_ids.begin(), playlist.audio_ids.end(),
                    static_cast<int>(audio_id));
      if (it == playlist.audio_ids.end()) {
        result->Success(EncodableValue(false));
        return;
      }
      playlist.audio_ids.erase(it);
      playlist.date_modified = NowSeconds();
      SavePlaylists();
      result->Success(EncodableValue(true));
      return;
    }
    result->Success(EncodableValue(false));
    return;
  }

  if (method == "moveItemTo") {
    const long long playlist_id = IntOf(FindKey(args, "playlistId"));
    const long long from = IntOf(FindKey(args, "from"));
    const long long to = IntOf(FindKey(args, "to"));
    for (Playlist& playlist : playlists_) {
      if (playlist.id != playlist_id) {
        continue;
      }
      const int length = static_cast<int>(playlist.audio_ids.size());
      if (from < 0 || to < 0 || from >= length || to >= length) {
        result->Success(EncodableValue(false));
        return;
      }
      const int value = playlist.audio_ids[static_cast<size_t>(from)];
      playlist.audio_ids.erase(playlist.audio_ids.begin() + from);
      playlist.audio_ids.insert(playlist.audio_ids.begin() + to, value);
      playlist.date_modified = NowSeconds();
      SavePlaylists();
      result->Success(EncodableValue(true));
      return;
    }
    result->Success(EncodableValue(false));
    return;
  }

  result->NotImplemented();
}

}  // namespace on_audio_query_windows
