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
module asio_library_wrapper;

import logger;

namespace audio_engine::audio_library_wrapper {

namespace {

// The wrapper whose stream is open, which the ASIO callbacks work for. They carry no user data, so the process runs one
// ASIO stream at a time
std::atomic<AsioLibraryWrapper*> streamOwner { nullptr };

// Set while a buffer switch runs: some drivers call again before the previous one has returned, and closeStream() waits for
// it. Outside the wrapper, which a late switch would otherwise reach once it's gone
std::atomic<bool> inBufferSwitch { false };

// How many message callbacks run, for closeStream() to wait for them as well: drivers may send messages from several threads
std::atomic<unsigned int> runningMessages { 0 };

// The sample rates a probe asks the drivers about
constexpr std::array<audio_device::SampleRate_t, 13> kProbedSampleRates {
    8000, 11025, 16000, 22050, 32000, 44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000
};

struct RegisteredDriver final {
    std::string m_name;
    CLSID m_clsid;
};

// The buffers a stream asks of its driver, one per channel and the inputs first, with the type of their samples
struct DriverChannels final {
    std::vector<ASIOBufferInfo> m_bufferInfos;
    std::vector<ASIOSampleType> m_sampleTypes;
};

auto asioErrorText(const ASIOError error) -> std::string {
    switch (error) {
        case ASE_OK:               return "no error";
        case ASE_SUCCESS:          return "success";
        case ASE_NotPresent:       return "hardware input or output is not present or available";
        case ASE_HWMalfunction:    return "hardware is malfunctioning";
        case ASE_InvalidParameter: return "invalid parameter";
        case ASE_InvalidMode:      return "hardware is in a bad mode or used in a bad mode";
        case ASE_SPNotAdvancing:   return "hardware is not running";
        case ASE_NoClock:          return "sample clock or rate can not be determined or is not present";
        case ASE_NoMemory:         return "not enough memory";
        default:                   return std::format("unknown error {}", error);
    }
}

// Bytes per sample of the sample types the wrapper converts, 0 for the others: DSD, and the big-endian types, which no
// Windows driver uses
auto sampleSize(const ASIOSampleType type) -> std::size_t {
    switch (type) {
        case ASIOSTInt16LSB:   return 2;
        case ASIOSTInt24LSB:   return 3;
        case ASIOSTInt32LSB:
        case ASIOSTInt32LSB16:
        case ASIOSTInt32LSB18:
        case ASIOSTInt32LSB20:
        case ASIOSTInt32LSB24:
        case ASIOSTFloat32LSB: return 4;
        case ASIOSTFloat64LSB: return 8;
        default:               return 0;
    }
}

auto sampleTypeName(const ASIOSampleType type) -> std::string {
    switch (type) {
        case ASIOSTInt16LSB:   return "Int16LSB";
        case ASIOSTInt24LSB:   return "Int24LSB";
        case ASIOSTInt32LSB:   return "Int32LSB";
        case ASIOSTInt32LSB16: return "Int32LSB16";
        case ASIOSTInt32LSB18: return "Int32LSB18";
        case ASIOSTInt32LSB20: return "Int32LSB20";
        case ASIOSTInt32LSB24: return "Int32LSB24";
        case ASIOSTFloat32LSB: return "Float32LSB";
        case ASIOSTFloat64LSB: return "Float64LSB";
        default:               return std::format("{}", type);
    }
}

// The format reported for the devices of a driver. Float64 and the 32-bit types that use 16 to 24 bits of their samples
// are converted like the others, but have no AudioFormat equivalent
auto toAudioFormat(const ASIOSampleType type) -> audio_format::AudioFormat {
    switch (type) {
        case ASIOSTInt16LSB:   return audio_format::AudioFormat::SignedInt16;
        case ASIOSTInt24LSB:   return audio_format::AudioFormat::SignedInt24;
        case ASIOSTInt32LSB:   return audio_format::AudioFormat::SignedInt32;
        case ASIOSTFloat32LSB: return audio_format::AudioFormat::Float32;
        default:               return audio_format::AudioFormat::Unknown;
    }
}

// Full scale of the integer sample types. The samples of ASIOSTInt32LSB16 to ASIOSTInt32LSB24 take 32 bits but only use
// their 16 to 24 low ones
auto fullScale(const ASIOSampleType type) -> double {
    switch (type) {
        case ASIOSTInt16LSB:
        case ASIOSTInt32LSB16: return 32768.0;        // 2^15
        case ASIOSTInt32LSB18: return 131072.0;       // 2^17
        case ASIOSTInt32LSB20: return 524288.0;       // 2^19
        case ASIOSTInt24LSB:
        case ASIOSTInt32LSB24: return 8388608.0;      // 2^23
        default:               return 2147483648.0;   // 2^31
    }
}

// The bits above the sample in the 32-bit word of the ASIOSTInt32LSB16 to ASIOSTInt32LSB24 types
auto paddingBits(const ASIOSampleType type) -> int {
    switch (type) {
        case ASIOSTInt32LSB16: return 16;
        case ASIOSTInt32LSB18: return 14;
        case ASIOSTInt32LSB20: return 12;
        case ASIOSTInt32LSB24: return 8;
        default:               return 0;
    }
}

// Scales a float sample to the integers of a sample type, scale being its full scale, and clips it. Scaling by the full
// scale, as readSamples() does, gives integers that went through float back unchanged. NaN, which lrint() turns into the
// most negative value on x86, becomes silence
auto toInteger(const float sample, const double scale) -> std::int32_t {
    if (std::isnan(sample))
        return 0;

    return static_cast<std::int32_t>(std::lrint(std::clamp(static_cast<double>(sample) * scale, -scale, scale - 1.0)));
}

// Converts destination.size() samples of a device buffer to float, starting at sample offset
auto readSamples(const void* const deviceBuffer, const ASIOSampleType type, const std::size_t offset, const std::span<float> destination) -> void {
    const auto size { sampleSize(type) };
    const auto* source { static_cast<const std::byte*>(deviceBuffer) + offset * size };
    const auto scale { static_cast<float>(1.0 / fullScale(type)) };

    switch (type) {
        case ASIOSTFloat32LSB:
            std::memcpy(destination.data(), source, destination.size_bytes());
            break;

        case ASIOSTFloat64LSB:
            for (auto& sample : destination) {
                auto value { 0.0 };
                std::memcpy(&value, source, sizeof value);
                sample = static_cast<float>(value);
                source += size;
            }
            break;

        case ASIOSTInt16LSB:
            for (auto& sample : destination) {
                auto value { std::int16_t { 0 } };
                std::memcpy(&value, source, sizeof value);
                sample = static_cast<float>(value) * scale;
                source += size;
            }
            break;

        // Packed in 3 bytes, which go to the top of a 32-bit integer: shifting it back down extends the sign
        case ASIOSTInt24LSB:
            for (auto& sample : destination) {
                const auto bits { std::to_integer<std::uint32_t>(source[0]) << 8
                                | std::to_integer<std::uint32_t>(source[1]) << 16
                                | std::to_integer<std::uint32_t>(source[2]) << 24 };
                sample = static_cast<float>(static_cast<std::int32_t>(bits) >> 8) * scale;
                source += size;
            }
            break;

        // Drivers fill the bits above a 16 to 24 bit sample with copies of its sign or with zeros. Shifting the sample to
        // the top and back down gives copies of the sign either way. A no-op for ASIOSTInt32LSB
        case ASIOSTInt32LSB:
        case ASIOSTInt32LSB16:
        case ASIOSTInt32LSB18:
        case ASIOSTInt32LSB20:
        case ASIOSTInt32LSB24: {
            const auto padding { paddingBits(type) };

            for (auto& sample : destination) {
                auto bits { std::uint32_t { 0 } };
                std::memcpy(&bits, source, sizeof bits);
                sample = static_cast<float>(static_cast<std::int32_t>(bits << padding) >> padding) * scale;
                source += size;
            }
            break;
        }

        // Never opened
        default:
            break;
    }
}

// Converts float samples into a device buffer, starting at sample offset. Integer samples are clipped
auto writeSamples(const std::span<const float> source, const ASIOSampleType type, void* const deviceBuffer, const std::size_t offset) -> void {
    const auto size { sampleSize(type) };
    auto* destination { static_cast<std::byte*>(deviceBuffer) + offset * size };
    const auto scale { fullScale(type) };

    switch (type) {
        case ASIOSTFloat32LSB:
            std::memcpy(destination, source.data(), source.size_bytes());
            break;

        case ASIOSTFloat64LSB:
            for (const auto sample : source) {
                const auto value { static_cast<double>(sample) };
                std::memcpy(destination, &value, sizeof value);
                destination += size;
            }
            break;

        case ASIOSTInt16LSB:
            for (const auto sample : source) {
                const auto value { static_cast<std::int16_t>(toInteger(sample, scale)) };
                std::memcpy(destination, &value, sizeof value);
                destination += size;
            }
            break;

        case ASIOSTInt24LSB:
            for (const auto sample : source) {
                const auto value { toInteger(sample, scale) };
                destination[0] = static_cast<std::byte>(value);
                destination[1] = static_cast<std::byte>(value >> 8);
                destination[2] = static_cast<std::byte>(value >> 16);
                destination += size;
            }
            break;

        case ASIOSTInt32LSB:
        case ASIOSTInt32LSB16:
        case ASIOSTInt32LSB18:
        case ASIOSTInt32LSB20:
        case ASIOSTInt32LSB24:
            for (const auto sample : source) {
                const auto value { toInteger(sample, scale) };
                std::memcpy(destination, &value, sizeof value);
                destination += size;
            }
            break;

        // Never opened
        default:
            break;
    }
}

// Drivers that measure their clock, e.g. when they follow an external one, can report a rate a fraction of a hertz off
auto isSampleRate(const ASIOSampleRate driverRate, const audio_device::SampleRate_t sampleRate) -> bool {
    return std::abs(driverRate - static_cast<ASIOSampleRate>(sampleRate)) < 0.5;
}

// Probing loads every driver. Why it leaves one out, as PortAudio does; nothing for the others
auto probeSkipReason(const std::string_view driverName) -> std::optional<std::string_view> {
    if (driverName == "ASIO DirectX Full Duplex Driver" or driverName == "ASIO Multimedia Driver"
        or driverName.starts_with("Premiere") or driverName.starts_with("Adobe"))
        return "it wraps other drivers and is known to misbehave when probed";

    if (driverName == "ASIO Digidesign Driver" and IsDebuggerPresent() != FALSE)
        return "its copy protection ends the process while a debugger is attached";

    return std::nullopt;
}

// Clears a flag when it goes out of scope, also when an exception passes through
struct FlagClearer final {
    std::atomic<bool>& m_flag;

