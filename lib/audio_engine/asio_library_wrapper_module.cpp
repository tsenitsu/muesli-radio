module;
// windows.h's min and max macros would break std::min and std::max
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <iasiodrv.h>
export module asio_library_wrapper;

import std;
import audio_buffer;
import audio_device;
import audio_driver;
import audio_format;
import audio_stream_params;
import audio_library_wrapper;
import logger;

namespace audio_engine::audio_library_wrapper {

// Releasing the COM object of a driver unloads the driver, which is all ASIOExit() does
struct AsioDriverRelease final {
    auto operator()(IASIO* const driver) const -> void {
        driver->Release();
    }
};

using AsioDriver = std::unique_ptr<IASIO, AsioDriverRelease>;

// Hosts ASIO drivers through IASIO, the COM interface of the ASIO SDK: every other driver comes from miniaudio.
// The thread that makes the wrapper must also use and release it: the wrapper initializes COM there, and the drivers it
// loads belong to that thread's apartment
export class AsioLibraryWrapper final : public AudioLibraryWrapper {
public:
    AsioLibraryWrapper(const LogCallback& logCallback, audio_driver::AudioDriver audioDriver, BackendEvents& backendEvents);
    ~AsioLibraryWrapper() override;

    AsioLibraryWrapper(const AsioLibraryWrapper&) = delete;
    auto operator=(const AsioLibraryWrapper&) -> AsioLibraryWrapper& = delete;

    [[nodiscard]] auto probeDevices() -> std::expected<std::vector<std::unique_ptr<const audio_device::AudioDevice>>, std::string> override;
    [[nodiscard]] auto audioDriver() const -> std::expected<audio_driver::AudioDriver, std::string> override;
    [[nodiscard]] auto openStream(const audio_stream_params::AudioStreamParams& audioStreamParams, const AudioCallback& audioCallback) -> bool override;
                  auto closeStream() -> void override;
    [[nodiscard]] auto startStream() -> bool override;
    [[nodiscard]] auto stopStream() -> bool override;
    [[nodiscard]] auto isStreamOpen() const -> bool override;
    [[nodiscard]] auto isStreamRunning() const -> bool override;

private:
    // The ASIO callbacks carry no user data: they reach the wrapper whose stream is open through a pointer that
    // openStream() sets. Static member functions, so that they can reach the wrapper's private members
    static auto asioBufferSwitch(long bufferIndex, ASIOBool directProcess) -> void;
    static auto asioBufferSwitchTimeInfo(ASIOTime* timeInfo, long bufferIndex, ASIOBool directProcess) -> ASIOTime*;
    static auto asioSampleRateDidChange(ASIOSampleRate sampleRate) -> void;
    static auto asioMessage(long selector, long value, void* message, double* opt) -> long;
    // For the callbacks above: raises event for the wrapper whose stream is open, if any
    static auto raiseForStreamOwner(BackendEvent event) -> void;

    auto refreshDeviceCache() -> void;
    [[nodiscard]] auto streamDriverId(const audio_stream_params::AudioStreamParams& audioStreamParams) const -> std::optional<audio_device::AsioDeviceId>;
    auto setupStaging(audio_stream_params::BufferLength_t blockLength, audio_stream_params::BufferLength_t devicePeriod,
                      audio_device::ChannelCount_t inputChannels, audio_device::ChannelCount_t outputChannels) -> void;
    auto processDeviceBuffers(std::size_t bufferIndex) -> void;
    auto copyDeviceToBlock(std::size_t bufferIndex, audio_stream_params::BufferLength_t deviceOffset,
                           audio_stream_params::BufferLength_t blockPosition, audio_stream_params::BufferLength_t frames) -> void;
    auto copyBlockToDevice(std::size_t bufferIndex, audio_stream_params::BufferLength_t blockPosition,
                           audio_stream_params::BufferLength_t deviceOffset, audio_stream_params::BufferLength_t frames) const -> void;
    auto logMessage(logger::LogLevel level, const std::string& message) const -> void;

    // The driver keeps a pointer to them until its buffers are disposed of
    ASIOCallbacks m_asioCallbacks { .bufferSwitch         = &asioBufferSwitch,
                                    .sampleRateDidChange  = &asioSampleRateDidChange,
                                    .asioMessage          = &asioMessage,
                                    .bufferSwitchTimeInfo = &asioBufferSwitchTimeInfo };

    // The driver of the open stream, null while no stream is open
    AsioDriver m_driver { nullptr };
    bool m_isStreamRunning { false };

    // The devices of the drivers found so far. A driver is loaded only the first time it is found, as RtAudio did,
    // because loading some drivers is slow; and no driver is loaded while a stream is open
    std::vector<audio_device::AudioDevice> m_deviceCache {};

    // One per channel of the open stream, the inputs first: the driver's double buffers and the type of their samples
    std::vector<ASIOBufferInfo> m_bufferInfos {};
    std::vector<ASIOSampleType> m_sampleTypes {};
    audio_device::ChannelCount_t m_inputChannels { 0 };

    // Block staging. The audio thread owns these while the stream runs; they are only
    // written from openStream()/startStream() while it is stopped.
    audio_stream_params::BufferLength_t m_blockLength { 0 };
    audio_stream_params::BufferLength_t m_blockPosition { 0 };

    // Driver period and staging mode, both fixed by openStream()
    audio_stream_params::BufferLength_t m_devicePeriod { 0 };
    bool m_alignedStaging { false };
};

template<>
[[nodiscard]] auto makeAudioLibraryWrapper<AsioLibraryWrapper>(const LogCallback& logCallback, audio_driver::AudioDriver audioDriver, BackendEvents& backendEvents) -> std::expected<std::unique_ptr<AudioLibraryWrapper>, std::string>;

}
