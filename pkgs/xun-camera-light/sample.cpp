// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <vector>

#include <linux/dma-buf.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

#include <libcamera/libcamera.h>
#include <libcamera/control_ids.h>
#include <libcamera/formats.h>
#include <libcamera/property_ids.h>

namespace {

using namespace libcamera;

constexpr unsigned int MaxFrames = 18;
constexpr unsigned int WarmupFrames = 3;
constexpr unsigned int SampleWindow = 3;
constexpr double Aperture = 2.2;
constexpr double GrayReflectance = 0.18;
constexpr double IncidentMeterConstant = 250;

double linearGreen(uint8_t channel)
{
    const double value = channel / 255.0;
    return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
}

double meanLuminance(const FrameBuffer &buffer, const StreamConfiguration &config)
{
    const FrameBuffer::Plane &plane = buffer.planes().front();
    const size_t offset = plane.offset;
    const size_t size = config.stride * static_cast<size_t>(config.size.height);
    if (plane.offset == FrameBuffer::Plane::kInvalidOffset || size > plane.length)
        return -1;

    const int fd = plane.fd.get();
    void *mapping = mmap(nullptr, offset + size, PROT_READ, MAP_SHARED, fd, 0);
    if (mapping == MAP_FAILED)
        return -1;

    struct dma_buf_sync sync { DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ };
    const bool synced = ioctl(fd, DMA_BUF_IOCTL_SYNC, &sync) == 0;
    const auto *pixels = static_cast<const uint8_t *>(mapping) + offset;

    double sum = 0;
    unsigned int count = 0;
    for (unsigned int y = config.size.height / 8; y < config.size.height * 7 / 8; y += 8) {
        for (unsigned int x = config.size.width / 8; x < config.size.width * 7 / 8; x += 8) {
            sum += linearGreen(pixels[y * config.stride + x * 4 + 1]);
            ++count;
        }
    }

    if (synced) {
        sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
        ioctl(fd, DMA_BUF_IOCTL_SYNC, &sync);
    }
    munmap(mapping, offset + size);
    return count ? sum / count : -1;
}

class Sampler
{
public:
    Sampler(Camera &camera, const StreamConfiguration &config)
        : camera_(camera), config_(config)
    {
    }

    void completed(Request *request)
    {
        if (request->status() == Request::RequestCancelled)
            return;

        std::lock_guard lock(mutex_);
        if (finished_)
            return;

        bool stable = false;
        if (++frames_ > WarmupFrames) {
            const auto exposure = request->metadata().get(controls::ExposureTime);
            const auto gain = request->metadata().get(controls::AnalogueGain);
            const FrameBuffer *buffer = request->findBuffer(config_.stream());
            if (exposure && gain && *exposure > 0 && *gain > 0 && buffer &&
                buffer->metadata().status == FrameMetadata::FrameSuccess) {
                const double luminance = meanLuminance(*buffer, config_);
                // The simple IPA reports GC05A2 gain in hundredths of unity.
                const double exposureSeconds = *exposure / 1000000.0;
                if (luminance >= 0) {
                    const double lux = IncidentMeterConstant * Aperture * Aperture * luminance /
                                       (GrayReflectance * exposureSeconds * *gain);
                    readings_[readingCount_++ % readings_.size()] = std::clamp(lux, 0.0, 100000.0);
                    // Give auto-exposure time to recover from a nearly black or saturated frame.
                    if (readingCount_ >= readings_.size() && luminance > 0.005 && luminance < 0.75) {
                        const auto [low, high] = std::minmax_element(readings_.begin(), readings_.end());
                        stable = *high - *low <= std::max(0.01, *high * 0.15);
                    }
                }
            }
        }

        if (!stable && frames_ < MaxFrames) {
            request->reuse(Request::ReuseBuffers);
            if (camera_.queueRequest(request) == 0)
                return;
        }

        finished_ = true;
        ready_.notify_one();
    }

    double wait()
    {
        std::unique_lock lock(mutex_);
        ready_.wait_for(lock, std::chrono::seconds(3), [&] { return finished_; });
        finished_ = true;
        if (!readingCount_)
            return -1;
        const unsigned int count = std::min(readingCount_, SampleWindow);
        auto end = readings_.begin() + count;
        auto median = readings_.begin() + count / 2;
        std::nth_element(readings_.begin(), median, end);
        return *median;
    }

private:
    Camera &camera_;
    const StreamConfiguration &config_;
    std::mutex mutex_;
    std::condition_variable ready_;
    std::array<double, SampleWindow> readings_ {};
    unsigned int readingCount_ = 0;
    unsigned int frames_ = 0;
    bool finished_ = false;
};

double takeSample(Camera &camera)
{
    auto config = camera.generateConfiguration({ StreamRole::Viewfinder });
    if (!config)
        return -1;

    auto &stream = config->at(0);
    stream.pixelFormat = formats::ABGR8888;
    stream.size = { 320, 240 };
    if (config->validate() == CameraConfiguration::Invalid || stream.pixelFormat != formats::ABGR8888)
        return -1;
    if (camera.configure(config.get()) < 0)
        return -1;

    FrameBufferAllocator buffers(camera.shared_from_this());
    if (buffers.allocate(stream.stream()) < 0)
        return -1;

    std::vector<std::unique_ptr<Request>> requests;
    for (const auto &buffer : buffers.buffers(stream.stream())) {
        auto request = camera.createRequest();
        if (!request || request->addBuffer(stream.stream(), buffer.get()) < 0)
            return -1;
        requests.push_back(std::move(request));
    }

    Sampler sampler(camera, stream);
    camera.requestCompleted.connect(&sampler, &Sampler::completed);
    double result = -1;
    if (camera.start() == 0) {
        const bool queued = std::all_of(requests.begin(), requests.end(), [&](const auto &request) {
            return camera.queueRequest(request.get()) == 0;
        });
        if (queued)
            result = sampler.wait();
        camera.stop();
    }
    camera.requestCompleted.disconnect(&sampler);
    return result;
}

} // namespace

int main()
{
    // For these short captures, CPU debayering costs less than initializing EGL.
    setenv("LIBCAMERA_SOFTISP_MODE", "cpu", 1);

    libcamera::CameraManager manager;
    if (manager.start() < 0)
        return 1;

    for (const auto &camera : manager.cameras()) {
        const auto location = camera->properties().get(libcamera::properties::Location);
        if (location != libcamera::properties::CameraLocationFront ||
            camera->properties().get(libcamera::properties::Model) != "gc05a2")
            continue;
        if (camera->acquire() < 0)
            return 1;
        const double sample = takeSample(*camera);
        camera->release();
        if (sample < 0)
            return 1;
        std::printf("%.2f\n", sample);
        return 0;
    }

    return 1;
}