    ~FlagClearer() {
        m_flag.store(false, std::memory_order_release);
    }
};

// Windows strings are UTF-16, the program's are UTF-8
auto toUtf8(const std::wstring_view text) -> std::string {
    if (text.empty())
        return {};

    const auto textLength { static_cast<int>(text.size()) };
    const auto length { WideCharToMultiByte(CP_UTF8, 0, text.data(), textLength, nullptr, 0, nullptr, nullptr) };

    if (length <= 0)
        return {};

    std::string utf8(static_cast<std::size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), textLength, utf8.data(), length, nullptr, nullptr);
    return utf8;
}

// Drivers write their name and their error messages in the ANSI code page
auto ansiToUtf8(const char* const text) -> std::string {
    const auto length { MultiByteToWideChar(CP_ACP, 0, text, -1, nullptr, 0) };

    // The terminating null included
    if (length <= 1)
        return {};

    std::wstring wide(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_ACP, 0, text, -1, wide.data(), length);
    wide.resize(static_cast<std::size_t>(length - 1));
    return toUtf8(wide);
}

auto readRegistryString(const HKEY key, const wchar_t* const subKey, const wchar_t* const valueName) -> std::optional<std::wstring> {
    // In bytes, terminating null included
    DWORD size { 0 };

    if (RegGetValueW(key, subKey, valueName, RRF_RT_REG_SZ, nullptr, nullptr, &size) != ERROR_SUCCESS)
        return std::nullopt;

    std::wstring value(size / sizeof(wchar_t), L'\0');
    size = static_cast<DWORD>(value.size() * sizeof(wchar_t));

    if (RegGetValueW(key, subKey, valueName, RRF_RT_REG_SZ, nullptr, value.data(), &size) != ERROR_SUCCESS)
        return std::nullopt;

    value.resize(std::wcslen(value.c_str()));
    return value;
}

// Drivers register a key each under HKEY_LOCAL_MACHINE\SOFTWARE\ASIO, with the CLSID of their COM class and the name hosts
// show (Description, or the key's name without it). A 64-bit program sees the 64-bit drivers, the only ones it can load
auto registeredDrivers() -> std::vector<std::expected<RegisteredDriver, std::string>> {
    std::vector<std::expected<RegisteredDriver, std::string>> drivers {};
    HKEY asioKey { nullptr };

    // No key, no driver installed
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\ASIO", 0, KEY_READ, &asioKey) != ERROR_SUCCESS)
        return drivers;

    // Key names have at most 255 characters
    std::array<wchar_t, 256> keyName {};

    for (DWORD index { 0 }; ; ++index) {
        auto keyNameLength { static_cast<DWORD>(keyName.size()) };

        if (const auto result { RegEnumKeyExW(asioKey, index, keyName.data(), &keyNameLength, nullptr, nullptr, nullptr, nullptr) }; result != ERROR_SUCCESS) {
            if (result != ERROR_NO_MORE_ITEMS)
                drivers.emplace_back(std::unexpected { std::format("Can not list the ASIO drivers: registry error {}", result) });

            break;
        }

        const auto keyNameUtf8 { toUtf8(std::wstring_view { keyName.data(), keyNameLength }) };
        const auto clsidText { readRegistryString(asioKey, keyName.data(), L"CLSID") };
        CLSID clsid {};

        if (not clsidText.has_value() or FAILED(CLSIDFromString(clsidText->c_str(), &clsid))) {
            drivers.emplace_back(std::unexpected { std::format("Skipping ASIO driver {}: its CLSID can not be read", keyNameUtf8) });
            continue;
        }

        const auto description { readRegistryString(asioKey, keyName.data(), L"Description") };

        drivers.emplace_back(RegisteredDriver { .m_name = description.has_value() and not description->empty() ? toUtf8(description.value()) : keyNameUtf8,
                                                .m_clsid = clsid });
    }

    RegCloseKey(asioKey);
    return drivers;
}

// Loads the driver of a COM class and initializes it
auto loadDriver(const CLSID& clsid) -> std::expected<AsioDriver, std::string> {
    IASIO* driver { nullptr };

    // ASIO has no interface id: a driver answers to its class id
    if (const auto result { CoCreateInstance(clsid, nullptr, CLSCTX_INPROC_SERVER, clsid, reinterpret_cast<void**>(&driver)) }; FAILED(result))
        return std::unexpected { std::format("can not create its COM object (HRESULT {:#010x})", static_cast<std::uint32_t>(result)) };

    AsioDriver asioDriver { driver };

    // Drivers want the handle of a window, which some use as the parent of their dialogs
    if (asioDriver->init(GetDesktopWindow()) == ASIOFalse) {
        // At most 124 characters: the rest of the room is against drivers that write more
        std::array<char, 256> message {};
        asioDriver->getErrorMessage(message.data());

        return std::unexpected { std::format("its initialization failed: {}", ansiToUtf8(message.data())) };
    }

    return asioDriver;
}

// Loads a driver to learn its devices: an output and an input device, which share the driver's id
auto probeDriver(const RegisteredDriver& registeredDriver, const audio_device::DeviceId& deviceId) -> std::expected<std::vector<audio_device::AudioDevice>, std::string> {
    const auto driverResult { loadDriver(registeredDriver.m_clsid) };

    if (not driverResult.has_value())
        return std::unexpected { driverResult.error() };

    auto& driver { *driverResult.value() };
    long inputChannels { 0 };
    long outputChannels { 0 };

    if (const auto result { driver.getChannels(&inputChannels, &outputChannels) }; result != ASE_OK)
        return std::unexpected { std::format("can not get its channels: {}", asioErrorText(result)) };

    std::vector<audio_device::SampleRate_t> sampleRates {};
    std::ranges::copy_if(kProbedSampleRates, std::back_inserter(sampleRates), [&driver] (const audio_device::SampleRate_t rate) {
        return driver.canSampleRate(static_cast<ASIOSampleRate>(rate)) == ASE_OK;
    });

    // A driver that supports none of them is taken at the rate it runs at
    if (sampleRates.empty()) {
        if (ASIOSampleRate currentRate { 0.0 }; driver.getSampleRate(&currentRate) == ASE_OK and currentRate >= 1.0)
            sampleRates.push_back(static_cast<audio_device::SampleRate_t>(std::lround(currentRate)));
        else
            return std::unexpected { std::string { "it reports no sample rate" } };
    }

    const auto [minSampleRate, maxSampleRate] { std::ranges::minmax(sampleRates) };
    std::vector<audio_device::AudioDevice> devices {};

    for (const auto& [type, channels] : { std::pair { audio_device::AudioDeviceType::Output, outputChannels },
                                          std::pair { audio_device::AudioDeviceType::Input, inputChannels } }) {
        if (channels <= 0)
            continue;

        // The device's format is the sample type of its first channel
        const auto isInput { type == audio_device::AudioDeviceType::Input };
        ASIOChannelInfo channelInfo {};
        channelInfo.channel = 0;
        channelInfo.isInput = static_cast<ASIOBool>(isInput ? ASIOTrue : ASIOFalse);

        if (const auto result { driver.getChannelInfo(&channelInfo) }; result != ASE_OK)
            return std::unexpected { std::format("can not get the sample type of its {}s: {}", isInput ? "input" : "output", asioErrorText(result)) };

        if (sampleSize(channelInfo.type) == 0)
            return std::unexpected { std::format("its {}s have sample type {}, which is not supported", isInput ? "input" : "output", sampleTypeName(channelInfo.type)) };

        auto deviceResult { audio_device::makeAudioDevice(deviceId, std::string { registeredDriver.m_name }, false, type,
                                                          { audio_device::NativeDataFormat { audio_device::Flags_t { 0 }, toAudioFormat(channelInfo.type),
                                                                                             audio_device::ChannelCount_t { 1 }, static_cast<audio_device::ChannelCount_t>(channels),
                                                                                             minSampleRate, maxSampleRate } }) };

        if (not deviceResult.has_value())
            return std::unexpected { deviceResult.error() };

        devices.push_back(*deviceResult.value());
    }

    return devices;
}

// A driver that already runs at sampleRate is left alone: one that follows an external clock may answer canSampleRate()
// with no clock even for that rate. Otherwise the rate is set and read back, because some drivers accept a rate and keep
// running at theirs
auto setDriverSampleRate(IASIO& driver, const audio_device::SampleRate_t sampleRate) -> std::expected<void, std::string> {
    const auto rate { static_cast<ASIOSampleRate>(sampleRate) };
    auto currentRate { ASIOSampleRate { 0.0 } };

    if (driver.getSampleRate(&currentRate) == ASE_OK and isSampleRate(currentRate, sampleRate))
        return {};

    if (const auto result { driver.canSampleRate(rate) }; result != ASE_OK)
        return std::unexpected { std::format("it does not support {} Hz: {}", sampleRate, asioErrorText(result)) };

    if (const auto result { driver.setSampleRate(rate) }; result != ASE_OK)
        return std::unexpected { std::format("can not set it to {} Hz: {}", sampleRate, asioErrorText(result)) };

    if (const auto result { driver.getSampleRate(&currentRate) }; result != ASE_OK)
        return std::unexpected { std::format("can not read its sample rate back: {}", asioErrorText(result)) };

    if (not isSampleRate(currentRate, sampleRate))
        return std::unexpected { std::format("it was set to {} Hz but runs at {} Hz", sampleRate, currentRate) };

    return {};
}

// Creates the driver's buffers and returns their size: the requested length when the driver takes it, its preferred size
// otherwise. Drivers take the sizes from minSize to maxSize in steps of granularity, or the powers of two between them
// when granularity is -1; many take only the size set in their control panel. Some read -1 as minSize times the powers of
// two, so a driver can refuse a requested length that looks right: the preferred size is tried then
auto createDriverBuffers(IASIO& driver, std::vector<ASIOBufferInfo>& bufferInfos, const audio_stream_params::BufferLength_t requestedLength,
                         ASIOCallbacks& callbacks) -> std::expected<long, std::string> {
    long minSize { 0 };
    long maxSize { 0 };
    long preferredSize { 0 };
    long granularity { 0 };

    if (const auto result { driver.getBufferSize(&minSize, &maxSize, &preferredSize, &granularity) }; result != ASE_OK)
        return std::unexpected { std::format("can not get its buffer sizes: {}", asioErrorText(result)) };

    const auto channelCount { static_cast<long>(bufferInfos.size()) };
    const auto requested { static_cast<long>(requestedLength) };
    const auto isAccepted { requested >= minSize and requested <= maxSize
                            and (granularity == -1 ? std::has_single_bit(static_cast<unsigned long>(requested))
                                                   : granularity > 0 and (requested - minSize) % granularity == 0) };

    if (isAccepted and requested != preferredSize) {
        if (driver.createBuffers(bufferInfos.data(), channelCount, requested, &callbacks) == ASE_OK)
            return requested;

        // In case the refused attempt left something behind
        std::ignore = driver.disposeBuffers();
    }

    if (preferredSize <= 0)
        return std::unexpected { std::format("its preferred buffer size is {} frames", preferredSize) };

    if (const auto result { driver.createBuffers(bufferInfos.data(), channelCount, preferredSize, &callbacks) }; result != ASE_OK)
        return std::unexpected { std::format("can not create its buffers of {} frames: {}", preferredSize, asioErrorText(result)) };

    return preferredSize;
}

auto driverChannels(IASIO& driver, const audio_device::ChannelCount_t inputChannels, const audio_device::ChannelCount_t outputChannels)
                -> std::expected<DriverChannels, std::string> {
    long driverInputs { 0 };
    long driverOutputs { 0 };

    if (const auto result { driver.getChannels(&driverInputs, &driverOutputs) }; result != ASE_OK)
        return std::unexpected { std::format("can not get its channels: {}", asioErrorText(result)) };

    if (std::cmp_greater(inputChannels, driverInputs) or std::cmp_greater(outputChannels, driverOutputs))
        return std::unexpected { std::format("{} inputs and {} outputs requested, it has {} and {}", inputChannels, outputChannels, driverInputs, driverOutputs) };

    DriverChannels channels {};

    for (auto channel { audio_device::ChannelCount_t { 0 } }; channel < inputChannels + outputChannels; ++channel) {
        const auto isInput { channel < inputChannels };
        ASIOChannelInfo channelInfo {};
        channelInfo.channel = static_cast<long>(isInput ? channel : channel - inputChannels);
        channelInfo.isInput = static_cast<ASIOBool>(isInput ? ASIOTrue : ASIOFalse);

        if (const auto result { driver.getChannelInfo(&channelInfo) }; result != ASE_OK)
            return std::unexpected { std::format("can not get the sample type of {} {}: {}", isInput ? "input" : "output", channelInfo.channel, asioErrorText(result)) };

        if (sampleSize(channelInfo.type) == 0)
            return std::unexpected { std::format("{} {} has sample type {}, which is not supported", isInput ? "input" : "output", channelInfo.channel, sampleTypeName(channelInfo.type)) };

        channels.m_bufferInfos.push_back(ASIOBufferInfo { .isInput = channelInfo.isInput, .channelNum = channelInfo.channel, .buffers = { nullptr, nullptr } });
        channels.m_sampleTypes.push_back(channelInfo.type);
    }

    return channels;
}

}

