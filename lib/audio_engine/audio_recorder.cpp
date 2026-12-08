module audio_recorder;

import utils;

namespace audio_engine::audio_recorder {

AudioRecorder::AudioRecorder([[maybe_unused]]const audio_device::SampleRate_t sampleRate,[[maybe_unused]] const audio_format::AudioFormat format, const std::filesystem::path& path,
            [[maybe_unused]]const std::vector<std::string>& fileNames, [[maybe_unused]]const std::vector<audio_mixer::ChannelRouting>& routingList)
  : m_writers {},
    m_routing {} {

    if (fileNames.empty()) {
        throw std::invalid_argument( "No files provided");
    }

    auto sortedFileNames { fileNames };
    std::ranges::sort(sortedFileNames);

    if (std::ranges::adjacent_find(sortedFileNames) != sortedFileNames.end()) {
        throw std::invalid_argument("Duplicate file names provided");
    }

    if (routingList.empty()) {
        throw std::invalid_argument( "No routing list provided");
    }

    if (fileNames.size() != routingList.size()) {
        throw std::invalid_argument("Mismatch between number of files and number of channel routing");
    }

    if (format != audio_format::AudioFormat::SignedInt16 and format != audio_format::AudioFormat::SignedInt24 and format != audio_format::AudioFormat::Float32) {
        throw std::invalid_argument("Unsupported audio format");
    }

    for (const auto [name, routing]: std::ranges::views::zip(fileNames, routingList)) {
        const auto isMono { routing.isMono() };
        const auto isStereo { routing.isStereo() };

        if (not isMono and not isStereo) {
            continue;
        }

        const auto fileName { utils::pathFromUtf8(name) };
        if (fileName.empty() or fileName.has_parent_path()) {
            throw std::invalid_argument { "Invalid characters in channel name" };
        }

        const auto filePath { path / fileName };

        const auto channelCount { isStereo? audio_device::ChannelCount_t { 2 } : audio_device::ChannelCount_t { 1 } };

        std::unique_ptr<AudioWriter> audioWriter { nullptr };

        switch (format) {
            case audio_format::AudioFormat::SignedInt16:
                if (auto result { audio_recorder::makeAudioWriter<audio_format::AudioFormat::SignedInt16>(
                    filePath, sampleRate, channelCount) }; not result.has_value()) {
                    throw std::runtime_error { std::move(result).error() };
                } else {
                    audioWriter = std::move(result).value();
                }

                break;

            case audio_format::AudioFormat::SignedInt24:
                if (auto result { audio_recorder::makeAudioWriter<audio_format::AudioFormat::SignedInt24>(
                    filePath, sampleRate, channelCount) }; not result.has_value()) {
                    throw std::runtime_error { std::move(result).error() };
                } else {
                    audioWriter = std::move(result).value();
                }

                break;
            case audio_format::AudioFormat::Float32:
                if (auto result { audio_recorder::makeAudioWriter<audio_format::AudioFormat::Float32>(
                    filePath, sampleRate, channelCount) }; not result.has_value()) {
                    throw std::runtime_error { std::move(result).error() };
                } else {
                    audioWriter = std::move(result).value();
                }

                break;
            default:
                std::unreachable();
        }

        m_writers.emplace_back(std::move(audioWriter));
        m_routing.push_back(routing);
    }

    // Should never happen
    if (m_writers.size() != m_routing.size()) {
        throw std::runtime_error { "Mismatch between audio writers and routing list" };
    }

    if (m_writers.empty()) {
        throw std::invalid_argument { "No audio writers provided" };
    }
}

auto AudioRecorder::write(const audio_buffer::AudioBuffer<float> &audioBuffer, const audio_device::ChannelCount_t firstChannel) const -> bool {
    auto writeResult { true };
    for (const auto [writer, routing]: std::ranges::views::zip(m_writers, m_routing)) {
        writeResult &= writer->write(audioBuffer.view(routing.m_leftMono.value(), routing.m_right, firstChannel));
    }

    return writeResult;
}

auto makeRoutedAudioRecorder(const audio_device::SampleRate_t sampleRate, const audio_format::AudioFormat format, const std::filesystem::path& path,
    const std::vector<std::string>& fileNames, const std::vector<audio_mixer::ChannelRouting>& routingList,
    const audio_device::ChannelCount_t channelCount) -> std::expected<std::unique_ptr<AudioRecorder>, std::string> {
    auto sideRoutingList { routingList };

    // Past the side's channels the ring holds the other side's, or none: like the engine, the recorder skips such a routing
    for (auto& routing : sideRoutingList) {
        if (audio_device::ChannelCount_t { routing.m_leftMono.value_or(0) } >= channelCount
            or audio_device::ChannelCount_t { routing.m_right.value_or(0) } >= channelCount) {
            routing = audio_mixer::ChannelRouting {};
        }
    }

    const auto isRouted { std::ranges::any_of(sideRoutingList, [] (const auto& routing) { return routing.isMono() or routing.isStereo(); }) };

    if (not isRouted) {
        return nullptr;
    }

    return makeAudioRecorder(sampleRate, format, path, fileNames, sideRoutingList);
}

auto writeAudio(ring_audio_buffer::RingAudioBuffer<float>& ringAudioBuffer, const AudioRecorder* inputRecorder, const AudioRecorder* outputRecorder,
                const audio_device::ChannelCount_t firstOutputChannel, audio_buffer::AudioBuffer<float>& audioBuffer) -> bool {
    if (not ringAudioBuffer.dequeue(audioBuffer)) {
        return false;
    }

    return (inputRecorder == nullptr or inputRecorder->write(audioBuffer, 0))
       and (outputRecorder == nullptr or outputRecorder->write(audioBuffer, firstOutputChannel));
}

}
