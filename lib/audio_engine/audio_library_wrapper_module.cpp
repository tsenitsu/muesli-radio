export module audio_library_wrapper;

import std;
import audio_device;
import audio_driver;
import audio_stream_params;
import audio_buffer;
export import event_flags;
import logger;

namespace audio_engine::audio_library_wrapper {

export using AudioCallback = std::function<void(audio_buffer::AudioBuffer<float>& inputBuffer, audio_buffer::AudioBuffer<float>& outputBuffer)>;
export using LogCallback = std::function<void(logger::LogLevel, std::string_view, std::string_view)>;

// What the audio libraries report about the open stream besides audio, grouped by what the app has to do: ASIO drivers send
// requests, while miniaudio reports what happened to the device, so each library raises only some of them
export enum class BackendEvent {
    // The device failed or went away, and the stream stopped. miniaudio: an error it could not recover from, or a stop the
    // wrapper did not ask for, e.g. because the device was unplugged
    DeviceLost,
    // The stream must be reopened to apply settings changed outside the app. ASIO: a reset request, e.g. after the buffer
    // size changed in the driver's control panel, or a change of sample rate, also when the driver lost its clock.
    // ASIO has no message for a lost device: many drivers send a reset request when theirs is unplugged, so reopening can
    // fail, and some just stop calling back, which raises nothing
    SettingsChanged,
    // miniaudio: the backend reinitialized the stream, which keeps running. WASAPI does it on the same device after Windows
    // invalidated it, e.g. because its format changed, while PulseAudio may have moved the stream to another device.
    // Streams are opened on a given device, so they never follow the default one
    Rerouted,
    // ASIO: audio was lost, through an overload or a resync request
    Dropout,
    // ASIO: the driver's latencies changed
    LatenciesChanged,
    Count
};

// Raised from the backend's threads, the audio thread included
export using BackendEvents = event_flags::EventFlags<BackendEvent>;

export class AudioLibraryWrapper {
public:
    // backendEvents must outlive the wrapper: the backend raises its events there while a stream is open
    AudioLibraryWrapper(const LogCallback& logCallback, BackendEvents& backendEvents);
    virtual ~AudioLibraryWrapper() = default;

    [[nodiscard]] virtual auto probeDevices() -> std::expected<std::vector<std::unique_ptr<const audio_device::AudioDevice>>,
        std::string> = 0;
    [[nodiscard]] virtual auto audioDriver() const -> std::expected<audio_driver::AudioDriver, std::string> = 0;
    [[nodiscard]] virtual auto openStream(const audio_stream_params::AudioStreamParams& audioStreamParams,
        const AudioCallback& audioCallback) -> bool = 0;
    // Stops a running stream first. Its audio callback isn't called afterwards, even when the device refused to stop
                  virtual auto closeStream() -> void = 0;
    [[nodiscard]] virtual auto startStream() -> bool = 0;
    [[nodiscard]] virtual auto stopStream() -> bool = 0;
    [[nodiscard]] virtual auto isStreamOpen() const -> bool = 0;
    [[nodiscard]] virtual auto isStreamRunning() const -> bool = 0;

protected:
    LogCallback m_logCallback;
    AudioCallback m_audioCallback;
    std::unique_ptr<audio_buffer::AudioBuffer<float>> m_inputAudioBuffer;
    std::unique_ptr<audio_buffer::AudioBuffer<float>> m_outputAudioBuffer;
    BackendEvents& m_backendEvents;
};

export template <class T> requires std::derived_from<T, AudioLibraryWrapper>
[[nodiscard]] auto makeAudioLibraryWrapper(const LogCallback& logCallback, audio_driver::AudioDriver audioDriver, BackendEvents& backendEvents) -> std::expected<std::unique_ptr<AudioLibraryWrapper>, std::string> {
    try {
        return std::make_unique<T>(logCallback, audioDriver, backendEvents);
    } catch (const std::exception& e) {
        return std::unexpected { std::string { e.what() } };
    }
}

}