AsioLibraryWrapper::AsioLibraryWrapper(const LogCallback& logCallback, const audio_driver::AudioDriver audioDriver, BackendEvents& backendEvents)
 :  AudioLibraryWrapper { logCallback, backendEvents } {

    // Every other driver comes from miniaudio
    if (audioDriver != audio_driver::AudioDriver::Asio) {
        throw std::runtime_error { "The ASIO wrapper only supports the ASIO driver" };
    }

    // ASIO drivers are COM objects that live in a single-threaded apartment
    if (const auto result { CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED) }; FAILED(result)) {
        throw std::runtime_error { result == RPC_E_CHANGED_MODE
            ? std::string { "ASIO needs a single-threaded COM apartment, but this thread is in the multithreaded one" }
            : std::format("Can not initialize COM (HRESULT {:#010x})", static_cast<std::uint32_t>(result)) };
    }
}

AsioLibraryWrapper::~AsioLibraryWrapper() {
    closeStream();

    // Balances the constructor's CoInitializeEx()
    CoUninitialize();
}

auto AsioLibraryWrapper::probeDevices() -> std::expected<std::vector<std::unique_ptr<const audio_device::AudioDevice>>, std::string> {
    if (m_driver != nullptr or streamOwner.load(std::memory_order_acquire) != nullptr) {
        // ASIO keeps a single driver loaded and probing loads every driver's DLL:
        // do not load drivers while a stream is open, reuse the last probe instead.
        logMessage(logger::LogLevel::Info, "A stream is open: returning the devices found by the last probe");
    } else {
        refreshDeviceCache();
    }

    std::vector<std::unique_ptr<const audio_device::AudioDevice>> deviceList {};

    for (const auto& device : m_deviceCache) {
        deviceList.emplace_back(std::make_unique<const audio_device::AudioDevice>(device));
    }

    return deviceList;
}

