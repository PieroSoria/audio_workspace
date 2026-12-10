#pragma once

#include <string>
#include <vector>

namespace on_audio_query_windows {

// A raw audio file found on disk, before metadata enrichment.
struct ScannedFile {
  std::wstring path;
  std::wstring file_name;
  std::wstring display_name_wo_ext;
  std::wstring extension;
  long long size = 0;
  long long date_modified_seconds = 0;  // unix epoch seconds
  long long date_added_seconds = 0;     // unix epoch seconds
};

// Converts a UTF-8 narrow string to a wide string.
std::wstring Utf8ToWide(const std::string& value);

// Converts a wide string to UTF-8.
std::string WideToUtf8(const std::wstring& value);

// Returns true when [extension] (with or without leading dot) is a known
// audio extension.
bool IsAudioExtension(const std::wstring& extension);

// Scans a single folder recursively. Returns true if it could be opened.
bool ScanFolderRecursive(const std::wstring& folder,
                         std::vector<ScannedFile>& out);

// Standard music library roots: the user's Music known folder and the public
// Music folder, with duplicates removed.
std::vector<std::wstring> MusicLibraryRoots();

// Collects audio files from the given root folders (recursively) and returns
// them sorted by full path (case-insensitive).
std::vector<ScannedFile> ScanFolders(const std::vector<std::wstring>& roots);

}  // namespace on_audio_query_windows
