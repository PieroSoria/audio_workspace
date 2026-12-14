#include "waveform_extractor.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// The bundled decoders are third party code: silence their warnings so that
// the plugin can be built with /W4 /WX (MSVC) or -Wall (GCC/Clang).
#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wconversion"
#endif

#define MA_NO_DEVICE_IO
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

namespace just_waveform {
namespace {

constexpr uint32_t kHeaderLength = 20;
constexpr uint32_t kWaveformVersion = 1;
constexpr uint32_t kWaveformFlags16Bit = 0;

#if defined(_WIN32)
std::wstring ToWide(const std::string& utf8) {
  if (utf8.empty()) {
    return std::wstring();
  }
  const int length = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(),
                                         static_cast<int>(utf8.size()), nullptr,
                                         0);
  if (length <= 0) {
    return std::wstring();
  }
  std::wstring wide(static_cast<size_t>(length), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()),
                      wide.data(), length);
  return wide;
}

FILE* OpenForWriting(const std::string& path) {
  const std::wstring wide = ToWide(path);
  if (wide.empty()) {
    return nullptr;
  }
  FILE* file = nullptr;
  return _wfopen_s(&file, wide.c_str(), L"wb") == 0 ? file : nullptr;
}
#else
FILE* OpenForWriting(const std::string& path) {
  return std::fopen(path.c_str(), "wb");
}
#endif

bool WriteU32(FILE* file, uint32_t value) {
  const uint8_t bytes[4] = {
      static_cast<uint8_t>(value & 0xFF),
      static_cast<uint8_t>((value >> 8) & 0xFF),
      static_cast<uint8_t>((value >> 16) & 0xFF),
      static_cast<uint8_t>((value >> 24) & 0xFF),
  };
  return std::fwrite(bytes, sizeof(bytes), 1, file) == 1;
}

bool WriteHeader(FILE* file, uint32_t sample_rate, uint32_t samples_per_pixel,
                 uint32_t length) {
  return WriteU32(file, kWaveformVersion) &&
         WriteU32(file, kWaveformFlags16Bit) && WriteU32(file, sample_rate) &&
         WriteU32(file, samples_per_pixel) && WriteU32(file, length);
}

bool WritePairs(FILE* file, const std::vector<int16_t>& pairs) {
  if (pairs.empty()) {
    return true;
  }
  return std::fwrite(pairs.data(), sizeof(int16_t), pairs.size(), file) ==
         pairs.size();
}

std::string ResultMessage(ma_result result, const std::string& path) {
  return "miniaudio error " + std::to_string(static_cast<int>(result)) +
         " while decoding " + path;
}

}  // namespace

int ResolveSamplesPerPixel(int sample_rate, int samples_per_pixel,
                           int pixels_per_second) {
  if (samples_per_pixel > 0) {
    return samples_per_pixel;
  }
  if (pixels_per_second <= 0) {
    return 1;
  }
  const int resolved = sample_rate / pixels_per_second;
  return resolved < 1 ? 1 : resolved;
}

std::string ExtractWaveform(const std::string& audio_path,
                            const std::string& wave_path, int samples_per_pixel,
                            int pixels_per_second,
                            const std::function<void(int)>& on_progress) {
  ma_decoder_config config = ma_decoder_config_init(ma_format_s16, 1, 0);
  ma_decoder decoder;
  ma_result result;
#if defined(_WIN32)
  const std::wstring wide_path = ToWide(audio_path);
  result = wide_path.empty()
               ? MA_INVALID_ARGS
               : ma_decoder_init_file_w(wide_path.c_str(), &config, &decoder);
#else
  result = ma_decoder_init_file(audio_path.c_str(), &config, &decoder);
#endif
  if (result != MA_SUCCESS) {
    return ResultMessage(result, audio_path);
  }

  ma_format format = ma_format_s16;
  ma_uint32 channels = 1;
  ma_uint32 sample_rate = 44100;
  ma_decoder_get_data_format(&decoder, &format, &channels, &sample_rate,
                             nullptr, 0);

  ma_uint64 total_frames = 0;
  ma_decoder_get_length_in_pcm_frames(&decoder, &total_frames);

  const int samples_per_pixel_value =
      ResolveSamplesPerPixel(static_cast<int>(sample_rate), samples_per_pixel,
                             pixels_per_second);
  if (samples_per_pixel_value < 1) {
    ma_decoder_uninit(&decoder);
    return "Invalid samples per pixel";
  }

  FILE* output = OpenForWriting(wave_path);
  if (output == nullptr) {
    ma_decoder_uninit(&decoder);
    return "Unable to open " + wave_path + " for writing";
  }

  if (!WriteHeader(output, sample_rate,
                   static_cast<uint32_t>(samples_per_pixel_value), 0)) {
    std::fclose(output);
    ma_decoder_uninit(&decoder);
    return "Unable to write the waveform header";
  }

  constexpr ma_uint64 kFramesPerRead = 32768;
  std::vector<int16_t> frames(kFramesPerRead);
  std::vector<int16_t> pairs;
  pairs.reserve(4096);

  int16_t min_sample = INT16_MAX;
  int16_t max_sample = INT16_MIN;
  int pixel_samples = 0;
  uint64_t pixel_count = 0;
  int last_progress = -1;
  bool write_ok = true;

  for (;;) {
    ma_uint64 frames_read = 0;
    result = ma_decoder_read_pcm_frames(&decoder, frames.data(), kFramesPerRead,
                                        &frames_read);
    if (result != MA_SUCCESS && result != MA_AT_END) {
      write_ok = false;
      break;
    }
    if (frames_read == 0) {
      break;
    }

    for (ma_uint64 i = 0; i < frames_read; i++) {
      const int16_t sample = frames[i];
      min_sample = std::min(min_sample, sample);
      max_sample = std::max(max_sample, sample);
      pixel_samples++;
      if (pixel_samples < samples_per_pixel_value) {
        continue;
      }
      pairs.push_back(min_sample);
      pairs.push_back(max_sample);
      pixel_count++;
      min_sample = INT16_MAX;
      max_sample = INT16_MIN;
      pixel_samples = 0;
      if (pairs.size() >= 4096) {
        if (!WritePairs(output, pairs)) {
          write_ok = false;
          break;
        }
        pairs.clear();
      }
    }
    if (!write_ok) {
      break;
    }

    if (!WritePairs(output, pairs)) {
      write_ok = false;
      break;
    }
    pairs.clear();

    if (on_progress != nullptr && total_frames > 0) {
      ma_uint64 cursor = 0;
      ma_decoder_get_cursor_in_pcm_frames(&decoder, &cursor);
      const int progress =
          static_cast<int>(std::min<uint64_t>(99, (cursor * 99) / total_frames));
      if (progress != last_progress) {
        last_progress = progress;
        on_progress(progress);
      }
    }
  }

  ma_decoder_uninit(&decoder);

  if (write_ok) {
    if (std::fseek(output, 0, SEEK_SET) != 0 ||
        !WriteHeader(output, sample_rate,
                     static_cast<uint32_t>(samples_per_pixel_value),
                     static_cast<uint32_t>(pixel_count))) {
      write_ok = false;
    }
  }

  if (std::fclose(output) != 0) {
    write_ok = false;
  }
  if (!write_ok) {
    return "Unable to write the waveform data";
  }
  return std::string();
}

}  // namespace just_waveform