auto AsioLibraryWrapper::audioDriver() const -> std::expected<audio_driver::AudioDriver, std::string> {
    return audio_driver::AudioDriver::Asio;
}

auto AsioLibraryWrapper::openStream(const audio_stream_params::AudioStreamParams& audioStreamParams, const AudioCallback& audioCallback) -> bool {
    if (m_driver != nullptr) {
        logMessage(logger::LogLevel::Error, "A stream is already open");
        return false;
    }

    // The callbacks serve one wrapper at a time
    if (streamOwner.load(std::memory_order_acquire) != nullptr) {
        logMessage(logger::LogLevel::Error, "Another wrapper has an ASIO stream open");
        return false;
    }

    // The audio buffers are float: the wrapper converts from the driver's sample types
    if (audioStreamParams.m_format != audio_format::AudioFormat::Float32) {
        logMessage(logger::LogLevel::Error, "ASIO streams must use the 32-bit float format");
        return false;
    }

    if (audioStreamParams.m_bufferLength == 0) {
        logMessage(logger::LogLevel::Error, "Buffer length must be greater than zero");
        return false;
    }

    const auto driverId { streamDriverId(audioStreamParams) };

    if (not driverId.has_value())
        return false;

    // A driver that fails to open is loaded again by the next probe: its settings may have changed since it was probed
    const auto fail { [this, deviceId = audio_device::DeviceId { driverId.value() }](const std::string& error) -> bool {
        std::erase_if(m_deviceCache, [&deviceId](const audio_device::AudioDevice& device) { return device.m_deviceId == deviceId; });
        logMessage(logger::LogLevel::Error, std::format("Can not open the ASIO driver: {}", error));
        return false;
    } };

    auto driverResult { loadDriver(std::bit_cast<CLSID>(driverId->m_clsid)) };

    if (not driverResult.has_value())
        return fail(driverResult.error());

    auto driver { std::move(driverResult).value() };
    const auto inputChannels { audioStreamParams.inputChannelCount() };
    const auto outputChannels { audioStreamParams.outputChannelCount() };

    if (const auto rateResult { setDriverSampleRate(*driver, audioStreamParams.m_sampleRate) }; not rateResult.has_value())
        return fail(rateResult.error());

    auto channelsResult { driverChannels(*driver, inputChannels, outputChannels) };

    if (not channelsResult.has_value())
        return fail(channelsResult.error());

    auto& [bufferInfos, sampleTypes] { channelsResult.value() };

    // ASIO always uses two buffers, so the period size (m_periodSize) does not apply.
    // The driver may send messages from createBuffers() on
    streamOwner.store(this, std::memory_order_release);

    const auto periodResult { createDriverBuffers(*driver, bufferInfos, audioStreamParams.m_bufferLength, m_asioCallbacks) };

    if (not periodResult.has_value()) {
        streamOwner.store(nullptr, std::memory_order_release);
        return fail(periodResult.error());
    }

    m_driver        = std::move(driver);
    m_bufferInfos   = std::move(bufferInfos);
    m_sampleTypes   = std::move(sampleTypes);
    m_inputChannels = inputChannels;

    // Drivers that support outputReady() report the lower output latency it brings only once it has been called, and the
    // SDK expects hosts to try it before streaming. Hence this first call, before getLatencies()
    std::ignore = m_driver->outputReady();

    setupStaging(audioStreamParams.m_bufferLength, static_cast<audio_stream_params::BufferLength_t>(periodResult.value()), inputChannels, outputChannels);

    long inputLatency { 0 };
    long outputLatency { 0 };
    std::ignore = m_driver->getLatencies(&inputLatency, &outputLatency);

    // At most 32 characters: the rest of the room is against drivers that write more
    std::array<char, 128> driverName {};
    m_driver->getDriverName(driverName.data());

    logMessage(logger::LogLevel::Info, std::format("Opened {} at {} Hz with {} inputs and {} outputs ({} samples), {}-frame buffers, {} frames of input and {} of output latency",
                                                   ansiToUtf8(driverName.data()), audioStreamParams.m_sampleRate, inputChannels, outputChannels,
                                                   sampleTypeName(m_sampleTypes.front()), m_devicePeriod, inputLatency, outputLatency));

    m_audioCallback = audioCallback;
    return true;
}

