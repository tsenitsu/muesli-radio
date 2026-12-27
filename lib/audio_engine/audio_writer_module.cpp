module;
#include <miniaudio.h>
export module audio_writer;

import std;

import audio_device;
import audio_format;
import audio_buffer;

namespace audio_engine::audio_recorder {

export class AudioWriter final {
public:
    AudioWriter(const std::filesystem::path& filePath, const audio_format::AudioFormat format, const audio_device::SampleRate_t sampleRate, const audio_device::ChannelCount_t channelCount)
      : m_encoderConfig {},
        m_encoder {},
        m_interleavedSamples {},
        m_convertedSamples {}
    {
        m_encoderConfig = ma_encoder_config_init(ma_encoding_format_wav, audio_format::toMaFormat(format).value(), channelCount, sampleRate);

        auto fileWithExtension { filePath };
        fileWithExtension += ".wav";

        if (openFile(fileWithExtension) != MA_SUCCESS) {
            throw std::runtime_error("Failed to initialize output file");
        }
    }

    ~AudioWriter() {
        ma_encoder_uninit(&m_encoder);
    }

    AudioWriter(const AudioWriter&) = delete;
    auto operator=(const AudioWriter&) -> AudioWriter& = delete;

    [[nodiscard]] auto write(const audio_buffer::ReadOnlyAudioBufferView<float>& buffer) -> bool {
        const auto isEmpty { buffer.m_leftMono.empty() and buffer.m_right.empty() };
        const auto isMono { not buffer.m_leftMono.empty() and buffer.m_right.empty() };
        const auto isStereo { not buffer.m_leftMono.empty() and not buffer.m_right.empty() };

        if (isEmpty) {
            return true;
        }

        if (not isMono and not isStereo) {
            return false;
        }

        if ((isMono and m_encoderConfig.channels != 1) or (isStereo and m_encoderConfig.channels != 2)) {
            return false;
        }

        if (isStereo and buffer.m_leftMono.size() != buffer.m_right.size()) {
            return false;
        }

        const auto samplesPerChannel { buffer.m_leftMono.size() };
        const auto bufferLength { isStereo ? samplesPerChannel * 2 : samplesPerChannel };

        m_interleavedSamples.resize(bufferLength);
        std::ranges::fill(m_interleavedSamples, 0.0f);

        if (isMono) {
            std::ranges::copy(std::ranges::begin(buffer.m_leftMono), std::ranges::end(buffer.m_leftMono), std::ranges::begin(m_interleavedSamples));
        } else {
            for (unsigned int i { 0 }; i < samplesPerChannel; ++i) {
                m_interleavedSamples[i * 2] = buffer.m_leftMono[i];
                m_interleavedSamples[i * 2 + 1] = buffer.m_right[i];
            }
        }

        m_convertedSamples.resize(bufferLength * ma_get_bytes_per_sample(m_encoderConfig.format));

        ma_convert_pcm_frames_format(m_convertedSamples.data(), m_encoderConfig.format,
            m_interleavedSamples.data(), ma_format_f32,
            samplesPerChannel, m_encoderConfig.channels, ma_dither_mode_triangle);

        ma_uint64 framesWritten { 0 };

        return ma_encoder_write_pcm_frames(&m_encoder, m_convertedSamples.data(), samplesPerChannel, &framesWritten) == MA_SUCCESS and framesWritten == samplesPerChannel;
    }

private:
    auto openFile(const std::filesystem::path& file) -> ma_result {
#ifdef _WIN32
        return ma_encoder_init_file_w(file.c_str(), &m_encoderConfig, &m_encoder);
#else
        return ma_encoder_init_file(file.c_str(), &m_encoderConfig, &m_encoder);
#endif
    }

    ma_encoder_config m_encoderConfig;
    ma_encoder m_encoder;

    std::vector<float> m_interleavedSamples;
    // The same samples in the file's format
    std::vector<std::byte> m_convertedSamples;
};

export [[nodiscard]] auto makeAudioWriter(const std::filesystem::path& path, const audio_format::AudioFormat format, const audio_device::SampleRate_t sampleRate, const audio_device::ChannelCount_t channelCount) -> std::expected<std::unique_ptr<AudioWriter>, std::string> {
    if (path.empty()) {
        return std::unexpected { "File path can not be empty" };
    }

    if (not std::ranges::contains(audio_format::availableRecordingFormats, format)) {
        return std::unexpected { "Unsupported audio format" };
    }

    if (sampleRate < 44100) {
        return std::unexpected { "Sample rate cannot be less than 44100" };
    }

    if (channelCount == 0 || channelCount > 2) {
        return std::unexpected {"Invalid channel count" };
    }

    try {
        return std::make_unique<AudioWriter>(path, format, sampleRate, channelCount);
    } catch (const std::exception& ex) {
        return std::unexpected { ex.what() };
    }
}

}