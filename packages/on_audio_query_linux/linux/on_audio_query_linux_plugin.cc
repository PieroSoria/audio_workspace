#include "include/on_audio_query_linux/on_audio_query_linux_plugin.h"

#include <glib.h>
#include <glib/gstdio.h>
#include <sys/stat.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifdef ONAQ_HAVE_TAGLIB
#include <taglib/audioproperties.h>
#include <taglib/fileref.h>
#include <taglib/tag.h>
#endif

namespace {

constexpr int64_t kLibraryTtlMicroseconds = 60 * G_USEC_PER_SEC;

struct ScannedFile {
  std::string path;
  std::string file_name;
  std::string display_name_wo_ext;
  std::string extension;
  int64_t size = 0;
  int64_t date_modified = 0;
  int64_t date_added = 0;
};

struct AudioMetadata {
  std::string title;
  std::string artist;
  std::string album;
  std::string album_artist;
  std::string genre;
  std::string composer;
  int track = 0;
  int64_t duration_ms = 0;
};

struct SongEntry {
  ScannedFile file;
  AudioMetadata metadata;
  int32_t id = 0;
  int32_t album_id = 0;
  int32_t artist_id = 0;
  int32_t genre_id = 0;
  std::string title;
  std::string artist;
  std::string album;
  std::string genre;
};

struct AlbumEntry {
  int32_t id = 0;
  std::string album;
  std::string artist;
  int count = 0;
};

struct ArtistEntry {
  int32_t id = 0;
  std::string artist;
  std::unordered_set<int32_t> albums;
  int tracks = 0;
};

struct GenreEntry {
  int32_t id = 0;
  std::string name;
  int count = 0;
};

struct Playlist {
  int32_t id = 0;
  std::string name;
  std::string author;
  std::string description;
  int64_t date_added = 0;
  int64_t date_modified = 0;
  std::vector<int32_t> audio_ids;
};

struct OnAudioQueryLinuxPlugin {
  std::vector<SongEntry> entries;
  std::unordered_map<int32_t, std::string> id_to_path;
  bool loaded = false;
  int64_t loaded_at = 0;
  std::vector<Playlist> playlists;
  int32_t next_playlist_id = 1;
};

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

std::string ToLower(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return value;
}

bool ContainsIgnoreCase(const std::string& haystack, const std::string& needle) {
  if (needle.empty()) {
    return true;
  }
  return ToLower(haystack).find(ToLower(needle)) != std::string::npos;
}

template <typename T>
int CompareValues(const T& lhs, const T& rhs) {
  if (lhs == rhs) {
    return 0;
  }
  return lhs < rhs ? -1 : 1;
}

int CompareStrings(const std::string& lhs, const std::string& rhs,
                   bool ignore_case) {
  return CompareValues(ignore_case ? ToLower(lhs) : lhs,
                       ignore_case ? ToLower(rhs) : rhs);
}

// FNV-1a, matching the Windows/macOS implementations.
int32_t StableId(const std::string& seed) {
  uint32_t hash = 2166136261u;
  for (const unsigned char byte : seed) {
    hash ^= byte;
    hash *= 16777619u;
  }
  const int32_t id = static_cast<int32_t>(hash & 0x7FFFFFFF);
  return id == 0 ? 1 : id;
}

int64_t NowSeconds() {
  return static_cast<int64_t>(g_get_real_time() / G_USEC_PER_SEC);
}

const std::unordered_set<std::string>& AudioExtensions() {
  static const std::unordered_set<std::string> kExtensions = {
      "mp3",  "m4a",  "m4b",  "m4p",  "aac",  "flac", "wav",  "ogg",
      "oga",  "opus", "wma",  "aiff", "aif",  "alac", "ape",  "wv",
      "mka",  "amr",  "ac3",  "dts",  "tta",  "dsf",  "dff",  "mpc",
      "spx",  "3gp",
  };
  return kExtensions;
}

std::string ExtensionOf(const std::string& name) {
  const std::string::size_type dot = name.find_last_of('.');
  if (dot == std::string::npos || dot + 1 >= name.size()) {
    return {};
  }
  return ToLower(name.substr(dot + 1));
}

void ParseFileName(const std::string& name, std::string* title,
                   std::string* artist) {
  const std::string::size_type dash = name.find(" - ");
  if (dash != std::string::npos && dash > 0 && dash + 3 < name.size()) {
    *artist = name.substr(0, dash);
    *title = name.substr(dash + 3);
  } else {
    *title = name;
  }
}

// ---------------------------------------------------------------------------
// FlValue helpers
// ---------------------------------------------------------------------------

int64_t ValueInt(FlValue* map, const char* key, int64_t fallback) {
  if (map == nullptr || fl_value_get_type(map) != FL_VALUE_TYPE_MAP) {
    return fallback;
  }
  FlValue* value = fl_value_lookup_string(map, key);
  if (value != nullptr && fl_value_get_type(value) == FL_VALUE_TYPE_INT) {
    return fl_value_get_int(value);
  }
  return fallback;
}

bool ValueBool(FlValue* map, const char* key, bool fallback) {
  if (map == nullptr || fl_value_get_type(map) != FL_VALUE_TYPE_MAP) {
    return fallback;
  }
  FlValue* value = fl_value_lookup_string(map, key);
  if (value != nullptr && fl_value_get_type(value) == FL_VALUE_TYPE_BOOL) {
    return fl_value_get_bool(value) != FALSE;
  }
  return fallback;
}

std::string ValueString(FlValue* map, const char* key) {
  if (map == nullptr || fl_value_get_type(map) != FL_VALUE_TYPE_MAP) {
    return {};
  }
  FlValue* value = fl_value_lookup_string(map, key);
  if (value != nullptr && fl_value_get_type(value) == FL_VALUE_TYPE_STRING) {
    return fl_value_get_string(value);
  }
  return {};
}

FlValue* StringOrNull(const std::string& value) {
  return value.empty() ? fl_value_new_null() : fl_value_new_string(value.c_str());
}

FlValue* IntOrNull(int64_t value, bool present) {
  return present ? fl_value_new_int(value) : fl_value_new_null();
}

// ---------------------------------------------------------------------------
// Scanning and metadata
// ---------------------------------------------------------------------------

AudioMetadata ReadMetadata(const std::string& path,
                           const std::string& display_name) {
  AudioMetadata metadata;

#ifdef ONAQ_HAVE_TAGLIB
  TagLib::FileRef reference(path.c_str(), true,
                            TagLib::AudioProperties::Fast);
  if (!reference.isNull()) {
    if (TagLib::Tag* tag = reference.tag()) {
      metadata.title = tag->title().to8Bit(true);
      metadata.artist = tag->artist().to8Bit(true);
      metadata.album = tag->album().to8Bit(true);
      metadata.genre = tag->genre().to8Bit(true);
      metadata.track = static_cast<int>(tag->track());
    }
    if (TagLib::AudioProperties* properties = reference.audioProperties()) {
      metadata.duration_ms = properties->lengthInMilliseconds();
    }
  }
#endif

  std::string fallback_title;
  std::string fallback_artist;
  ParseFileName(display_name, &fallback_title, &fallback_artist);
  if (metadata.title.empty()) {
    metadata.title = fallback_title;
  }
  if (metadata.artist.empty()) {
    metadata.artist = fallback_artist;
  }

  return metadata;
}

void ScanFolder(const std::string& folder, std::vector<ScannedFile>& out) {
  GDir* directory = g_dir_open(folder.c_str(), 0, nullptr);
  if (directory == nullptr) {
    return;
  }

  const gchar* name = nullptr;
  while ((name = g_dir_read_name(directory)) != nullptr) {
    if (name[0] == '.') {
      continue;
    }

    const std::string full_path =
        folder + G_DIR_SEPARATOR_S + std::string(name);
    struct stat info {};
    if (g_lstat(full_path.c_str(), &info) != 0) {
      continue;
    }
    if (S_ISLNK(info.st_mode)) {
      continue;
    }
    if (S_ISDIR(info.st_mode)) {
      ScanFolder(full_path, out);
      continue;
    }
    if (!S_ISREG(info.st_mode)) {
      continue;
    }

    const std::string file_name(name);
    const std::string extension = ExtensionOf(file_name);
    if (AudioExtensions().count(extension) == 0) {
      continue;
    }

    const std::string::size_type dot = file_name.find_last_of('.');
    ScannedFile file;
    file.path = full_path;
    file.file_name = file_name;
    file.display_name_wo_ext =
        dot == std::string::npos ? file_name : file_name.substr(0, dot);
    file.extension = extension;
    file.size = static_cast<int64_t>(info.st_size);
    file.date_modified = static_cast<int64_t>(info.st_mtime);
    file.date_added = static_cast<int64_t>(info.st_ctime);
    out.push_back(std::move(file));
  }

  g_dir_close(directory);
}

std::vector<std::string> MusicRoots() {
  std::vector<std::string> roots;
  std::unordered_set<std::string> seen;

  auto add = [&roots, &seen](const std::string& path) {
    if (path.empty() || !g_file_test(path.c_str(), G_FILE_TEST_IS_DIR)) {
      return;
    }
    if (seen.insert(path).second) {
      roots.push_back(path);
    }
  };

  const gchar* music = g_get_user_special_dir(G_USER_DIRECTORY_MUSIC);
  if (music != nullptr) {
    add(music);
  }

  const gchar* home = g_get_home_dir();
  if (home != nullptr) {
    add(std::string(home) + G_DIR_SEPARATOR_S "Music");
  }

  return roots;
}

SongEntry MakeEntry(const ScannedFile& file) {
  SongEntry entry;
  entry.file = file;
  entry.metadata = ReadMetadata(file.path, file.display_name_wo_ext);
  entry.title = entry.metadata.title;
  entry.artist = entry.metadata.artist;
  entry.album = entry.metadata.album;
  entry.genre = entry.metadata.genre;
  entry.id = StableId(file.path);
  entry.album_id =
      entry.album.empty()
          ? 0
          : StableId("album\x1f" + entry.album + "\x1f" +
                     (entry.metadata.album_artist.empty()
                          ? entry.artist
                          : entry.metadata.album_artist));
  entry.artist_id =
      entry.artist.empty() ? 0 : StableId("artist\x1f" + entry.artist);
  entry.genre_id =
      entry.genre.empty() ? 0 : StableId("genre\x1f" + entry.genre);
  return entry;
}

std::vector<SongEntry> ScanFolderAsSongs(const std::string& folder) {
  std::vector<ScannedFile> files;
  ScanFolder(folder, files);
  std::sort(files.begin(), files.end(),
            [](const ScannedFile& a, const ScannedFile& b) {
              return ToLower(a.path) < ToLower(b.path);
            });

  std::vector<SongEntry> songs;
  std::unordered_set<int32_t> used_ids;
  for (const ScannedFile& file : files) {
    SongEntry entry = MakeEntry(file);
    while (used_ids.count(entry.id) > 0) {
      entry.id = entry.id == INT32_MAX ? 1 : entry.id + 1;
    }
    used_ids.insert(entry.id);
    songs.push_back(std::move(entry));
  }
  return songs;
}

std::vector<SongEntry> EnsureLibrary(OnAudioQueryLinuxPlugin* plugin) {
  const int64_t now = g_get_monotonic_time();
  if (plugin->loaded && now - plugin->loaded_at < kLibraryTtlMicroseconds) {
    return plugin->entries;
  }

  plugin->entries.clear();
  plugin->id_to_path.clear();

  for (const std::string& root : MusicRoots()) {
    for (SongEntry entry : ScanFolderAsSongs(root)) {
      while (plugin->id_to_path.count(entry.id) > 0) {
        entry.id = entry.id == INT32_MAX ? 1 : entry.id + 1;
      }
      plugin->id_to_path[entry.id] = entry.file.path;
      plugin->entries.push_back(std::move(entry));
    }
  }

  plugin->loaded = true;
  plugin->loaded_at = now;
  return plugin->entries;
}

// ---------------------------------------------------------------------------
// Playlist persistence
// ---------------------------------------------------------------------------

std::string Base64Encode(const std::string& input) {
  static const char kAlphabet[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string output;
  output.reserve(((input.size() + 2) / 3) * 4);
  size_t index = 0;
  while (index + 2 < input.size()) {
    const uint32_t value =
        (static_cast<uint32_t>(static_cast<uint8_t>(input[index])) << 16) |
        (static_cast<uint32_t>(static_cast<uint8_t>(input[index + 1])) << 8) |
        static_cast<uint32_t>(static_cast<uint8_t>(input[index + 2]));
    output.push_back(kAlphabet[(value >> 18) & 0x3F]);
    output.push_back(kAlphabet[(value >> 12) & 0x3F]);
    output.push_back(kAlphabet[(value >> 6) & 0x3F]);
    output.push_back(kAlphabet[value & 0x3F]);
    index += 3;
  }
  const size_t remaining = input.size() - index;
  if (remaining == 1) {
    const uint32_t value =
        static_cast<uint32_t>(static_cast<uint8_t>(input[index])) << 16;
    output.push_back(kAlphabet[(value >> 18) & 0x3F]);
    output.push_back(kAlphabet[(value >> 12) & 0x3F]);
    output.append("==");
  } else if (remaining == 2) {
    const uint32_t value =
        (static_cast<uint32_t>(static_cast<uint8_t>(input[index])) << 16) |
        (static_cast<uint32_t>(static_cast<uint8_t>(input[index + 1])) << 8);
    output.push_back(kAlphabet[(value >> 18) & 0x3F]);
    output.push_back(kAlphabet[(value >> 12) & 0x3F]);
    output.push_back(kAlphabet[(value >> 6) & 0x3F]);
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

// $XDG_CONFIG_HOME/on_audio_query/playlists.dat
std::string PlaylistsFilePath() {
  const gchar* config = g_get_user_config_dir();
  if (config == nullptr || config[0] == '\0') {
    return {};
  }
  std::string directory =
      std::string(config) + G_DIR_SEPARATOR_S "on_audio_query";
  g_mkdir_with_parents(directory.c_str(), 0700);
  return directory + G_DIR_SEPARATOR_S "playlists.dat";
}

void SavePlaylists(const OnAudioQueryLinuxPlugin* plugin) {
  const std::string path = PlaylistsFilePath();
  if (path.empty()) {
    return;
  }

  std::string contents = "ONAQUERY_PLAYLISTS 1\n";
  for (const Playlist& playlist : plugin->playlists) {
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

  g_file_set_contents(path.c_str(), contents.data(),
                      static_cast<gssize>(contents.size()), nullptr);
}

void LoadPlaylists(OnAudioQueryLinuxPlugin* plugin) {
  const std::string path = PlaylistsFilePath();
  if (path.empty() || !g_file_test(path.c_str(), G_FILE_TEST_EXISTS)) {
    return;
  }
  gchar* contents = nullptr;
  gsize length = 0;
  if (!g_file_get_contents(path.c_str(), &contents, &length, nullptr)) {
    return;
  }

  std::string text(contents, length);
  g_free(contents);

  std::vector<std::string> lines = SplitBy(text, '\n');
  for (std::string& line : lines) {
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
    playlist.id = static_cast<int32_t>(std::strtol(fields[1].c_str(), nullptr, 10));
    playlist.date_added = std::strtoll(fields[2].c_str(), nullptr, 10);
    playlist.date_modified =
        std::strtoll(fields[3].c_str(), nullptr, 10);
    if (playlist.date_modified == 0) {
      playlist.date_modified = playlist.date_added;
    }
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
      playlist.audio_ids.push_back(
          static_cast<int32_t>(std::strtol(id.c_str(), nullptr, 10)));
    }
    plugin->next_playlist_id =
        std::max(plugin->next_playlist_id, playlist.id + 1);
    plugin->playlists.push_back(std::move(playlist));
  }
}

// ---------------------------------------------------------------------------
// Artwork extraction
// ---------------------------------------------------------------------------

std::vector<uint8_t> ReadFileBytes(const std::string& path,
                                   size_t max_bytes) {
  struct stat info {};
  if (g_stat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode) ||
      info.st_size <= 0 || static_cast<uint64_t>(info.st_size) > max_bytes) {
    return {};
  }
  gchar* contents = nullptr;
  gsize length = 0;
  if (!g_file_get_contents(path.c_str(), &contents, &length, nullptr)) {
    return {};
  }
  std::vector<uint8_t> bytes(contents, contents + length);
  g_free(contents);
  return bytes;
}

std::vector<uint8_t> SliceBytes(const std::vector<uint8_t>& bytes,
                                size_t start, size_t end) {
  if (start >= end || end > bytes.size()) {
    return {};
  }
  return std::vector<uint8_t>(bytes.begin() + static_cast<ptrdiff_t>(start),
                              bytes.begin() + static_cast<ptrdiff_t>(end));
}

// Reads `cover.jpg`, `folder.png` and friends from the audio file's folder.
std::vector<uint8_t> ReadSidecarArtwork(const std::string& audio_path) {
  const std::string::size_type slash = audio_path.find_last_of('/');
  if (slash == std::string::npos) {
    return {};
  }
  const std::string directory = audio_path.substr(0, slash + 1);
  static const char* const kNames[] = {
      "cover.jpg",  "cover.jpeg",  "cover.png",  "folder.jpg", "folder.jpeg",
      "folder.png", "front.jpg",   "front.jpeg", "front.png",  "album.jpg",
      "album.png",  "albumart.jpg", "albumart.png",
  };
  for (const char* name : kNames) {
    const std::string candidate = directory + name;
    if (!g_file_test(candidate.c_str(), G_FILE_TEST_IS_REGULAR)) {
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

// Sidecar files are rare on Linux, so fall back to scanning the audio file for
// an embedded JPEG or PNG. This is dependency free (no TagLib) and works for
// files that store an ID3 APIC, a FLAC PICTURE block or an MP4 covr atom.
std::vector<uint8_t> ReadEmbeddedArtwork(const std::string& audio_path) {
  const std::vector<uint8_t> bytes =
      ReadFileBytes(audio_path, static_cast<size_t>(64 * 1024 * 1024));
  if (bytes.size() < 8) {
    return {};
  }

  constexpr size_t kMinimumArtworkSize = 1024;
  std::vector<uint8_t> best;

  // JPEG: 0xFFD8 ... 0xFFD9
  for (size_t index = 0; index + 3 < bytes.size(); ++index) {
    if (bytes[index] != 0xFF || bytes[index + 1] != 0xD8 ||
        bytes[index + 2] != 0xFF) {
      continue;
    }
    for (size_t end = index + 2; end + 1 < bytes.size(); ++end) {
      if (bytes[end] == 0xFF && bytes[end + 1] == 0xD9) {
        const size_t length = end + 2 - index;
        if (length >= kMinimumArtworkSize && length > best.size()) {
          best = SliceBytes(bytes, index, end + 2);
        }
        index = end + 1;
        break;
      }
    }
  }

  // PNG: 89 50 4E 47 0D 0A 1A 0A ... IEND <crc>
  static const uint8_t kPngSignature[] = {0x89, 0x50, 0x4E, 0x47,
                                          0x0D, 0x0A, 0x1A, 0x0A};
  for (size_t index = 0; index + 8 < bytes.size(); ++index) {
    if (std::memcmp(bytes.data() + index, kPngSignature,
                    sizeof(kPngSignature)) != 0) {
      continue;
    }
    for (size_t end = index + 8; end + 8 <= bytes.size(); ++end) {
      if (std::memcmp(bytes.data() + end, "IEND", 4) == 0) {
        const size_t length = end + 8 - index;
        if (length >= kMinimumArtworkSize && length > best.size()) {
          best = SliceBytes(bytes, index, end + 8);
        }
        index = end + 7;
        break;
      }
    }
  }

  return best;
}

std::vector<uint8_t> ReadArtwork(const std::string& audio_path) {
  if (audio_path.empty()) {
    return {};
  }
  std::vector<uint8_t> artwork = ReadSidecarArtwork(audio_path);
  if (artwork.empty()) {
    artwork = ReadEmbeddedArtwork(audio_path);
  }
  return artwork;
}

// ---------------------------------------------------------------------------
// Serialization and sorting
// ---------------------------------------------------------------------------

FlValue* SongMap(const SongEntry& entry) {
  FlValue* map = fl_value_new_map();
  fl_value_set_string_take(map, "_id", fl_value_new_int(entry.id));
  fl_value_set_string_take(map, "_data",
                           fl_value_new_string(entry.file.path.c_str()));
  fl_value_set_string_take(map, "_uri",
                           fl_value_new_string(entry.file.path.c_str()));
  fl_value_set_string_take(map, "_display_name",
                           fl_value_new_string(entry.file.file_name.c_str()));
  fl_value_set_string_take(
      map, "_display_name_wo_ext",
      fl_value_new_string(entry.file.display_name_wo_ext.c_str()));
  fl_value_set_string_take(map, "_size", fl_value_new_int(entry.file.size));
  fl_value_set_string_take(map, "album", StringOrNull(entry.album));
  fl_value_set_string_take(map, "album_id",
                           IntOrNull(entry.album_id, entry.album_id != 0));
  fl_value_set_string_take(map, "artist", StringOrNull(entry.artist));
  fl_value_set_string_take(map, "artist_id",
                           IntOrNull(entry.artist_id, entry.artist_id != 0));
  fl_value_set_string_take(map, "genre", StringOrNull(entry.genre));
  fl_value_set_string_take(map, "genre_id",
                           IntOrNull(entry.genre_id, entry.genre_id != 0));
  fl_value_set_string_take(map, "bookmark", fl_value_new_null());
  fl_value_set_string_take(
      map, "composer",
      StringOrNull(entry.metadata.composer));
  fl_value_set_string_take(map, "date_added",
                           fl_value_new_int(entry.file.date_added));
  fl_value_set_string_take(map, "date_modified",
                           fl_value_new_int(entry.file.date_modified));
  fl_value_set_string_take(map, "duration",
                           fl_value_new_int(entry.metadata.duration_ms));
  fl_value_set_string_take(map, "title",
                           fl_value_new_string(entry.title.c_str()));
  fl_value_set_string_take(map, "track",
                           IntOrNull(entry.metadata.track,
                                     entry.metadata.track > 0));
  fl_value_set_string_take(
      map, "file_extension",
      fl_value_new_string(entry.file.extension.c_str()));
  fl_value_set_string_take(map, "is_alarm", fl_value_new_bool(FALSE));
  fl_value_set_string_take(map, "is_audiobook", fl_value_new_bool(FALSE));
  fl_value_set_string_take(map, "is_music", fl_value_new_bool(TRUE));
  fl_value_set_string_take(map, "is_notification", fl_value_new_bool(FALSE));
  fl_value_set_string_take(map, "is_podcast", fl_value_new_bool(FALSE));
  fl_value_set_string_take(map, "is_ringtone", fl_value_new_bool(FALSE));
  return map;
}

void SortSongs(std::vector<SongEntry>& songs, int sort_type, bool descending,
               bool ignore_case) {
  std::stable_sort(
      songs.begin(), songs.end(),
      [&](const SongEntry& a, const SongEntry& b) {
        int comparison = 0;
        switch (sort_type) {
          case 1:
            comparison = CompareStrings(a.artist, b.artist, ignore_case);
            break;
          case 2:
            comparison = CompareStrings(a.album, b.album, ignore_case);
            break;
          case 3:
            comparison = CompareValues(a.metadata.duration_ms,
                                       b.metadata.duration_ms);
            break;
          case 4:
            comparison = CompareValues(a.file.date_added, b.file.date_added);
            break;
          case 5:
            comparison = CompareValues(a.file.size, b.file.size);
            break;
          case 6:
            comparison = CompareStrings(a.file.file_name, b.file.file_name,
                                        ignore_case);
            break;
          default:
            comparison = CompareStrings(a.title, b.title, ignore_case);
            break;
        }
        return descending ? comparison > 0 : comparison < 0;
      });
}

std::vector<AlbumEntry> BuildAlbums(const std::vector<SongEntry>& songs) {
  std::vector<AlbumEntry> albums;
  std::unordered_map<int32_t, size_t> index;
  for (const SongEntry& song : songs) {
    if (song.album_id == 0) {
      continue;
    }
    const auto it = index.find(song.album_id);
    if (it == index.end()) {
      index[song.album_id] = albums.size();
      AlbumEntry entry;
      entry.id = song.album_id;
      entry.album = song.album;
      entry.artist = song.artist;
      entry.count = 1;
      albums.push_back(std::move(entry));
    } else {
      albums[it->second].count += 1;
    }
  }
  return albums;
}

std::vector<ArtistEntry> BuildArtists(const std::vector<SongEntry>& songs) {
  std::vector<ArtistEntry> artists;
  std::unordered_map<int32_t, size_t> index;
  for (const SongEntry& song : songs) {
    if (song.artist_id == 0) {
      continue;
    }
    const auto it = index.find(song.artist_id);
    if (it == index.end()) {
      index[song.artist_id] = artists.size();
      ArtistEntry entry;
      entry.id = song.artist_id;
      entry.artist = song.artist;
      entry.tracks = 1;
      if (song.album_id != 0) {
        entry.albums.insert(song.album_id);
      }
      artists.push_back(std::move(entry));
    } else {
      ArtistEntry& entry = artists[it->second];
      entry.tracks += 1;
      if (song.album_id != 0) {
        entry.albums.insert(song.album_id);
      }
    }
  }
  return artists;
}

std::vector<GenreEntry> BuildGenres(const std::vector<SongEntry>& songs) {
  std::vector<GenreEntry> genres;
  std::unordered_map<int32_t, size_t> index;
  for (const SongEntry& song : songs) {
    if (song.genre_id == 0) {
      continue;
    }
    const auto it = index.find(song.genre_id);
    if (it == index.end()) {
      index[song.genre_id] = genres.size();
      GenreEntry entry;
      entry.id = song.genre_id;
      entry.name = song.genre;
      entry.count = 1;
      genres.push_back(std::move(entry));
    } else {
      genres[it->second].count += 1;
    }
  }
  return genres;
}

FlValue* AlbumMap(const AlbumEntry& album) {
  FlValue* map = fl_value_new_map();
  fl_value_set_string_take(map, "_id", fl_value_new_int(album.id));
  fl_value_set_string_take(map, "album",
                           fl_value_new_string(album.album.c_str()));
  fl_value_set_string_take(map, "artist", StringOrNull(album.artist));
  fl_value_set_string_take(map, "artist_id", fl_value_new_null());
  fl_value_set_string_take(map, "numsongs", fl_value_new_int(album.count));
  return map;
}

FlValue* ArtistMap(const ArtistEntry& artist) {
  FlValue* map = fl_value_new_map();
  fl_value_set_string_take(map, "_id", fl_value_new_int(artist.id));
  fl_value_set_string_take(map, "artist",
                           fl_value_new_string(artist.artist.c_str()));
  fl_value_set_string_take(map, "number_of_albums",
                           fl_value_new_int(artist.albums.size()));
  fl_value_set_string_take(map, "number_of_tracks",
                           fl_value_new_int(artist.tracks));
  return map;
}

FlValue* GenreMap(const GenreEntry& genre) {
  FlValue* map = fl_value_new_map();
  fl_value_set_string_take(map, "_id", fl_value_new_int(genre.id));
  fl_value_set_string_take(map, "name",
                           fl_value_new_string(genre.name.c_str()));
  fl_value_set_string_take(map, "num_of_songs", fl_value_new_int(genre.count));
  return map;
}

FlValue* PlaylistMap(const Playlist& playlist) {
  FlValue* map = fl_value_new_map();
  fl_value_set_string_take(map, "_id", fl_value_new_int(playlist.id));
  fl_value_set_string_take(map, "name",
                           fl_value_new_string(playlist.name.c_str()));
  fl_value_set_string_take(map, "_data",
                           fl_value_new_string(playlist.author.c_str()));
  fl_value_set_string_take(map, "date_added",
                           fl_value_new_int(playlist.date_added));
  fl_value_set_string_take(map, "date_modified",
                           fl_value_new_int(playlist.date_modified));
  fl_value_set_string_take(
      map, "num_of_songs",
      fl_value_new_int(static_cast<int64_t>(playlist.audio_ids.size())));
  return map;
}

void SortAlbums(std::vector<AlbumEntry>& albums, int sort_type,
                bool descending, bool ignore_case) {
  std::stable_sort(albums.begin(), albums.end(),
                   [&](const AlbumEntry& a, const AlbumEntry& b) {
                     int comparison = 0;
                     switch (sort_type) {
                       case 1:
                         comparison =
                             CompareStrings(a.artist, b.artist, ignore_case);
                         break;
                       case 2:
                         comparison = CompareValues(a.count, b.count);
                         break;
                       default:
                         comparison =
                             CompareStrings(a.album, b.album, ignore_case);
                         break;
                     }
                     return descending ? comparison > 0 : comparison < 0;
                   });
}

void SortArtists(std::vector<ArtistEntry>& artists, int sort_type,
                 bool descending, bool ignore_case) {
  std::stable_sort(artists.begin(), artists.end(),
                   [&](const ArtistEntry& a, const ArtistEntry& b) {
                     int comparison = 0;
                     switch (sort_type) {
                       case 1:
                         comparison = CompareValues(a.tracks, b.tracks);
                         break;
                       case 2:
                         comparison = CompareValues(a.albums.size(),
                                                    b.albums.size());
                         break;
                       default:
                         comparison =
                             CompareStrings(a.artist, b.artist, ignore_case);
                         break;
                     }
                     return descending ? comparison > 0 : comparison < 0;
                   });
}

void SortGenres(std::vector<GenreEntry>& genres, bool descending,
                bool ignore_case) {
  std::stable_sort(genres.begin(), genres.end(),
                   [&](const GenreEntry& a, const GenreEntry& b) {
                     const int comparison =
                         CompareStrings(a.name, b.name, ignore_case);
                     return descending ? comparison > 0 : comparison < 0;
                   });
}

void SortPlaylists(std::vector<Playlist>& playlists, int sort_type,
                   bool descending, bool ignore_case) {
  std::stable_sort(playlists.begin(), playlists.end(),
                   [&](const Playlist& a, const Playlist& b) {
                     const int comparison =
                         sort_type == 1
                             ? CompareValues(a.date_added, b.date_added)
                             : CompareStrings(a.name, b.name, ignore_case);
                     return descending ? comparison > 0 : comparison < 0;
                   });
}

FlValue* SongsToList(const std::vector<SongEntry>& songs) {
  FlValue* list = fl_value_new_list();
  for (const SongEntry& song : songs) {
    fl_value_append_take(list, SongMap(song));
  }
  return list;
}

// ---------------------------------------------------------------------------
// Playlist helpers
// ---------------------------------------------------------------------------

Playlist* FindPlaylist(OnAudioQueryLinuxPlugin* plugin, int64_t id) {
  for (Playlist& playlist : plugin->playlists) {
    if (playlist.id == id) {
      return &playlist;
    }
  }
  return nullptr;
}

// ---------------------------------------------------------------------------
// Method handler
// ---------------------------------------------------------------------------

void RespondSuccess(FlMethodCall* call, FlValue* value) {
  fl_method_call_respond_success(call, value, nullptr);
  fl_value_unref(value);
}

bool QuerySongs(OnAudioQueryLinuxPlugin* plugin, FlMethodCall* call,
                FlValue* args) {
  const std::string path = ValueString(args, "path");
  std::vector<SongEntry> songs =
      path.empty() ? EnsureLibrary(plugin) : ScanFolderAsSongs(path);

  SortSongs(songs, static_cast<int>(ValueInt(args, "sortType", 0)),
            ValueInt(args, "orderType", 0) == 1,
            ValueBool(args, "ignoreCase", true));
  RespondSuccess(call, SongsToList(songs));
  return true;
}

bool QueryFromFolder(OnAudioQueryLinuxPlugin* plugin, FlMethodCall* call,
                     FlValue* args) {
  (void)plugin;
  const std::string path = ValueString(args, "path");
  std::vector<SongEntry> songs;
  if (!path.empty()) {
    songs = ScanFolderAsSongs(path);
  }
  SortSongs(songs, static_cast<int>(ValueInt(args, "sortType", 0)),
            ValueInt(args, "orderType", 0) == 1,
            ValueBool(args, "ignoreCase", true));
  RespondSuccess(call, SongsToList(songs));
  return true;
}

bool QueryAlbums(OnAudioQueryLinuxPlugin* plugin, FlMethodCall* call,
                 FlValue* args) {
  std::vector<AlbumEntry> albums = BuildAlbums(EnsureLibrary(plugin));
  SortAlbums(albums, static_cast<int>(ValueInt(args, "sortType", 0)),
             ValueInt(args, "orderType", 0) == 1,
             ValueBool(args, "ignoreCase", true));

  FlValue* list = fl_value_new_list();
  for (const AlbumEntry& album : albums) {
    fl_value_append_take(list, AlbumMap(album));
  }
  RespondSuccess(call, list);
  return true;
}

bool QueryArtists(OnAudioQueryLinuxPlugin* plugin, FlMethodCall* call,
                  FlValue* args) {
  std::vector<ArtistEntry> artists = BuildArtists(EnsureLibrary(plugin));
  SortArtists(artists, static_cast<int>(ValueInt(args, "sortType", 0)),
              ValueInt(args, "orderType", 0) == 1,
              ValueBool(args, "ignoreCase", true));

  FlValue* list = fl_value_new_list();
  for (const ArtistEntry& artist : artists) {
    fl_value_append_take(list, ArtistMap(artist));
  }
  RespondSuccess(call, list);
  return true;
}

bool QueryGenres(OnAudioQueryLinuxPlugin* plugin, FlMethodCall* call,
                 FlValue* args) {
  std::vector<GenreEntry> genres = BuildGenres(EnsureLibrary(plugin));
  SortGenres(genres, ValueInt(args, "orderType", 0) == 1,
             ValueBool(args, "ignoreCase", true));

  FlValue* list = fl_value_new_list();
  for (const GenreEntry& genre : genres) {
    fl_value_append_take(list, GenreMap(genre));
  }
  RespondSuccess(call, list);
  return true;
}

bool QueryPlaylists(OnAudioQueryLinuxPlugin* plugin, FlMethodCall* call,
                    FlValue* args) {
  std::vector<Playlist> playlists = plugin->playlists;
  SortPlaylists(playlists, static_cast<int>(ValueInt(args, "sortType", 0)),
                ValueInt(args, "orderType", 0) == 1,
                ValueBool(args, "ignoreCase", true));

  FlValue* list = fl_value_new_list();
  for (const Playlist& playlist : playlists) {
    fl_value_append_take(list, PlaylistMap(playlist));
  }
  RespondSuccess(call, list);
  return true;
}

bool QueryAudiosFrom(OnAudioQueryLinuxPlugin* plugin, FlMethodCall* call,
                     FlValue* args) {
  const std::vector<SongEntry> library = EnsureLibrary(plugin);
  const int type = static_cast<int>(ValueInt(args, "type", 0));
  const std::string where_text = ValueString(args, "where");
  const int64_t where_number = ValueInt(args, "where", 0);

  const Playlist* playlist = nullptr;
  if (type == 6) {
    playlist = FindPlaylist(plugin, where_number);
  }

  std::vector<SongEntry> songs;
  for (const SongEntry& song : library) {
    bool matches = false;
    switch (type) {
      case 0:
        matches = ToLower(song.album) == ToLower(where_text);
        break;
      case 1:
        matches = song.album_id == where_number;
        break;
      case 2:
        matches = ToLower(song.artist) == ToLower(where_text);
        break;
      case 3:
        matches = song.artist_id == where_number;
        break;
      case 4:
        matches = ToLower(song.genre) == ToLower(where_text);
        break;
      case 5:
        matches = song.genre_id == where_number;
        break;
      case 6:
        if (playlist != nullptr) {
          matches = std::find(playlist->audio_ids.begin(),
                              playlist->audio_ids.end(),
                              song.id) != playlist->audio_ids.end();
        }
        break;
      default:
        break;
    }
    if (matches) {
      songs.push_back(song);
    }
  }

  SortSongs(songs, static_cast<int>(ValueInt(args, "sortType", 0)),
            ValueInt(args, "orderType", 0) == 1,
            ValueBool(args, "ignoreCase", true));
  RespondSuccess(call, SongsToList(songs));
  return true;
}

bool QueryWithFilters(OnAudioQueryLinuxPlugin* plugin, FlMethodCall* call,
                      FlValue* args) {
  const std::vector<SongEntry> library = EnsureLibrary(plugin);
  const int with_type = static_cast<int>(ValueInt(args, "withType", 0));
  const int arg_type = static_cast<int>(ValueInt(args, "args", 0));
  const std::string value = ValueString(args, "argsVal");

  FlValue* list = fl_value_new_list();

  if (with_type == 0) {
    const char* key = "title";
    switch (arg_type) {
      case 1:
        key = "display_name";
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
    for (const SongEntry& song : library) {
      const std::string& field = std::strcmp(key, "display_name") == 0
                                     ? song.file.file_name
                                     : (std::strcmp(key, "album") == 0
                                            ? song.album
                                            : (std::strcmp(key, "artist") == 0
                                                   ? song.artist
                                                   : song.title));
      if (ContainsIgnoreCase(field, value)) {
        fl_value_append_take(list, SongMap(song));
      }
    }
  } else if (with_type == 1) {
    std::vector<AlbumEntry> albums = BuildAlbums(library);
    std::vector<AlbumEntry> filtered;
    for (const AlbumEntry& album : albums) {
      const std::string& field = arg_type == 1 ? album.artist : album.album;
      if (ContainsIgnoreCase(field, value)) {
        filtered.push_back(album);
      }
    }
    SortAlbums(filtered, 0, false, true);
    for (const AlbumEntry& album : filtered) {
      fl_value_append_take(list, AlbumMap(album));
    }
  } else if (with_type == 2) {
    std::vector<Playlist> playlists = plugin->playlists;
    SortPlaylists(playlists, 0, false, true);
    for (const Playlist& playlist : playlists) {
      if (ContainsIgnoreCase(playlist.name, value)) {
        fl_value_append_take(list, PlaylistMap(playlist));
      }
    }
  } else if (with_type == 3) {
    std::vector<ArtistEntry> artists = BuildArtists(library);
    SortArtists(artists, 0, false, true);
    for (const ArtistEntry& artist : artists) {
      if (ContainsIgnoreCase(artist.artist, value)) {
        fl_value_append_take(list, ArtistMap(artist));
      }
    }
  } else {
    std::vector<GenreEntry> genres = BuildGenres(library);
    SortGenres(genres, false, true);
    for (const GenreEntry& genre : genres) {
      if (ContainsIgnoreCase(genre.name, value)) {
        fl_value_append_take(list, GenreMap(genre));
      }
    }
  }

  RespondSuccess(call, list);
  return true;
}

bool QueryArtwork(OnAudioQueryLinuxPlugin* plugin, FlMethodCall* call,
                  FlValue* args) {
  const std::vector<SongEntry> library = EnsureLibrary(plugin);
  const int type = static_cast<int>(ValueInt(args, "type", 0));
  const int64_t id = ValueInt(args, "id", 0);

  std::string path;
  if (type == 0) {
    const auto it = plugin->id_to_path.find(static_cast<int32_t>(id));
    if (it != plugin->id_to_path.end()) {
      path = it->second;
    }
  } else if (type == 2) {
    const Playlist* playlist = FindPlaylist(plugin, id);
    if (playlist != nullptr && !playlist->audio_ids.empty()) {
      const auto it =
          plugin->id_to_path.find(playlist->audio_ids.front());
      if (it != plugin->id_to_path.end()) {
        path = it->second;
      }
    }
  } else {
    for (const SongEntry& song : library) {
      int32_t candidate = song.album_id;
      if (type == 3) {
        candidate = song.artist_id;
      } else if (type == 4) {
        candidate = song.genre_id;
      }
      if (candidate != 0 && candidate == id) {
        path = song.file.path;
        break;
      }
    }
  }

  const std::vector<uint8_t> artwork = ReadArtwork(path);
  if (artwork.empty()) {
    RespondSuccess(call, fl_value_new_null());
  } else {
    RespondSuccess(call, fl_value_new_uint8_list(artwork.data(),
                                                 artwork.size()));
  }
  return true;
}

bool QueryDeviceInfo(FlMethodCall* call) {
  FlValue* map = fl_value_new_map();
  fl_value_set_string_take(map, "device_model",
                           fl_value_new_string(g_get_host_name()));
  fl_value_set_string_take(map, "device_sys_type",
                           fl_value_new_string("Linux"));

  gint64 version = 0;
  gchar* version_id = g_get_os_info(G_OS_INFO_KEY_VERSION_ID);
  if (version_id != nullptr) {
    version = std::strtoll(version_id, nullptr, 10);
    g_free(version_id);
  }
  fl_value_set_string_take(map, "device_sys_version",
                           fl_value_new_int(version));
  RespondSuccess(call, map);
  return true;
}

bool CreatePlaylist(OnAudioQueryLinuxPlugin* plugin, FlMethodCall* call,
                    FlValue* args) {
  const std::string name = ValueString(args, "playlistName");
  if (name.empty()) {
    RespondSuccess(call, fl_value_new_bool(FALSE));
    return true;
  }
  for (const Playlist& playlist : plugin->playlists) {
    if (ToLower(playlist.name) == ToLower(name)) {
      RespondSuccess(call, fl_value_new_bool(FALSE));
      return true;
    }
  }

  Playlist playlist;
  playlist.id = plugin->next_playlist_id++;
  playlist.name = name;
  playlist.author = ValueString(args, "playlistAuthor");
  playlist.description = ValueString(args, "playlistDesc");
  playlist.date_added = NowSeconds();
  playlist.date_modified = playlist.date_added;
  plugin->playlists.push_back(std::move(playlist));
  SavePlaylists(plugin);
  RespondSuccess(call, fl_value_new_bool(TRUE));
  return true;
}

bool RemovePlaylist(OnAudioQueryLinuxPlugin* plugin, FlMethodCall* call,
                    FlValue* args) {
  const int64_t id = ValueInt(args, "playlistId", -1);
  for (auto it = plugin->playlists.begin(); it != plugin->playlists.end();
       ++it) {
    if (it->id == id) {
      plugin->playlists.erase(it);
      SavePlaylists(plugin);
      RespondSuccess(call, fl_value_new_bool(TRUE));
      return true;
    }
  }
  RespondSuccess(call, fl_value_new_bool(FALSE));
  return true;
}

bool RenamePlaylist(OnAudioQueryLinuxPlugin* plugin, FlMethodCall* call,
                    FlValue* args) {
  Playlist* playlist =
      FindPlaylist(plugin, ValueInt(args, "playlistId", -1));
  const std::string name = ValueString(args, "newPlName");
  if (playlist == nullptr || name.empty()) {
    RespondSuccess(call, fl_value_new_bool(FALSE));
    return true;
  }
  playlist->name = name;
  playlist->date_modified = NowSeconds();
  SavePlaylists(plugin);
  RespondSuccess(call, fl_value_new_bool(TRUE));
  return true;
}

bool AddToPlaylist(OnAudioQueryLinuxPlugin* plugin, FlMethodCall* call,
                   FlValue* args) {
  const std::vector<SongEntry> library = EnsureLibrary(plugin);
  const int64_t playlist_id = ValueInt(args, "playlistId", -1);
  const int64_t audio_id = ValueInt(args, "audioId", -1);

  const bool exists = std::any_of(
      library.begin(), library.end(),
      [audio_id](const SongEntry& song) { return song.id == audio_id; });
  Playlist* playlist = FindPlaylist(plugin, playlist_id);
  if (!exists || playlist == nullptr) {
    RespondSuccess(call, fl_value_new_bool(FALSE));
    return true;
  }

  const auto it = std::find(playlist->audio_ids.begin(),
                            playlist->audio_ids.end(), audio_id);
  if (it == playlist->audio_ids.end()) {
    playlist->audio_ids.push_back(static_cast<int32_t>(audio_id));
    playlist->date_modified = NowSeconds();
    SavePlaylists(plugin);
  }
  RespondSuccess(call, fl_value_new_bool(TRUE));
  return true;
}

bool RemoveFromPlaylist(OnAudioQueryLinuxPlugin* plugin, FlMethodCall* call,
                        FlValue* args) {
  Playlist* playlist =
      FindPlaylist(plugin, ValueInt(args, "playlistId", -1));
  const int64_t audio_id = ValueInt(args, "audioId", -1);
  if (playlist == nullptr) {
    RespondSuccess(call, fl_value_new_bool(FALSE));
    return true;
  }
  const auto it = std::find(playlist->audio_ids.begin(),
                            playlist->audio_ids.end(), audio_id);
  if (it == playlist->audio_ids.end()) {
    RespondSuccess(call, fl_value_new_bool(FALSE));
    return true;
  }
  playlist->audio_ids.erase(it);
  playlist->date_modified = NowSeconds();
  SavePlaylists(plugin);
  RespondSuccess(call, fl_value_new_bool(TRUE));
  return true;
}

bool MoveItemTo(OnAudioQueryLinuxPlugin* plugin, FlMethodCall* call,
                FlValue* args) {
  Playlist* playlist =
      FindPlaylist(plugin, ValueInt(args, "playlistId", -1));
  const int64_t from = ValueInt(args, "from", -1);
  const int64_t to = ValueInt(args, "to", -1);
  if (playlist == nullptr) {
    RespondSuccess(call, fl_value_new_bool(FALSE));
    return true;
  }
  const int64_t length = static_cast<int64_t>(playlist->audio_ids.size());
  if (from < 0 || to < 0 || from >= length || to >= length) {
    RespondSuccess(call, fl_value_new_bool(FALSE));
    return true;
  }
  const int32_t value = playlist->audio_ids[static_cast<size_t>(from)];
  playlist->audio_ids.erase(playlist->audio_ids.begin() + from);
  playlist->audio_ids.insert(playlist->audio_ids.begin() + to, value);
  playlist->date_modified = NowSeconds();
  SavePlaylists(plugin);
  RespondSuccess(call, fl_value_new_bool(TRUE));
  return true;
}

void MethodCallHandler(FlMethodChannel* channel, FlMethodCall* method_call,
                       gpointer user_data) {
  (void)channel;
  auto* plugin = static_cast<OnAudioQueryLinuxPlugin*>(user_data);
  const std::string method(fl_method_call_get_name(method_call));
  FlValue* args = fl_method_call_get_args(method_call);

  if (method == "querySongs") {
    QuerySongs(plugin, method_call, args);
  } else if (method == "queryFromFolder") {
    QueryFromFolder(plugin, method_call, args);
  } else if (method == "queryAlbums") {
    QueryAlbums(plugin, method_call, args);
  } else if (method == "queryArtists") {
    QueryArtists(plugin, method_call, args);
  } else if (method == "queryGenres") {
    QueryGenres(plugin, method_call, args);
  } else if (method == "queryPlaylists") {
    QueryPlaylists(plugin, method_call, args);
  } else if (method == "queryAudiosFrom") {
    QueryAudiosFrom(plugin, method_call, args);
  } else if (method == "queryWithFilters") {
    QueryWithFilters(plugin, method_call, args);
  } else if (method == "queryArtwork") {
    QueryArtwork(plugin, method_call, args);
  } else if (method == "queryDeviceInfo") {
    QueryDeviceInfo(method_call);
  } else if (method == "queryAllPath") {
    FlValue* paths = fl_value_new_list();
    for (const std::string& root : MusicRoots()) {
      fl_value_append_take(paths, fl_value_new_string(root.c_str()));
    }
    RespondSuccess(method_call, paths);
  } else if (method == "permissionsStatus" ||
             method == "permissionsRequest" ||
             method == "setLogConfig") {
    RespondSuccess(method_call, fl_value_new_bool(TRUE));
  } else if (method == "scan") {
    plugin->loaded = false;
    RespondSuccess(method_call, fl_value_new_bool(TRUE));
  } else if (method == "createPlaylist") {
    CreatePlaylist(plugin, method_call, args);
  } else if (method == "removePlaylist") {
    RemovePlaylist(plugin, method_call, args);
  } else if (method == "renamePlaylist") {
    RenamePlaylist(plugin, method_call, args);
  } else if (method == "addToPlaylist") {
    AddToPlaylist(plugin, method_call, args);
  } else if (method == "removeFromPlaylist") {
    RemoveFromPlaylist(plugin, method_call, args);
  } else if (method == "moveItemTo") {
    MoveItemTo(plugin, method_call, args);
  } else {
    fl_method_call_respond_not_implemented(method_call, nullptr);
  }
}

void DestroyPlugin(gpointer data) {
  auto* plugin = static_cast<OnAudioQueryLinuxPlugin*>(data);
  SavePlaylists(plugin);
  delete plugin;
}

}  // namespace

void on_audio_query_linux_plugin_register_with_registrar(
    FlPluginRegistrar* registrar) {
  auto* plugin = new OnAudioQueryLinuxPlugin();
  LoadPlaylists(plugin);

  g_autoptr(FlStandardMethodCodec) codec = fl_standard_method_codec_new();
  FlMethodChannel* channel = fl_method_channel_new(
      fl_plugin_registrar_get_messenger(registrar),
      "com.lucasjosino.on_audio_query", FL_METHOD_CODEC(codec));
  fl_method_channel_set_method_call_handler(channel, MethodCallHandler, plugin,
                                            DestroyPlugin);
  g_object_unref(channel);
}