auto AsioLibraryWrapper::closeStream() -> void {
    if (m_driver == nullptr)
        return;

    // After stop() the driver makes no more buffer switches
    if (m_isStreamRunning)
        std::ignore = stopStream();

    // Callbacks from here on, which a driver that failed to stop could still make, reach no wrapper. One still running is
    // waited for, as the buffers go below, and the wrapper may go next: each tells it runs before it reads the owner, so
    // either it finds none or this sees it
    streamOwner.store(nullptr, std::memory_order_seq_cst);

    while (inBufferSwitch.load(std::memory_order_seq_cst) or runningMessages.load(std::memory_order_seq_cst) != 0)
        std::this_thread::yield();

    if (const auto result { m_driver->disposeBuffers() }; result != ASE_OK)
        logMessage(logger::LogLevel::Warning, std::format("Can not dispose of the driver's buffers: {}", asioErrorText(result)));

    m_driver.reset();

    m_bufferInfos.clear();
    m_sampleTypes.clear();
    m_isStreamRunning = false;
}

auto AsioLibraryWrapper::startStream() -> bool {
    // Never touch the block state while the audio thread may be running
    if (m_driver == nullptr or m_isStreamRunning)
        return false;

    // Restart from a clean block boundary: a previous stop may have left a partial block behind
    m_blockPosition = 0;
    inBufferSwitch.store(false, std::memory_order_relaxed);
    m_inputAudioBuffer->clear();
    m_outputAudioBuffer->clear();

    // Both halves of the output buffers start silent: the driver may play one before a buffer switch fills it.
    // Zero bytes are silence in every sample type the wrapper converts
    for (auto channel { std::size_t { m_inputChannels } }; channel < m_bufferInfos.size(); ++channel) {
        for (auto* const buffer : m_bufferInfos[channel].buffers) {
            if (buffer != nullptr)
                std::memset(buffer, 0, m_devicePeriod * sampleSize(m_sampleTypes[channel]));
        }
    }

    if (const auto result { m_driver->start() }; result != ASE_OK) {
        logMessage(logger::LogLevel::Error, std::format("Can not start the driver: {}", asioErrorText(result)));
        return false;
    }

    m_isStreamRunning = true;
    return true;
}

