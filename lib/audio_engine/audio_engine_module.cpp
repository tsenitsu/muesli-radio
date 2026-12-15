export module audio_engine;

export import audio_device;
export import audio_driver;
export import audio_stream_params;
export import audio_library_wrapper;
export import miniaudio_library_wrapper;
#ifdef _WIN32
export import asio_library_wrapper;
#endif
export import audio_buffer;
export import audio_mixer;
export import audio_channel;
export import channel_routing;
export import ring_audio_buffer;
export import audio_format;
export import audio_connections;

import std;

namespace audio_engine {

export class AudioEngine {
public:
    AudioEngine(const audio_library_wrapper::LogCallback& logCallback,
                std::unique_ptr<audio_library_wrapper::AudioLibraryWrapper> audioLibraryWrapper,
                audio_library_wrapper::BackendEvents& backendEvents);

    virtual ~AudioEngine() = default;

    [[nodiscard]] auto audioDriver(audio_driver::AudioDriver newAudioDriver) -> std::expected<void, std::string>;

    [[nodiscard]] auto audioDriver() const -> std::expected<audio_driver::AudioDriver, std::string> {
        return m_audioLibraryWrapper->audioDriver();
    }

    [[nodiscard]] auto probeDevices() -> std::expected<void, std::string>;

    [[nodiscard]] auto defaultInputAudioDeviceName() const -> std::expected<std::string, std::string>;
    [[nodiscard]] auto defaultOutputAudioDeviceName() const -> std::expected<std::string, std::string>;

    [[nodiscard]] auto inputAudioDeviceSummaryList() -> std::expected<std::vector<audio_device::AudioDeviceSummary>, std::string>;
    [[nodiscard]] auto outputAudioDeviceSummaryList() -> std::expected<std::vector<audio_device::AudioDeviceSummary>, std::string>;

    [[nodiscard]] auto startStream(std::optional<std::string> inputDeviceName,
                                   std::optional<std::string> outputDeviceName,
                                   std::optional<std::string> loopbackDeviceName,
                                   audio_stream_params::BufferLength_t bufferLength,
                                   audio_device::SampleRate_t sampleRate) -> std::expected<void, std::string>;

    // Stops the running stream and closes its devices, even when they refuse to stop: audioStreamParams() fails from then on,
    // and every ring is disconnected. Does nothing without a stream
    auto stopStream() -> void;

    [[nodiscard]] auto audioMixer() -> const std::unique_ptr<audio_mixer::AudioMixer<float>>& {
        return m_audioMixer;
    }

    // The parameters of the running stream: their inputChannelCount() and outputChannelCount() tell what a ring connected
    // with connectOutput() receives. Fails when no stream is running
    [[nodiscard]] auto audioStreamParams() const -> std::expected<std::shared_ptr<const audio_stream_params::AudioStreamParams>, std::string>;

    // From the next block on, the audio callback writes channels [firstChannel, firstChannel + ringAudioBuffer.numberOfChannels())
    // of every block to ringAudioBuffer, the input channels counting first, then the output ones. A block that doesn't fit is
    // dropped whole. The caller is the ring's only reader, and keeps it alive until disconnect() returns. A stream change, a
    // stop or a driver change disconnects every ring. The channels are checked against the last stream opened, which may no
    // longer run: get them from audioStreamParams() first, which fails then. Not thread safe: connectOutput(), disconnect(),
    // stream and driver changes must not overlap
    [[nodiscard]] auto connectOutput(ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer,
                                     audio_device::ChannelCount_t firstChannel) -> std::expected<void, std::string>;

    // Returns once the audio callback no longer writes to ringAudioBuffer. Does nothing for a ring that isn't connected
    auto disconnect(const ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer) -> void;

    [[nodiscard]] static auto allowedSampleRates() -> const auto& { return m_allowedSampleRates; }
    [[nodiscard]] static auto allowedBufferLengths() -> const auto& { return m_allowedBufferLengths; }

    auto inputLevels(std::span<float> inputLevels) const -> void;
    auto outputLevels(std::span<float> outputLevels) const -> void;

protected:
    [[nodiscard]] auto getAudioDevice(const std::string& deviceName, audio_device::AudioDeviceType deviceType) const
                    -> std::expected<std::ranges::borrowed_iterator_t<const std::vector<std::unique_ptr<const audio_device::AudioDevice>> &>, std::string>;

    [[nodiscard]] static auto isSampleRateAllowed(audio_device::SampleRate_t sampleRate) -> bool;
    [[nodiscard]] static auto isBufferLengthAllowed(audio_stream_params::BufferLength_t bufferLength) -> bool;

