module;
#include <miniaudio.h>
export module test_helpers;

import std;

import audio_device;

export namespace test_helpers {

// Makes distinct device ids for tests: miniaudio's null backend identifies a device with a plain int.
// ma_device_id() zeroes the whole union, which matters because ma_device_id_equal() compares it byte by byte.
[[nodiscard]] auto makeDeviceId(const int value) -> audio_engine::audio_device::DeviceId {
    auto id { ma_device_id() };
    id.nullbackend = value;
    return audio_engine::audio_device::DeviceId { id };
}

// Reads a whole WAV file as interleaved 32-bit float samples, keeping the file's channel count
[[nodiscard]] auto readWavFile(const std::filesystem::path& path) -> std::expected<std::vector<float>, std::string> {
    auto config { ma_decoder_config_init(ma_format_f32, 0, 0) };
    config.encodingFormat = ma_encoding_format_wav;

    ma_decoder decoder {};

#ifdef _WIN32
    const auto initResult { ma_decoder_init_file_w(path.c_str(), &config, &decoder) };
#else
    const auto initResult { ma_decoder_init_file(path.c_str(), &config, &decoder) };
#endif

    if (initResult != MA_SUCCESS) {
        return std::unexpected { std::format("Could not open {}", path.string()) };
    }

    ma_uint32 channels { 0 };
    ma_decoder_get_data_format(&decoder, nullptr, &channels, nullptr, nullptr, 0);

    if (channels == 0) {
        ma_decoder_uninit(&decoder);
        return std::unexpected { std::format("No channels in {}", path.string()) };
    }

    std::vector<float> samples {};
    std::array<float, 4096> chunk {};
    const auto framesPerChunk { static_cast<ma_uint64>(chunk.size() / channels) };

    while (true) {
        ma_uint64 framesRead { 0 };
        const auto readResult { ma_decoder_read_pcm_frames(&decoder, chunk.data(), framesPerChunk, &framesRead) };

        samples.insert(std::ranges::end(samples), std::ranges::begin(chunk),
                       std::ranges::next(std::ranges::begin(chunk), static_cast<std::ptrdiff_t>(framesRead * channels)));

        if (readResult != MA_SUCCESS or framesRead == 0) {
            break;
        }
    }

    ma_decoder_uninit(&decoder);
    return samples;
}

// A fresh, empty directory for one test's files, under the system's temporary directory so the build tree stays clean.
// The test removes it when it's done; whatever a failed run left behind is removed the next time
[[nodiscard]] auto makeTemporaryDirectory(const std::string_view name) -> std::expected<std::filesystem::path, std::string> {
    std::error_code error {};
    auto path { std::filesystem::temp_directory_path(error) };

    if (error) {
        return std::unexpected { std::format("No temporary directory: {}", error.message()) };
    }

    path /= std::format("muesli-radio-{}", name);
    std::ignore = std::filesystem::remove_all(path, error);

    if (not error) {
        std::ignore = std::filesystem::create_directories(path, error);
    }

    if (error) {
        return std::unexpected { std::format("Could not create {}: {}", path.string(), error.message()) };
    }

    return path;
}

}