auto AsioLibraryWrapper::stopStream() -> bool {
    if (m_driver == nullptr)
        return false;

    if (not m_isStreamRunning)
        return true;

    if (const auto result { m_driver->stop() }; result != ASE_OK) {
        logMessage(logger::LogLevel::Error, std::format("Can not stop the driver: {}", asioErrorText(result)));
        return false;
    }

    m_isStreamRunning = false;
    return true;
}

auto AsioLibraryWrapper::isStreamOpen() const -> bool {
    return m_driver != nullptr;
}

auto AsioLibraryWrapper::isStreamRunning() const -> bool {
    return m_isStreamRunning;
}

auto AsioLibraryWrapper::asioBufferSwitch(const long bufferIndex, [[maybe_unused]] const ASIOBool directProcess) -> void {
    // ASIO numbers the halves of its double buffers 0 and 1
    if (bufferIndex != 0 and bufferIndex != 1)
        return;

    // Some drivers call again before the previous buffer switch has returned, as PortAudio found. The late one is skipped
    // rather than running two at once over the block staging
    if (inBufferSwitch.exchange(true, std::memory_order_seq_cst))
        return;

    // Cleared even if the audio callback throws: a driver that catches the exception would otherwise see every later
    // buffer switch skipped
    const FlagClearer inBufferSwitchClearer { .m_flag = inBufferSwitch };

    // Read once the flag is set, as closeStream() clears the owner before it reads the flag: either this switch finds no
    // owner, or the close waits for it to return before the buffers go
    auto* const owner { streamOwner.load(std::memory_order_seq_cst) };

    if (owner == nullptr)
        return;

    owner->processDeviceBuffers(static_cast<std::size_t>(bufferIndex));
}

// Called instead of asioBufferSwitch() by the drivers whose host accepts kAsioSupportsTimeInfo. This one declines it, but
// some drivers call it anyway
auto AsioLibraryWrapper::asioBufferSwitchTimeInfo([[maybe_unused]] ASIOTime* const timeInfo, const long bufferIndex, const ASIOBool directProcess) -> ASIOTime* {
    asioBufferSwitch(bufferIndex, directProcess);
    return nullptr;
}

// Also with 0 Hz, when the driver lost its clock: the stream must be reopened either way
auto AsioLibraryWrapper::asioSampleRateDidChange([[maybe_unused]] const ASIOSampleRate sampleRate) -> void {
    raiseForStreamOwner(BackendEvent::SettingsChanged);
}