    [[nodiscard]] auto openStream() const -> bool;
    [[nodiscard]] auto closeStream() const -> bool;

    [[nodiscard]] auto getDefaultAudioDevice(audio_device::AudioDeviceType deviceType) const
                    -> std::expected<std::ranges::borrowed_iterator_t<const std::vector<std::unique_ptr<const audio_device::AudioDevice>> &>, std::string>;

    [[nodiscard]] auto audioDeviceSummaryList(audio_device::AudioDeviceType deviceType) -> std::expected<std::vector<audio_device::AudioDeviceSummary>, std::string>;

    // The input strips process their input channels of buffer, and mix them into its output channels
    auto processInput(const audio_buffer::AudioBuffer<float>& buffer) const -> void;
    // The output strips process their pair of output channels of buffer in place
    auto processOutput(audio_buffer::AudioBuffer<float>& buffer) const -> void;
    // The audio callback: the device's buffers go through m_buffer
    auto process(const audio_buffer::AudioBuffer<float>& inputBuffer, audio_buffer::AudioBuffer<float>& outputBuffer) -> void;

    static constexpr std::array<audio_device::SampleRate_t, 2> m_allowedSampleRates { 44100, 48000 };
    static constexpr auto m_format { audio_format::AudioFormat::Float32 };
    static constexpr auto m_periodSize   { audio_stream_params::PeriodSize_t { 3 } };
    static constexpr std::array<const audio_stream_params::BufferLength_t, 5> m_allowedBufferLengths { 1024, 2048, 4096, 8192, 16384 };
    // How many rings connectOutput() can connect at once
    static constexpr std::size_t MAX_OUTPUT_CONNECTIONS { 4 };

    std::unique_ptr<audio_mixer::AudioMixer<float>> m_audioMixer;
    std::vector<std::unique_ptr<const audio_device::AudioDevice>> m_audioDevices;
    // Replaced by a stream change, never modified: whoever got it from audioStreamParams() can keep reading it
    std::shared_ptr<const audio_stream_params::AudioStreamParams> m_audioStreamParams;
    std::unique_ptr<audio_buffer::AudioBuffer<float>> m_processedInputBuffer;
    // One block of the stream: its input channels, then from m_firstOutputChannel on, its output channels
    std::unique_ptr<audio_buffer::AudioBuffer<float>> m_buffer;
    audio_device::ChannelCount_t m_firstOutputChannel;
    std::vector<std::unique_ptr<audio_buffer::AudioStats<float>>> m_inputAudioStats;
    std::vector<std::unique_ptr<audio_buffer::AudioStats<float>>> m_outputAudioStats;

private:
    // Returns std::nullopt when deviceName holds no value. label is only used in the error message.
    [[nodiscard]] auto getDeviceSelection(const std::optional<std::string>& deviceName,
                                          audio_device::AudioDeviceType deviceType,
                                          std::string_view label) const
                    -> std::expected<std::optional<audio_stream_params::DeviceSelection>, std::string>;

    // Builds the processing state for the new stream, then stops the running stream, swaps the state in and opens the new one
    [[nodiscard]] auto replaceStream(std::shared_ptr<const audio_stream_params::AudioStreamParams> streamParams) -> std::expected<void, std::string>;

    static auto updateAudioStats(const audio_buffer::AudioBuffer<float>& buffer,
                                 const std::vector<std::unique_ptr<audio_buffer::AudioStats<float>>>& audioStats) -> void;

    audio_library_wrapper::LogCallback m_logCallback;
    audio_library_wrapper::AudioCallback m_audioCallback;
    audio_connections::AudioConnections m_outputConnections;

    // Every wrapper the engine makes raises its backend events here. Those raised before a stream started are discarded once
    // it starts
    audio_library_wrapper::BackendEvents& m_backendEvents;

protected:
    // Declared last, so that it is destroyed first: its stream, and the audio thread with it, stops before anything the
    // callback uses is gone
    std::unique_ptr<audio_library_wrapper::AudioLibraryWrapper> m_audioLibraryWrapper;
};

// backendEvents must outlive the engine: every wrapper it makes raises its backend events there
export [[nodiscard]] auto makeAudioEngine(const audio_library_wrapper::LogCallback& logCallback,
                                          audio_library_wrapper::BackendEvents& backendEvents,
                                          audio_driver::AudioDriver audioDriver = audio_driver::availableAudioDrivers[0])
                    -> std::expected<std::unique_ptr<AudioEngine>, std::string>;

}
