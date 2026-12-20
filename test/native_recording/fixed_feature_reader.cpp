#include "voice/voice_features.h"
#include <array>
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
  VoiceFeatures::Extractor extractor;
  if (!extractor.extract(pcm.data(), pcm.size(), oldest, features.data(), features.size())) return 4;
  std::ofstream output(argv[2], std::ios::binary);
  output.write(reinterpret_cast<const char *>(features.data()), sizeof(features));
  if (!output) return 5;
  std::cout << "{\"fixed\":" << VoiceFeatures::USES_INTEGER_FFT
            << ",\"extractor_bytes\":" << sizeof(extractor) << "}\n";
}