auto AsioLibraryWrapper::asioMessage(const long selector, const long value, [[maybe_unused]] void* const message, [[maybe_unused]] double* const opt) -> long {
    switch (selector) {
        // Which of the messages below the host handles. Not kAsioBufferSizeChange, which the SDK leaves unsupported:
        // drivers send kAsioResetRequest instead
        case kAsioSelectorSupported:
            return value == kAsioEngineVersion or value == kAsioResetRequest or value == kAsioResyncRequest
                   or value == kAsioLatenciesChanged or value == kAsioOverload ? 1 : 0;

        // The ASIO version of the host
        case kAsioEngineVersion:
            return 2;

        // E.g. the buffer size changed in the driver's control panel. Nothing changes until the stream is reopened
        case kAsioResetRequest:
            raiseForStreamOwner(BackendEvent::SettingsChanged);
            return 1;

        // Audio was lost: the driver went out of sync, or could not keep up
        case kAsioResyncRequest:
        case kAsioOverload:
            raiseForStreamOwner(BackendEvent::Dropout);
            return 1;

        case kAsioLatenciesChanged:
            raiseForStreamOwner(BackendEvent::LatenciesChanged);
            return 1;

        // No time info (asioBufferSwitch() is enough), no time code, nothing else
        default:
            return 0;
    }
}

// Drivers may send messages from the audio thread: counting them, reading the owner and raising an event take no lock and
// allocate nothing
auto AsioLibraryWrapper::raiseForStreamOwner(const BackendEvent event) -> void {
    // Counted before the owner is read, as closeStream() clears the owner before it reads the count: either this finds no
    // owner, or the close waits for it to return
    runningMessages.fetch_add(1, std::memory_order_seq_cst);

    if (const auto* const owner { streamOwner.load(std::memory_order_seq_cst) }; owner != nullptr)
        owner->m_backendEvents.raise(event);

    runningMessages.fetch_sub(1, std::memory_order_release);
}

auto AsioLibraryWrapper::refreshDeviceCache() -> void {
    std::vector<audio_device::AudioDevice> devices {};

    for (const auto& driver : registeredDrivers()) {
        if (not driver.has_value()) {
            logMessage(logger::LogLevel::Warning, driver.error());
            continue;
        }

        // Info, so that release logs say why a device is missing
        if (const auto skipReason { probeSkipReason(driver->m_name) }; skipReason.has_value()) {
            logMessage(logger::LogLevel::Info, std::format("Skipping ASIO driver {}: {}", driver->m_name, skipReason.value()));
            continue;
        }

        const auto deviceId { audio_device::DeviceId { audio_device::AsioDeviceId { std::bit_cast<std::array<std::byte, 16>>(driver->m_clsid) } } };

        // The name counts too: a driver can register under more than one name
        const auto isDriverDevice { [&deviceId, &driver] (const audio_device::AudioDevice& device) {
            return device.m_deviceId == deviceId and device.m_deviceName == driver->m_name;
        } };

        // Registered twice under the same name, a driver is listed once
        if (std::ranges::any_of(devices, isDriverDevice))
            continue;

        // A known driver is not loaded again
        const auto knownDevices { devices.size() };
        std::ranges::copy_if(m_deviceCache, std::back_inserter(devices), isDriverDevice);

        if (devices.size() > knownDevices)
            continue;

        // One broken driver must not hide the others, so problems are logged and the driver skipped
        // (unlike the miniaudio wrapper, which fails the whole probe).
        if (auto driverDevices { probeDriver(driver.value(), deviceId) }; driverDevices.has_value()) {
            std::ranges::move(driverDevices.value(), std::back_inserter(devices));
        } else {
            logMessage(logger::LogLevel::Warning, std::format("Skipping ASIO driver {}: {}", driver->m_name, driverDevices.error()));
        }
    }

    // ASIO has no default device: as RtAudio did, the first input and the first output are the defaults
    for (auto& device : devices) {
        device.m_isDefault = false;
    }

    for (const auto type : { audio_device::AudioDeviceType::Input, audio_device::AudioDeviceType::Output }) {
        if (const auto first { std::ranges::find(devices, type, &audio_device::AudioDevice::m_type) }; first != std::ranges::end(devices))
            first->m_isDefault = true;
    }

    m_deviceCache = std::move(devices);
}

// The driver of a stream's devices. Nothing, after logging why, when they come from another audio library or from two
// drivers, or for a loopback stream
auto AsioLibraryWrapper::streamDriverId(const audio_stream_params::AudioStreamParams& audioStreamParams) const -> std::optional<audio_device::AsioDeviceId> {
    const auto& inputParams { audioStreamParams.m_input };
    const auto& outputParams { audioStreamParams.m_output };

    // A loopback stream has neither: ASIO has no loopback
    if (not inputParams.has_value() and not outputParams.has_value()) {
        logMessage(logger::LogLevel::Error, "ASIO streams need input and/or output parameters: loopback is not supported");
        return std::nullopt;
    }

    // Device ids produced by another audio library can not be used here
    const auto toAsioDeviceId { [this](const audio_device::DeviceId& deviceId, const std::string_view role) -> std::optional<audio_device::AsioDeviceId> {
        const auto idResult { deviceId.id<audio_device::AsioDeviceId>() };

        if (not idResult.has_value()) {
            logMessage(logger::LogLevel::Error, std::format("{} device: {}", role, idResult.error()));
            return std::nullopt;
        }

        return idResult.value();
    } };

    std::optional<audio_device::AsioDeviceId> inputId {};
    std::optional<audio_device::AsioDeviceId> outputId {};

    if (inputParams.has_value()) {
        inputId = toAsioDeviceId(inputParams->m_deviceId, "Input");

        if (not inputId.has_value())
            return std::nullopt;
    }

    if (outputParams.has_value()) {
        outputId = toAsioDeviceId(outputParams->m_deviceId, "Output");

        if (not outputId.has_value())
            return std::nullopt;
    }

    // A process loads one ASIO driver, which serves both sides of a duplex stream
    if (inputId.has_value() and outputId.has_value() and inputId != outputId) {
        logMessage(logger::LogLevel::Error, "The input and output of an ASIO stream must be the same device");
        return std::nullopt;
    }

    return inputId.has_value() ? inputId : outputId;
}

