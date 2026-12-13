#include "voice/voice_features.h"
#include <array>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
int main(int argc, char **argv) {
  if (argc < 3) return 1;
  std::array<int16_t, VoiceFeatures::SAMPLE_COUNT> pcm{};
  std::array<float, VoiceFeatures::FEATURE_COUNT> features{};
  std::ifstream input(argv[1], std::ios::binary);
  input.read(reinterpret_cast<char *>(pcm.data()), sizeof(pcm));
  if (input.gcount() != static_cast<std::streamsize>(sizeof(pcm))) return 2;
  const size_t oldest = argc > 3 ? static_cast<size_t>(std::strtoul(argv[3], nullptr, 10)) : 0;
  const unsigned iterations = argc > 4 ? static_cast<unsigned>(std::strtoul(argv[4], nullptr, 10)) : 1;
  if (iterations == 0) return 3;
  VoiceFeatures::Extractor extractor;
  const auto started = std::chrono::steady_clock::now();
  for (unsigned i = 0; i < iterations; ++i) {
    if (!extractor.extract(pcm.data(), pcm.size(), oldest, features.data(), features.size())) return 4;
  }
  const auto elapsed = std::chrono::steady_clock::now() - started;
  std::ofstream output(argv[2], std::ios::binary);
  output.write(reinterpret_cast<const char *>(features.data()), sizeof(features));
  if (!output) return 5;
  std::cout << "{\"fixed\":" << VOICE_FIXED_FFT << ",\"host_total_us\":"
            << std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count()
            << ",\"iterations\":" << iterations << ",\"extractor_bytes\":" << sizeof(extractor) << "}\n";
}
