#include "library_scanner.h"

#include <shlobj.h>
#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <unordered_set>

namespace on_audio_query_windows {

namespace {

const std::unordered_set<std::wstring>& AudioExtensions() {
  static const std::unordered_set<std::wstring> kExtensions = {
      L".mp3",  L".m4a",  L".m4b",  L".m4p",  L".aac",  L".flac", L".wav",
      L".ogg",  L".oga",  L".opus", L".wma",  L".aiff", L".aif",  L".alac",
      L".ape",  L".wv",   L".mka",  L".amr",  L".ac3",  L".dts",  L".tta",
      L".dsf",  L".dff",  L".mpc",  L".spx",  L".3gp",
  };
  return kExtensions;
}

std::wstring ToLower(std::wstring value) {
  std::transform(
      value.begin(), value.end(), value.begin(),
      [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
  return value;
}

long long FileTimeToUnix(const FILETIME& file_time) {
  static const unsigned long long kEpochDifference = 116444736000000000ULL;
  ULARGE_INTEGER ticks;
  ticks.LowPart = file_time.dwLowDateTime;
  ticks.HighPart = file_time.dwHighDateTime;
  if (ticks.QuadPart <= kEpochDifference) {
    return 0;
  }
  return static_cast<long long>((ticks.QuadPart - kEpochDifference) / 10000000ULL);
}

bool ShouldSkipDirectory(const std::wstring& name) {
  static const std::unordered_set<std::wstring> kSkipped = {
      L"$recycle.bin",         L"system volume information",
      L"$winreagent",          L"windows",
      L"windows.old",          L"program files",
      L"program files (x86)",  L"programdata",
  };
  return kSkipped.count(ToLower(name)) > 0;
}

}  // namespace

std::wstring Utf8ToWide(const std::string& value) {
  if (value.empty()) {
    return std::wstring();
  }
  const int size = MultiByteToWideChar(CP_UTF8, 0, value.c_str(),
                                       static_cast<int>(value.size()), nullptr, 0);
  if (size <= 0) {
    return std::wstring();
  }
  std::wstring wide(static_cast<size_t>(size), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()),
                      wide.data(), size);
  return wide;
}

std::string WideToUtf8(const std::wstring& value) {
  if (value.empty()) {
    return std::string();
  }
  const int size =
      WideCharToMultiByte(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()),
                          nullptr, 0, nullptr, nullptr);
  if (size <= 0) {
    return std::string();
  }
  std::string utf8(static_cast<size_t>(size), '\0');
  WideCharToMultiByte(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()),
                      utf8.data(), size, nullptr, nullptr);
  return utf8;
}

bool IsAudioExtension(const std::wstring& extension) {
  std::wstring normalized = ToLower(extension);
  if (normalized.empty()) {
    return false;
  }
  if (normalized.front() != L'.') {
    normalized.insert(normalized.begin(), L'.');
  }
  return AudioExtensions().count(normalized) > 0;
}

bool ScanFolderRecursive(const std::wstring& folder,
                         std::vector<ScannedFile>& out) {
  WIN32_FIND_DATAW find_data{};
  const std::wstring pattern = folder + L"\\*";
  HANDLE handle = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &find_data,
                                   FindExSearchNameMatch, nullptr,
                                   FIND_FIRST_EX_LARGE_FETCH);
  if (handle == INVALID_HANDLE_VALUE) {
    return false;
  }

  do {
    const std::wstring name = find_data.cFileName;
    if (name == L"." || name == L"..") {
      continue;
    }

    const DWORD attributes = find_data.dwFileAttributes;
    // Never follow links/junctions to avoid scanning cycles and unexpected
    // locations.
    if (attributes & FILE_ATTRIBUTE_REPARSE_POINT) {
      continue;
    }

    const std::wstring full_path = folder + L"\\" + name;
    if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
      if (attributes & FILE_ATTRIBUTE_HIDDEN) {
        continue;
      }
      if (ShouldSkipDirectory(name)) {
        continue;
      }
      ScanFolderRecursive(full_path, out);
      continue;
    }

    if (attributes & FILE_ATTRIBUTE_HIDDEN) {
      continue;
    }

    const std::wstring::size_type dot = name.find_last_of(L'.');
    const std::wstring extension =
        dot == std::wstring::npos ? L"" : name.substr(dot);
    if (!IsAudioExtension(extension)) {
      continue;
    }

    ScannedFile file;
    file.path = full_path;
    file.file_name = name;
    file.display_name_wo_ext =
        dot == std::wstring::npos ? name : name.substr(0, dot);
    file.extension = dot == std::wstring::npos ? L"" : name.substr(dot + 1);

    ULARGE_INTEGER size;
    size.LowPart = find_data.nFileSizeLow;
    size.HighPart = find_data.nFileSizeHigh;
    file.size = static_cast<long long>(size.QuadPart);
    file.date_modified_seconds = FileTimeToUnix(find_data.ftLastWriteTime);
    file.date_added_seconds = FileTimeToUnix(find_data.ftCreationTime);

    out.push_back(std::move(file));
  } while (FindNextFileW(handle, &find_data) != 0);

  FindClose(handle);
  return true;
}

std::vector<std::wstring> MusicLibraryRoots() {
  std::vector<std::wstring> roots;
  std::unordered_set<std::wstring> seen;

  // SHGetKnownFolderPath is a shell API and may need COM on the calling
  // thread. Match the same ownership rules used by the metadata reader.
  const HRESULT com_hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  const bool owns_com = com_hr == S_OK || com_hr == S_FALSE;

  auto add_root = [&roots, &seen](PWSTR raw_path) {
    if (raw_path == nullptr) {
      return;
    }
    std::wstring root(raw_path);
    CoTaskMemFree(raw_path);

    if (root.empty()) {
      return;
    }
    const DWORD attributes = GetFileAttributesW(root.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES ||
        !(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
      return;
    }
    while (root.size() > 3 && (root.back() == L'\\' || root.back() == L'/')) {
      root.pop_back();
    }
    if (seen.insert(ToLower(root)).second) {
      roots.push_back(root);
    }
  };

  PWSTR path = nullptr;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Music, KF_FLAG_DEFAULT, nullptr,
                                     &path))) {
    add_root(path);
  }

  path = nullptr;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_PublicMusic, KF_FLAG_DEFAULT,
                                     nullptr, &path))) {
    add_root(path);
  }

  if (owns_com) {
    CoUninitialize();
  }
  return roots;
}

std::vector<ScannedFile> ScanFolders(const std::vector<std::wstring>& roots) {
  std::vector<ScannedFile> files;
  for (const auto& root : roots) {
    ScanFolderRecursive(root, files);
  }
  std::sort(files.begin(), files.end(),
            [](const ScannedFile& a, const ScannedFile& b) {
              return ToLower(a.path) < ToLower(b.path);
            });
  return files;
}

}  // namespace on_audio_query_windows