// The driver's period is the requested block length or what the driver takes instead (e.g. 2048 requested, 512 granted).
// The audio buffers keep the block length: processDeviceBuffers() stages device frames into blocks of that size.
auto AsioLibraryWrapper::setupStaging(const audio_stream_params::BufferLength_t blockLength,
                                      const audio_stream_params::BufferLength_t devicePeriod,
                                      const audio_device::ChannelCount_t inputChannels,
                                      const audio_device::ChannelCount_t outputChannels) -> void {
    m_blockLength   = blockLength;
    m_blockPosition = 0;
    m_devicePeriod  = devicePeriod;

    // Period and block length divide each other: a block never ends in the middle of a device chunk,
    // so output can be read right after processing. Otherwise output runs in lockstep with input.
    m_alignedStaging = m_devicePeriod % m_blockLength == 0 or m_blockLength % m_devicePeriod == 0;

    if (m_devicePeriod % m_blockLength != 0) {
        const auto addedLatency { m_alignedStaging ? m_blockLength - m_devicePeriod : m_blockLength };

        logMessage(logger::LogLevel::Info, std::format("Driver period is {} frames and block length is {} frames: audio is buffered, adding {} frames of latency",
                                                       m_devicePeriod, m_blockLength, addedLatency));
    }

    m_inputAudioBuffer = audio_buffer::makeAudioBuffer<float>(inputChannels, m_blockLength);
    m_outputAudioBuffer = audio_buffer::makeAudioBuffer<float>(outputChannels, m_blockLength);
}

// The driver delivers m_devicePeriod frames per buffer switch, which may differ from the requested block length.
// Input frames are accumulated and m_audioCallback runs only when a full block is available.
// The device always gets a full period of output (silence until a block is produced).
auto AsioLibraryWrapper::processDeviceBuffers(const std::size_t bufferIndex) -> void {
    // Aligned: output is read right after processing, with the lowest possible latency
    // (none at all if the period is a multiple of the block length).
    // Unaligned: output is read in lockstep with input, which is always safe but costs one block.
    for (auto deviceOffset { 0u }; deviceOffset < m_devicePeriod; ) {
        const auto blockPosition { m_blockPosition };
        const auto frames { std::min(m_devicePeriod - deviceOffset, m_blockLength - blockPosition) };

        // Unaligned: play what the previous block produced at this same position
        if (not m_alignedStaging)
            copyBlockToDevice(bufferIndex, blockPosition, deviceOffset, frames);

        copyDeviceToBlock(bufferIndex, deviceOffset, blockPosition, frames);

        m_blockPosition += frames;

        if (m_blockPosition == m_blockLength) {
            m_blockPosition = 0;

            m_outputAudioBuffer->clear();
            m_audioCallback(*m_inputAudioBuffer, *m_outputAudioBuffer);
        }

        // Aligned: read from the position the input has just reached
        // (0 right after a block completes; silence until the first block has been produced)
        if (m_alignedStaging)
            copyBlockToDevice(bufferIndex, m_blockPosition, deviceOffset, frames);

        deviceOffset += frames;
    }

    // Lets the driver play the output now rather than at the next buffer switch. The SDK's sample host makes this call only
    // when its first one, at setup, returned ASE_OK. It is made every time here, as RtAudio does: RtAudio met drivers that
    // need it although the SDK says they must not, and the others just answer ASE_NotPresent
    std::ignore = m_driver->outputReady();
}

auto AsioLibraryWrapper::copyDeviceToBlock(const std::size_t bufferIndex,
                                           const audio_stream_params::BufferLength_t deviceOffset,
                                           const audio_stream_params::BufferLength_t blockPosition,
                                           const audio_stream_params::BufferLength_t frames) -> void {
    for (auto channel { audio_device::ChannelCount_t { 0 } }; channel < m_inputChannels; ++channel) {
        readSamples(m_bufferInfos[channel].buffers[bufferIndex], m_sampleTypes[channel], deviceOffset,
                    m_inputAudioBuffer->view(channel).m_leftMono.subspan(blockPosition, frames));
    }
}

auto AsioLibraryWrapper::copyBlockToDevice(const std::size_t bufferIndex,
                                           const audio_stream_params::BufferLength_t blockPosition,
                                           const audio_stream_params::BufferLength_t deviceOffset,
                                           const audio_stream_params::BufferLength_t frames) const -> void {
    for (auto channel { audio_device::ChannelCount_t { 0 } }; channel < m_outputAudioBuffer->numberOfChannels(); ++channel) {
        const auto deviceChannel { m_inputChannels + channel };

        writeSamples(m_outputAudioBuffer->view(channel).m_leftMono.subspan(blockPosition, frames), m_sampleTypes[deviceChannel],
                     m_bufferInfos[deviceChannel].buffers[bufferIndex], deviceOffset);
    }
}

auto AsioLibraryWrapper::logMessage(const logger::LogLevel level, const std::string& message) const -> void {
    m_logCallback(level, "ASIO", message);
}

template<>
auto makeAudioLibraryWrapper<AsioLibraryWrapper>(const LogCallback& logCallback, audio_driver::AudioDriver audioDriver, BackendEvents& backendEvents) -> std::expected<std::unique_ptr<AudioLibraryWrapper>, std::string> {
    std::unique_ptr<AsioLibraryWrapper> asioLibraryWrapper { nullptr };

    try {
        asioLibraryWrapper = std::make_unique<AsioLibraryWrapper>(logCallback, audioDriver, backendEvents);
    } catch (const std::exception& e) {
        return std::unexpected { std::format("ASIO library wrapper creation error: {}", e.what()) };
    }

    return asioLibraryWrapper;
}

}
