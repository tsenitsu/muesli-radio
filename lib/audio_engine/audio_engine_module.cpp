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

import std;
import audio_slots;

namespace audio_engine {

export class AudioEngine {
public:
    // The most channels a stream takes from its devices: a device with more is left out. The mixer is made once for them,
    // with an input strip for each input channel and a stereo output strip for each pair of output channels. Everything
    // else that depends on the number of channels follows from these two
    static constexpr audio_device::ChannelCount_t MAX_INPUT_CHANNELS { 32 };
    static constexpr audio_device::ChannelCount_t MAX_OUTPUT_CHANNELS { 32 };

    // An output strip takes a pair of channels, and a routing numbers every channel
    static_assert(MAX_OUTPUT_CHANNELS % 2 == 0);
    static_assert(std::max(MAX_INPUT_CHANNELS, MAX_OUTPUT_CHANNELS) <= audio_device::ChannelCount_t { audio_mixer::MAX_CHANNEL_ID });

    // audioMixer is made for the channels above, and kept for every stream
    AudioEngine(const audio_library_wrapper::LogCallback& logCallback,
                std::unique_ptr<audio_library_wrapper::AudioLibraryWrapper> audioLibraryWrapper,
                audio_library_wrapper::BackendEvents& backendEvents,
                std::unique_ptr<audio_mixer::AudioMixer<float>> audioMixer);

    virtual ~AudioEngine() = default;

    [[nodiscard]] auto audioDriver(audio_driver::AudioDriver newAudioDriver) -> std::expected<void, std::string>;

    [[nodiscard]] auto audioDriver() const -> std::expected<audio_driver::AudioDriver, std::string> {
        return m_audioLibraryWrapper->audioDriver();
    }

    // Learns the driver's devices, leaving out those with more channels than a stream takes of their type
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

    // Made once: its channels start over with each stream, their effects removed on the thread that changes streams. Insert
    // and remove effects on that thread too, as a channel's effect slots take one control thread at a time
    [[nodiscard]] auto audioMixer() -> const std::unique_ptr<audio_mixer::AudioMixer<float>>& {
        return m_audioMixer;
    }

    // The parameters of the running stream: their inputChannelCount() and outputChannelCount() tell what a ring connected
    // with connectOutput() receives. Fails when no stream is running
    [[nodiscard]] auto audioStreamParams() const -> std::expected<std::shared_ptr<const audio_stream_params::AudioStreamParams>, std::string>;

    // From the next block on, the audio callback writes channels [firstChannel, firstChannel + ringAudioBuffer.numberOfChannels())
    // of every block to ringAudioBuffer, the input channels counting first, then the output ones. A block that doesn't fit is
    // dropped whole. Returns the connection's number, which disconnect() takes. The caller is the ring's only reader, and
    // keeps it alive until disconnect() returns. A ring connected twice gets every block twice. A stream change, a stop or a
    // driver change disconnects every ring and frees their numbers for the next connections: don't disconnect those again,
    // as their numbers may be other rings' by then. The channels are checked against the last stream opened, which may no
    // longer run: get them from audioStreamParams() first, which fails then. Fails too once MAX_OUTPUT_CONNECTIONS rings are
    // connected. Not thread safe: connectOutput(), disconnect(), stream and driver changes must not overlap
    [[nodiscard]] auto connectOutput(ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer,
                                     audio_device::ChannelCount_t firstChannel) -> std::expected<std::size_t, std::string>;

    // Returns once the audio callback no longer writes to the ring of connection, a number connectOutput() returned. Does
    // nothing for a connection that isn't there
    auto disconnect(std::size_t connection) -> void;

    [[nodiscard]] static auto allowedSampleRates() -> const auto& { return m_allowedSampleRates; }
    [[nodiscard]] static auto allowedBufferLengths() -> const auto& { return m_allowedBufferLengths; }

    // A level for each channel of the stream, the peak of its last block, as many as the span holds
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

    // Made once, as the levels are: the UI reaches them without a task, which stream changes must not pull from under it
    std::unique_ptr<audio_mixer::AudioMixer<float>> m_audioMixer;
    std::vector<std::unique_ptr<const audio_device::AudioDevice>> m_audioDevices;
    // Replaced by a stream change, never modified: whoever got it from audioStreamParams() can keep reading it
    std::shared_ptr<const audio_stream_params::AudioStreamParams> m_audioStreamParams;
    std::unique_ptr<audio_buffer::AudioBuffer<float>> m_processedInputBuffer;
    // One block of the stream: its input channels, then from m_firstOutputChannel on, its output channels
    std::unique_ptr<audio_buffer::AudioBuffer<float>> m_buffer;
    audio_device::ChannelCount_t m_firstOutputChannel;
    // One for each channel a stream can take
    std::vector<std::unique_ptr<audio_buffer::AudioStats<float>>> m_inputAudioStats;
    std::vector<std::unique_ptr<audio_buffer::AudioStats<float>>> m_outputAudioStats;

private:
    // Returns std::nullopt when deviceName holds no value. label is only used in the error message.
    [[nodiscard]] auto getDeviceSelection(const std::optional<std::string>& deviceName,
                                          audio_device::AudioDeviceType deviceType,
                                          std::string_view label) const
                    -> std::expected<std::optional<audio_stream_params::DeviceSelection>, std::string>;

    // Builds the buffers for the new stream, then stops the running stream, swaps them in, starts the mixer and the levels
    // over and opens the new one
    [[nodiscard]] auto replaceStream(std::shared_ptr<const audio_stream_params::AudioStreamParams> streamParams) -> std::expected<void, std::string>;

    static auto resetAudioStats(const std::vector<std::unique_ptr<audio_buffer::AudioStats<float>>>& audioStats) -> void;
    static auto updateAudioStats(const audio_buffer::AudioBuffer<float>& buffer,
                                 const std::vector<std::unique_ptr<audio_buffer::AudioStats<float>>>& audioStats) -> void;

    audio_library_wrapper::LogCallback m_logCallback;
    audio_library_wrapper::AudioCallback m_audioCallback;

    // A ring connected to channels [m_firstChannel, m_firstChannel + m_ringAudioBuffer.numberOfChannels()) of m_buffer
    struct Connection {
        ring_audio_buffer::RingAudioBuffer<float>& m_ringAudioBuffer;
        audio_device::ChannelCount_t m_firstChannel { 0 };
    };

    // The rings the audio callback fills: a connection's number is its slot
    audio_slots::AudioSlots<Connection> m_outputConnections;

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
