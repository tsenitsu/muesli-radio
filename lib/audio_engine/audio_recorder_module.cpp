export module audio_recorder;

import std;

import audio_writer;
import audio_device;
import channel_routing;
import audio_format;
import audio_buffer;
import ring_audio_buffer;

namespace audio_engine::audio_recorder {

export class AudioRecorder {
public:
    AudioRecorder(audio_device::SampleRate_t sampleRate, audio_format::AudioFormat format, const std::filesystem::path& path,
        const std::vector<std::string>& fileNames, const std::vector<audio_mixer::ChannelRouting>& routingList);

    virtual ~AudioRecorder() = default;

    // Writes the routed channels of audioBuffer, counting them from firstChannel on
    [[nodiscard]] auto write(const audio_buffer::AudioBuffer<float>& audioBuffer, audio_device::ChannelCount_t firstChannel) const -> bool;
private:
    std::vector<std::unique_ptr<AudioWriter>> m_writers;
    std::vector<audio_mixer::ChannelRouting> m_routing;
};

export [[nodiscard]] auto makeAudioRecorder(audio_device::SampleRate_t sampleRate, audio_format::AudioFormat format, const std::filesystem::path& path,
    const std::vector<std::string>& fileNames, const std::vector<audio_mixer::ChannelRouting>& routingList) -> std::expected<std::unique_ptr<AudioRecorder>, std::string> {

    try {
        return std::make_unique<AudioRecorder>(sampleRate, format, path, fileNames, routingList);
    } catch (const std::exception& e) {
        return std::unexpected { std::string { e.what()} };
    }
}

// Like makeAudioRecorder, for a side of the engine's buffer with channelCount channels. A routing that reaches past them
// records nothing, as the engine skips it, and a list where nothing is left routed means that side has nothing to record:
// a null recorder instead of an error
export [[nodiscard]] auto makeRoutedAudioRecorder(audio_device::SampleRate_t sampleRate, audio_format::AudioFormat format, const std::filesystem::path& path,
    const std::vector<std::string>& fileNames, const std::vector<audio_mixer::ChannelRouting>& routingList,
    audio_device::ChannelCount_t channelCount) -> std::expected<std::unique_ptr<AudioRecorder>, std::string>;

// Writes what the ring holds: its input channels through inputRecorder, and through outputRecorder its output channels,
// which start at firstOutputChannel. A null recorder skips its side. audioBuffer is scratch space kept between writes
export [[nodiscard]] auto writeAudio(ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer, const AudioRecorder* inputRecorder,
    const AudioRecorder* outputRecorder, audio_device::ChannelCount_t firstOutputChannel, audio_buffer::AudioBuffer<float>& audioBuffer) -> bool;

}