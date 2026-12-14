#ifndef JUST_WAVEFORM_WAVEFORM_EXTRACTOR_H_
#define JUST_WAVEFORM_WAVEFORM_EXTRACTOR_H_

#include <functional>
#include <string>

namespace just_waveform {

/// Resolves the effective number of samples aggregated into each pixel.
int ResolveSamplesPerPixel(int sample_rate, int samples_per_pixel,
                           int pixels_per_second);

/// Decodes `audio_path` and writes an audiowaveform-compatible file to
/// `wave_path`. `on_progress` receives values between 0 and 99; the final 100
/// is reported by the platform plugin once the file is complete.
///
/// The returned string is empty on success and contains a human readable
/// description of the failure otherwise.
std::string ExtractWaveform(const std::string& audio_path,
                            const std::string& wave_path, int samples_per_pixel,
                            int pixels_per_second,
                            const std::function<void(int)>& on_progress);

}  // namespace just_waveform

#endif  // JUST_WAVEFORM_WAVEFORM_EXTRACTOR_H_
