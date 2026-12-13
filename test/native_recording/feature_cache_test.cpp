#include "voice/voice_feature_cache.h"
#include "voice/voice_window.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <random>
#include <vector>

using namespace VoiceFeatures;
void equal(const float *left, const float *right) {
  assert(std::memcmp(left, right, FEATURE_COUNT * sizeof(float)) == 0);
}
int main() {
  std::mt19937 random(0x1234);
  std::vector<int16_t> stream(SAMPLE_COUNT + FRAME_STEP * 400);
  for (size_t i = 0; i < stream.size(); ++i) stream[i] = static_cast<int16_t>(random());
  Extractor reference;
  WindowFeatureCache cache;
  std::array<float, FEATURE_COUNT> expected{}, actual{};
  assert(reference.extract(stream.data(), SAMPLE_COUNT, 0, expected.data(), expected.size()));
  assert(cache.extract(stream.data(), SAMPLE_COUNT, 0, actual.data(), actual.size()));
  equal(expected.data(), actual.data()); assert(cache.computedFrames() == FRAME_COUNT);

  // Hop-aligned overlapping snapshots reuse exactly the original rows.
  for (size_t hop = 1; hop <= 30; ++hop) {
    const size_t offset = hop * FRAME_STEP;
    assert(reference.extract(stream.data() + offset, SAMPLE_COUNT, 0, expected.data(), expected.size()));
    assert(cache.extract(stream.data() + offset, SAMPLE_COUNT, offset, actual.data(), actual.size()));
    equal(expected.data(), actual.data()); assert(cache.computedFrames() == 1);
  }
  assert(cache.extract(stream.data() + 30 * FRAME_STEP, SAMPLE_COUNT, 30 * FRAME_STEP, actual.data(), actual.size()));
  assert(cache.computedFrames() == 0); equal(expected.data(), actual.data());
  cache.reset();
  for (size_t hop = 0; hop <= 200; hop += 10) {
    const size_t offset = hop * FRAME_STEP;
    assert(reference.extract(stream.data() + offset, SAMPLE_COUNT, 0, expected.data(), expected.size()));
    assert(cache.extract(stream.data() + offset, SAMPLE_COUNT, offset, actual.data(), actual.size()));
    equal(expected.data(), actual.data()); assert(cache.computedFrames() == (hop == 0 ? FRAME_COUNT : 10));
  }
  // An overloaded worker jumping beyond the overlap cannot claim cache savings.
  size_t offset = 300 * FRAME_STEP;
  assert(cache.extract(stream.data() + offset, SAMPLE_COUNT, offset, actual.data(), actual.size()));
  assert(cache.computedFrames() == FRAME_COUNT);
  assert(reference.extract(stream.data() + offset, SAMPLE_COUNT, 0, expected.data(), expected.size())); equal(expected.data(), actual.data());
  assert(!cache.extract(stream.data(), SAMPLE_COUNT, 1, actual.data(), actual.size()));
  assert(!cache.extract(nullptr, SAMPLE_COUNT, 0, actual.data(), actual.size()));
  assert(!cache.extract(stream.data(), SAMPLE_COUNT - 1, 0, actual.data(), actual.size()));
  assert(!cache.extract(stream.data(), SAMPLE_COUNT, 0, actual.data(), actual.size() - 1));
  cache.reset();
  assert(cache.extract(stream.data(), SAMPLE_COUNT, 0, actual.data(), actual.size()) && cache.computedFrames() == FRAME_COUNT);

  std::array<int16_t, ALIGNED_RING_SAMPLES> storage{};
  std::array<int16_t, SAMPLE_COUNT> snapshot{};
  AlignedPcmWindow window;
  WindowPosition position;
  assert(!window.append(stream.data(), 1) && !window.position(&position));
  window.reset(storage.data()); cache.reset();
  assert(!window.copyLatest(snapshot.data(), snapshot.size()));
  const size_t chunks[] = {1, 7, 240, 256, 3, 511, 17, 320, 91};
  size_t captured = 0, chunk = 0, snapshots = 0;
  uint64_t scheduledEnd = 0;
  while (captured < stream.size()) {
    const size_t count = std::min(chunks[chunk++ % (sizeof(chunks) / sizeof(chunks[0]))], stream.size() - captured);
    assert(window.append(stream.data() + captured, count)); captured += count;
    if (!window.position(&position)) continue;
    assert(position.end <= captured && position.lag < FRAME_STEP && position.start % FRAME_STEP == 0);
    assert(window.copyLatest(snapshot.data(), snapshot.size()));
    for (size_t i = 0; i < snapshot.size(); ++i) assert(snapshot[i] == stream[static_cast<size_t>(position.start) + i]);
    if (scheduledEnd != 0 && position.end - scheduledEnd < 10 * FRAME_STEP) continue;
    assert(reference.extract(snapshot.data(), SAMPLE_COUNT, 0, expected.data(), expected.size()));
    assert(cache.extract(snapshot.data(), SAMPLE_COUNT, position.start, actual.data(), actual.size()));
    equal(expected.data(), actual.data()); scheduledEnd = position.end; ++snapshots;
  }
  assert(snapshots > 20);
  assert(!window.copyLatest(snapshot.data(), snapshot.size() - 1));
  assert(!window.append(nullptr, 1));
  // Recording/error reset drops old ring contents and invalidates cache even when
  // the new stream starts again with windowStart == 0.
  window.reset(storage.data()); cache.reset();
  std::vector<int16_t> silence(SAMPLE_COUNT);
  assert(!window.position(&position));
  assert(window.append(silence.data(), silence.size()));
  assert(window.copyLatest(snapshot.data(), snapshot.size()));
  assert(cache.extract(snapshot.data(), SAMPLE_COUNT, 0, actual.data(), actual.size()));
  assert(cache.computedFrames() == FRAME_COUNT);
  assert(reference.extract(snapshot.data(), SAMPLE_COUNT, 0, expected.data(), expected.size())); equal(expected.data(), actual.data());

  // Host timings compare actual implementations; they are not ESP32 estimates.
  constexpr size_t jobs = 40;
  auto start = std::chrono::steady_clock::now();
  for (size_t j = 0; j < jobs; ++j) assert(reference.extract(stream.data() + j * 10 * FRAME_STEP, SAMPLE_COUNT, 0, expected.data(), expected.size()));
  const auto fullTime = std::chrono::steady_clock::now() - start;
  cache.reset(); size_t computed = 0; start = std::chrono::steady_clock::now();
  for (size_t j = 0; j < jobs; ++j) {
    assert(cache.extract(stream.data() + j * 10 * FRAME_STEP, SAMPLE_COUNT, j * 10 * FRAME_STEP, actual.data(), actual.size()));
    computed += cache.computedFrames();
  }
  const auto cacheTime = std::chrono::steady_clock::now() - start;
  equal(expected.data(), actual.data()); assert(computed == FRAME_COUNT + (jobs - 1) * 10);
  std::cout << "PASS: bit-exact cached/full features, fixed-grid snapshots with irregular capture chunks, wrapping, overload/gaps, recording/error resets, and invalid inputs.\n";
  std::cout << "HOST_ONLY full_us=" << std::chrono::duration_cast<std::chrono::microseconds>(fullTime).count()
            << " cached_us=" << std::chrono::duration_cast<std::chrono::microseconds>(cacheTime).count()
            << " full_frames=" << jobs * FRAME_COUNT << " cached_frames=" << computed
            << " extractor_bytes=" << sizeof(WindowFeatureCache) << " ring_bytes=" << sizeof(storage) << "\n";
}
