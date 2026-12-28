// The audio return without any device: queue behaviour and sample formats.
#include "check.h"
#include "return_queue.h"
#include "sample_format.h"

#include <atomic>
#include <cmath>
#include <thread>
#include <vector>

using namespace taureon::herschel;

namespace {

std::vector<float> Ramp(std::uint32_t frames, std::uint32_t& counter) {
    std::vector<float> data;
    for(std::uint32_t i = 0; i < frames; ++i, ++counter) {
        data.push_back(static_cast<float>(counter % 1000) + 1.0f);
        data.push_back(-data.back());
    }
    return data;
}

void TestSteadyFlow() {
    // 480-frame deliveries against 128-frame blocks, both at 48 kHz.
    const std::uint32_t target = ReturnQueue::TargetFill(48000.0, 128);
    CHECK(target == 2 * 480 + 128);
    ReturnQueue queue;
    queue.Restart(target);
    std::uint32_t written = 0;
    std::vector<float> left(128), right(128);
    std::uint32_t pending = 0;
    float last = 0.0f;
    std::uint32_t continuous = 0;
    for(int block = 0; block < 5000; ++block) {
        pending += 128;
        if(pending >= 480) {
            pending -= 480;
            queue.Push(Ramp(480, written).data(), 480);
        }
        queue.Read(left.data(), right.data(), 128);
        for(int i = 0; i < 128; ++i) {
            CHECK(left[i] == -right[i]);
            const float next = last >= 1000.0f ? 1.0f : last + 1.0f;
            continuous = left[i] == next ? continuous + 1 : 0;
            last = left[i];
        }
    }
    CHECK(continuous > 4900 * 128); // no gap, no repeat after the start
    CHECK(queue.counters().underruns == 0 && queue.counters().skips == 0
          && queue.counters().dropped == 0);
    CHECK(queue.TakePeak() == 1000.0f && queue.TakePeak() == 0.0f);
}

void TestGapsAndOverflow() {
    ReturnQueue queue;
    queue.Restart(256);
    std::uint32_t written = 0;
    std::vector<float> left(100), right(100);
    CHECK(!queue.Read(left.data(), right.data(), 100) && left[50] == 0.0f);
    queue.Push(Ramp(255, written).data(), 255);
    CHECK(!queue.Read(left.data(), right.data(), 100)); // still waiting for the target
    queue.Push(Ramp(1, written).data(), 1);
    CHECK(queue.Read(left.data(), right.data(), 100));
    CHECK(queue.Read(left.data(), right.data(), 100));
    CHECK(queue.Read(left.data(), right.data(), 100)); // 56 left: plays out, then silence
    CHECK(queue.counters().underruns == 1 && left[99] == 0.0f);
    CHECK(!queue.Read(left.data(), right.data(), 100) && queue.counters().underruns == 1);

    queue.Push(Ramp(300, written).data(), 300);
    CHECK(queue.Read(left.data(), right.data(), 100));
    queue.Push(Ramp(1000, written).data(), 1000);
    CHECK(queue.Read(left.data(), right.data(), 100) && queue.counters().skips == 1);

    std::vector<float> lots(2 * (std::size_t{ReturnQueue::kCapacity} + 10), 0.5f);
    queue.Push(lots.data(), ReturnQueue::kCapacity + 10);
    CHECK(queue.counters().dropped > 0);
    queue.Restart(256);
    CHECK(!queue.Read(left.data(), right.data(), 100)); // the old frames are gone

    // A block larger than the target still works.
    std::vector<float> big_left(4096), big_right(4096);
    queue.Restart(64);
    queue.Read(left.data(), right.data(), 1);
    queue.Push(lots.data(), 5000);
    CHECK(queue.Read(big_left.data(), big_right.data(), 4096));
    CHECK(ReturnQueue::TargetFill(1234567.8, 8192) <= ReturnQueue::kCapacity / 4);
}

void TestTwoThreads() {
    ReturnQueue queue;
    queue.Restart(1000);
    std::atomic<bool> run{true};
    std::thread producer([&] {
        std::uint32_t counter = 0;
        while(run)
            queue.Push(Ramp(97, counter).data(), 97);
    });
    std::vector<float> left(256), right(256);
    for(int i = 0; i < 20000; ++i) {
        queue.Read(left.data(), right.data(), 256);
        for(int k = 0; k < 256; ++k)
            CHECK(left[k] == -right[k]); // never a torn frame
    }
    run = false;
    producer.join();
}

void TestFormats() {
    const std::uint8_t int16[] = {0x00, 0x40, 0x00, 0xC0, 0xFF, 0x7F};
    float out[4] = {};
    PickStereo(int16, 1, 3, 0, SampleFormat::kInt16, out);
    CHECK(out[0] == 0.5f && out[1] == -0.5f);
    PickStereo(int16, 1, 3, 2, SampleFormat::kInt16, out); // last channel has no partner
    CHECK(out[0] == out[1] && out[0] > 0.999f);
    const std::uint8_t int24[] = {0x00, 0x00, 0x40, 0x00, 0x00, 0xC0};
    PickStereo(int24, 1, 2, 0, SampleFormat::kInt24, out);
    CHECK(out[0] == 0.5f && out[1] == -0.5f);
    const std::int32_t int32[] = {1 << 30, -(1 << 30)};
    PickStereo(reinterpret_cast<const std::uint8_t*>(int32), 1, 2, 0, SampleFormat::kInt32, out);
    CHECK(out[0] == 0.5f && out[1] == -0.5f);
    const float floats[] = {0.25f, -0.75f, 1.0f, 2.0f};
    PickStereo(reinterpret_cast<const std::uint8_t*>(floats), 2, 2, 0, SampleFormat::kFloat32, out);
    CHECK(out[0] == 0.25f && out[1] == -0.75f && out[2] == 1.0f && out[3] == 2.0f);
}

} // namespace

int main() {
    TestSteadyFlow();
    TestGapsAndOverflow();
    TestTwoThreads();
    TestFormats();
    std::printf("herschel audio: all tests passed\n");
}
