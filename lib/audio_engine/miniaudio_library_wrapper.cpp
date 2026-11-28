module;
#include <miniaudio.h>
module miniaudio_library_wrapper;

import logger;

namespace audio_engine::audio_library_wrapper {

MiniaudioLibraryWrapper::MiniaudioLibraryWrapper(const LogCallback& logCallback, const audio_driver::AudioDriver audioDriver)
 :  AudioLibraryWrapper { logCallback },
    m_backend { nullptr },
    m_context {},
    m_log {},
    m_device {},
    m_loopbackSilenceDevice {} {

    const auto backendResult { audio_driver::toBackend(audioDriver) };

    if (not backendResult.has_value()) {
        throw std::runtime_error { std::format("Error initializing the audio engine: {}", backendResult.error()) };
    }

    const std::array backendConfigs { ma_device_backend_config { .pVTable = backendResult.value(), .pConfig = nullptr } };

    if (ma_log_init(nullptr, &m_log) != MA_SUCCESS) {
        throw std::runtime_error { "Error initializing miniaudio log" };
    }

    if (ma_log_register_callback(&m_log, ma_log_callback_init(miniaudioLogCallback, this)) != MA_SUCCESS) {
        throw std::runtime_error { "Error registering miniaudio log callback" };
    }

    ma_context_config contextConfig { ma_context_config_init() };
    contextConfig.pLog = &m_log;
    contextConfig.pBackends    = backendConfigs.data();
    contextConfig.backendCount = static_cast<ma_uint32>(backendConfigs.size());

    if (ma_context_init(&contextConfig, &m_context) != MA_SUCCESS) {
        throw std::runtime_error { "Error initializing miniaudio context" };
    }

    m_backend = backendResult.value();
}

MiniaudioLibraryWrapper::~MiniaudioLibraryWrapper() {
    ma_device_uninit(&m_device);
    ma_device_uninit(&m_loopbackSilenceDevice);

    if (ma_context_uninit(&m_context) != MA_SUCCESS)
        m_logCallback(logger::makeLogEntry(logger::LogLevel::Error, "Miniaudio", "Failed to uninitialize miniaudio context"));

    ma_log_uninit(&m_log);
}

auto MiniaudioLibraryWrapper::probeDevices() -> std::expected<std::vector<std::unique_ptr<const audio_device::AudioDevice> >, std::string> {
    ma_device_info* outputDevices;
    ma_uint32 outputDeviceCount;

    ma_device_info* inputDevices;
    ma_uint32 inputDeviceCount;

    if (ma_context_get_devices(&m_context, &outputDevices, &outputDeviceCount, &inputDevices, &inputDeviceCount) != MA_SUCCESS) {
        return std::unexpected { std::string { "Can not retrieve devices from miniaudio context" } };
    }

    std::vector<std::unique_ptr<const audio_device::AudioDevice>> deviceList {};

    for (ma_uint32 i { 0 }; i < outputDeviceCount; ++i) {
        if (ma_context_get_device_info(&m_context, ma_device_type_playback, &outputDevices[i].id, &outputDevices[i]) != MA_SUCCESS) {
            return std::unexpected { std::format("Can not retrieve device info for output device {}", outputDevices[i].name) };
        }

        std::vector<audio_device::NativeDataFormat> formats {};

        for (const auto [flags, format, minChannels, maxChannels, minSampleRate, maxSampleRate, channels, sampleRate]: std::span { outputDevices[i].nativeDataFormats, outputDevices[i].nativeDataFormatCount }) {
            const auto formatResult { audio_format::toAudioFormat(format) };

            if (not formatResult.has_value()) {
                return std::unexpected { std::string { std::format("Unknown format for output device {}", outputDevices[i].name) } };
            }

            formats.emplace_back(audio_device::NativeDataFormat { flags, formatResult.value(), minChannels, maxChannels, minSampleRate, maxSampleRate });
        }

        if (formats.empty()) {
            return std::unexpected { std::string { std::format("No formats for output device {}", outputDevices[i].name) } };
        }

        if (auto outputDeviceResult { audio_device::makeAudioDevice(audio_device::DeviceId { outputDevices[i].id }, std::string { outputDevices[i].name }, outputDevices[i].isDefault, audio_device::AudioDeviceType::Output, std::move(formats)) }; outputDeviceResult.has_value()) {
            deviceList.emplace_back(std::move(outputDeviceResult).value());
        } else {
            return std::unexpected { outputDeviceResult.error() };
        }
    }

    for (ma_uint32 i { 0 }; i < inputDeviceCount; ++i) {
        if (ma_context_get_device_info(&m_context, ma_device_type_capture, &inputDevices[i].id, &inputDevices[i]) != MA_SUCCESS) {
            return std::unexpected { std::format("Can not retrieve device info for input device {}", inputDevices[i].name) };
        }

        std::vector<audio_device::NativeDataFormat> formats {};

        for (const auto [flags, format, minChannels, maxChannels, minSampleRate, maxSampleRate, channels, sampleRate]: std::span { inputDevices[i].nativeDataFormats, inputDevices[i].nativeDataFormatCount }) {
            const auto formatResult { audio_format::toAudioFormat(format) };

            if (not formatResult.has_value()) {
                return std::unexpected { std::string { std::format("Unknown format for input device {}", inputDevices[i].name) } };
            }

            formats.emplace_back(flags, formatResult.value(), minChannels, maxChannels, minSampleRate, maxSampleRate);
        }

        if (formats.empty()) {
            return std::unexpected { std::string { std::format("No formats for input device {}", inputDevices[i].name) } };
        }

        if (auto inputDeviceResult { audio_device::makeAudioDevice(audio_device::DeviceId { inputDevices[i].id }, std::string { inputDevices[i].name }, inputDevices[i].isDefault, audio_device::AudioDeviceType::Input, std::move(formats)) }; inputDeviceResult.has_value()) {
            deviceList.emplace_back(std::move(inputDeviceResult).value());
        } else {
            return std::unexpected { inputDeviceResult.error() };
        }
    }

    return deviceList;
}

auto MiniaudioLibraryWrapper::audioDriver() const -> std::expected<audio_driver::AudioDriver, std::string> {
    return audio_driver::toAudioDriver(m_backend);
}

auto MiniaudioLibraryWrapper::openStream(const audio_stream_params::AudioStreamParams& audioStreamParams, const AudioCallback& audioCallback) -> bool {
    ma_device_id inputDeviceId {};
    ma_device_id outputDeviceId {};
    ma_device_id loopbackDeviceId {};

    // Device ids produced by another audio library can not be used here
    const auto assignDeviceId { [this](const audio_device::DeviceId& deviceId, const std::string_view role, ma_device_id& destination) -> bool {
        const auto idResult { deviceId.id<ma_device_id>() };

        if (not idResult.has_value()) {
            m_logCallback(logger::makeLogEntry(logger::LogLevel::Error, "Miniaudio", std::format("{} device: {}", role, idResult.error())));
            return false;
        }

        destination = idResult.value();
        return true;
    } };

    ma_device_config deviceConfig {};
    // At this point we do not know the device type: it does not matter because
    // we can override it later on
    deviceConfig = ma_device_config_init(ma_device_type_duplex);

    deviceConfig.pContext                   = &m_context;
    deviceConfig.dataCallback               = miniaudioAudioCallback;
    deviceConfig.sampleRate                 = audioStreamParams.m_sampleRate;
    deviceConfig.periodSizeInFrames         = audioStreamParams.m_bufferLength;
    deviceConfig.periods                    = audioStreamParams.m_periodSize;
    deviceConfig.pUserData                  = this;
    deviceConfig.noClip                     = true;
    deviceConfig.noPreSilencedOutputBuffer  = true;

    m_inputAudioBuffer = audio_buffer::makeAudioBuffer<float>(0, 0);
    m_outputAudioBuffer = audio_buffer::makeAudioBuffer<float>(0, 0);

    try {
        const auto& inputParams { dynamic_cast<const audio_stream_params::InputAudioStreamParams&>(audioStreamParams) };

        m_inputAudioBuffer = audio_buffer::makeAudioBuffer<float>(inputParams.m_numberOfInputChannels, inputParams.m_bufferLength);

        if (not assignDeviceId(inputParams.m_inputDeviceId, "Input", inputDeviceId))
            return false;

        deviceConfig.capture.pDeviceID  = &inputDeviceId;

        deviceConfig.capture.format     = audio_format::toMaFormat(inputParams.m_format).value();
        deviceConfig.capture.channels   = inputParams.m_numberOfInputChannels;
        deviceConfig.capture.shareMode  = ma_share_mode_shared;
        deviceConfig.deviceType         = ma_device_type_capture;
    } catch ([[maybe_unused]] const std::bad_cast& e) {}

    try {
        const auto& outputParams { dynamic_cast<const audio_stream_params::OutputAudioStreamParams&>(audioStreamParams) };

        m_outputAudioBuffer = audio_buffer::makeAudioBuffer<float>(outputParams.m_numberOfOutputChannels, outputParams.m_bufferLength);

        if (not assignDeviceId(outputParams.m_outputDeviceId, "Output", outputDeviceId))
            return false;

        deviceConfig.playback.pDeviceID = &outputDeviceId;

        deviceConfig.playback.format    = audio_format::toMaFormat(outputParams.m_format).value();
        deviceConfig.playback.channels  = outputParams.m_numberOfOutputChannels;
        deviceConfig.playback.shareMode = ma_share_mode_shared;
        deviceConfig.deviceType         = deviceConfig.deviceType == ma_device_type_capture ? ma_device_type_duplex : ma_device_type_playback;
    } catch ([[maybe_unused]] const std::bad_cast& e) {}

    try {
        const auto& loopbackParams { dynamic_cast<const audio_stream_params::LoopbackAudioStreamParams&>(audioStreamParams) };

        m_inputAudioBuffer = audio_buffer::makeAudioBuffer<float>(loopbackParams.m_numberOfLoopbackChannels, loopbackParams.m_bufferLength);

        if (not assignDeviceId(loopbackParams.m_loopbackDeviceId, "Loopback", loopbackDeviceId))
            return false;

        deviceConfig.capture.pDeviceID = &loopbackDeviceId;

        deviceConfig.capture.format    = audio_format::toMaFormat(loopbackParams.m_format).value();
        deviceConfig.capture.channels  = loopbackParams.m_numberOfLoopbackChannels;
        deviceConfig.capture.shareMode = ma_share_mode_shared;
        deviceConfig.deviceType        = ma_device_type_loopback;
    } catch ([[maybe_unused]] const std::bad_cast& e) {}

    if (const auto deviceInitResult { ma_device_init(&deviceConfig, &m_device) }; deviceInitResult != MA_SUCCESS) {
        return false;
    }

    // Windows gives a loopback stream no audio while nothing plays on its device: a recording would skip the silence,
    // and miniaudio would hand out the last frames before it only when something plays again. Playing silence on the
    // device keeps the audio coming
    if (deviceConfig.deviceType == ma_device_type_loopback) {
        // In the format of the device, so that nothing is converted
        ma_device_config silenceConfig { ma_device_config_init(ma_device_type_playback) };

        silenceConfig.pContext           = &m_context;
        silenceConfig.playback.pDeviceID = &loopbackDeviceId;
        silenceConfig.playback.shareMode = ma_share_mode_shared;
        // miniaudio fills the output with silence before calling it
        silenceConfig.dataCallback       = [] (ma_device*, void*, const void*, ma_uint32) {};

        if (ma_device_init(&silenceConfig, &m_loopbackSilenceDevice) != MA_SUCCESS) {
            // Nothing stays open when opening fails
            ma_device_uninit(&m_device);
            return false;
        }
    }

    m_audioCallback = audioCallback;
    return true;
}

auto MiniaudioLibraryWrapper::closeStream() -> void {
    ma_device_uninit(&m_device);
    ma_device_uninit(&m_loopbackSilenceDevice);
}

auto MiniaudioLibraryWrapper::startStream() -> bool {
    const auto isLoopback { ma_device_get_type(&m_device) == ma_device_type_loopback };

    // The silence goes first, so that the loopback audio comes from the start
    if (isLoopback and ma_device_start(&m_loopbackSilenceDevice) != MA_SUCCESS) {
        return false;
    }

    if (ma_device_start(&m_device) != MA_SUCCESS) {
        // Nothing keeps playing when starting fails
        if (isLoopback) {
            std::ignore = ma_device_stop(&m_loopbackSilenceDevice);
        }

        return false;
    }

    return true;
}

auto MiniaudioLibraryWrapper::stopStream() -> bool {
    const auto isStopped { ma_device_stop(&m_device) == MA_SUCCESS };
    auto isSilenceDeviceStopped { true };

    if (ma_device_get_type(&m_device) == ma_device_type_loopback) {
        isSilenceDeviceStopped = ma_device_stop(&m_loopbackSilenceDevice) == MA_SUCCESS;
    }

    return isStopped and isSilenceDeviceStopped;
}

auto MiniaudioLibraryWrapper::isStreamOpen() const -> bool {
    return ma_device_get_status(&m_device) != ma_device_status_uninitialized;
}

auto MiniaudioLibraryWrapper::isStreamRunning() const -> bool {
    const auto deviceState { ma_device_get_status(&m_device) };
    return deviceState == ma_device_status_started or deviceState == ma_device_status_starting;
}

auto MiniaudioLibraryWrapper::miniaudioLogCallback(void* userData, const ma_uint32 miniaudioLogLevel, const char* logMessage) -> void {
    auto convertedLogLevel { logger::LogLevel::Debug };

    switch (miniaudioLogLevel) {
        case MA_LOG_LEVEL_DEBUG:    convertedLogLevel = logger::LogLevel::Debug;    break;
        case MA_LOG_LEVEL_INFO:     convertedLogLevel = logger::LogLevel::Info;     break;
        case MA_LOG_LEVEL_WARNING:  convertedLogLevel = logger::LogLevel::Warning;  break;
        case MA_LOG_LEVEL_ERROR:    convertedLogLevel = logger::LogLevel::Error;    break;
        default: break;
    }

    static_cast<MiniaudioLibraryWrapper*>(userData)->m_logCallback(logger::makeLogEntry(convertedLogLevel, "Miniaudio", logMessage));
}

auto MiniaudioLibraryWrapper::miniaudioAudioCallback(ma_device* device, void* outputBuffer, const void* inputBuffer, ma_uint32 frameCount) -> void {
    const auto miniaudio { static_cast<MiniaudioLibraryWrapper*>(device->pUserData) };

    miniaudio->m_inputAudioBuffer->copyFromRawBuffer(static_cast<const float*>(inputBuffer), device->capture.channels, frameCount);
    miniaudio->m_outputAudioBuffer->clear();

    if (device->type == ma_device_type_loopback)
        miniaudio->m_audioCallback(*miniaudio->m_outputAudioBuffer, *miniaudio->m_inputAudioBuffer);
    else
        miniaudio->m_audioCallback(*miniaudio->m_inputAudioBuffer, *miniaudio->m_outputAudioBuffer);

    miniaudio->m_outputAudioBuffer->writeToRawBuffer(static_cast<float*>(outputBuffer), device->playback.channels, frameCount);
}

template<>
auto makeAudioLibraryWrapper<MiniaudioLibraryWrapper>(const LogCallback& logCallback, audio_driver::AudioDriver audioDriver) -> std::expected<std::unique_ptr<AudioLibraryWrapper>, std::string> {
    auto errorMessage { std::string { "Miniaudio library wrapper creation error:" } };

    if (const auto api { toBackend(audioDriver) }; not api.has_value()) {
        return std::unexpected { std::format("{} {}", errorMessage, api.error())};
    }

    std::unique_ptr<MiniaudioLibraryWrapper> miniaudioLibraryWrapper { nullptr };

    try {
        miniaudioLibraryWrapper = std::make_unique<MiniaudioLibraryWrapper>(logCallback, audioDriver);
    } catch (const std::exception& e) {
        return std::unexpected { std::format("{} {}", errorMessage, e.what()) };
    }

    return miniaudioLibraryWrapper;
}

}