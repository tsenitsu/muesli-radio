module audio_settings_manager;

import dropdown;
import audio_stream_params;

namespace managers {

namespace {

using ui::components::MenuItem;
using ui::components::SettingsDropdown;
using audio_engine::audio_device::AudioDeviceSummary;
using audio_engine::audio_stream_params::ALLOWED_SAMPLE_RATES;
using audio_engine::audio_stream_params::ALLOWED_BUFFER_LENGTHS;

// The items of the menus, also shown as their selections: an item's id is its value's position in its list
[[nodiscard]] auto driverItem(const unsigned int index) -> MenuItem {
    return { index, audio_engine::audio_driver::toString(audio_engine::audio_driver::availableAudioDrivers[index]).value() };
}

[[nodiscard]] auto sampleRateItem(const unsigned int index) -> MenuItem {
    return { index, std::format("{} Hz", ALLOWED_SAMPLE_RATES[index]) };
}

[[nodiscard]] auto bufferLengthItem(const unsigned int index) -> MenuItem {
    return { index, std::to_string(ALLOWED_BUFFER_LENGTHS[index]) };
}

// The first item of the device lists, which selects no device: the only item without channels
constexpr std::string_view NO_DEVICE { "No device" };

// The item of device in devices, the list its menu showed last: with no id when that list does not have it
[[nodiscard]] auto deviceItem(const std::vector<AudioDeviceSummary>& devices, const AudioDeviceSummary& device) -> MenuItem {
    const auto position { std::ranges::find(devices, device) };
    return { position == devices.end() ? std::numeric_limits<unsigned int>::max() : static_cast<unsigned int>(position - devices.begin()),
             device.m_deviceName };
}

}

AudioSettingsManager::AudioSettingsManager(AppController& appController, const audio_engine::audio_driver::AudioDriver audioDriver,
                                           const ui::components::MainWindow& mainWindow, const ui::components::SettingsDialog& settingsDialog,
                                           MixerManager& mixerManager)
 :  m_appController { appController },
    m_mainWindow { mainWindow },
    m_settingsDialog { settingsDialog },
    m_mixerManager { mixerManager },
    m_inputDevices {},
    m_outputDevices {},
    m_pending {},
    m_applied {} {

    setupDriverDropdown(audioDriver);
    setupSampleRateDropdown();
    setupDeviceDropdowns();
    setupBufferLengthDropdown();
    setupLoopbackToggle();
    display();
}

auto AudioSettingsManager::apply() -> bool {
    // Opening them again would only start the mixer's strips over
    if (m_pending == m_applied and m_appController.areDevicesOpen())
        return true;

    const auto deviceName { [](const AudioDeviceSummary& device) { return device.m_deviceName; } };
    const auto outputDeviceName { m_pending.m_outputDevice.transform(deviceName) };

    // Stops the recording first
    if (auto result { m_appController.openDevices(AudioStreamSettings {
            .m_inputDeviceName = m_pending.m_inputDevice.transform(deviceName),
            .m_outputDeviceName = m_pending.m_loopback ? std::nullopt : outputDeviceName,
            .m_loopbackDeviceName = m_pending.m_loopback ? outputDeviceName : std::nullopt,
            .m_bufferLength = ALLOWED_BUFFER_LENGTHS[m_pending.m_bufferLengthIndex],
            .m_sampleRate = ALLOWED_SAMPLE_RATES[m_pending.m_sampleRateIndex] }) };
        not result.has_value()) {
        m_settingsDialog.postToast(result.error());

        // The previous devices closed on the way: their strips go with them. Otherwise the UI stays as it was
        if (not m_appController.areDevicesOpen())
            m_mixerManager.hide();

        return false;
    }

    m_applied = m_pending;

    const auto channels { [](const std::optional<AudioDeviceSummary>& device) { return device.has_value() ? device->m_channels : 0u; } };
    m_mixerManager.show(channels(m_applied.m_inputDevice), channels(m_applied.m_outputDevice));
    m_mainWindow.postToast("Device(s) opened");
    return true;
}

auto AudioSettingsManager::revert() -> void {
    m_pending = m_applied;
    display();
}

auto AudioSettingsManager::setupDriverDropdown(const audio_engine::audio_driver::AudioDriver audioDriver) -> void {
    m_settingsDialog.configureDropdown(SettingsDropdown::AudioDriver,
        [] { return ui::components::makeMenuItems(audio_engine::audio_driver::availableAudioDrivers.size(), driverItem); },
        [this](const unsigned int id, std::string_view) {
            const auto newAudioDriver { audio_engine::audio_driver::availableAudioDrivers[id] };

            // In use already: set again, it would close the devices
            if (m_appController.audioDriver() == newAudioDriver)
                return true;

            // Stops the recording first
            if (auto result { m_appController.audioDriver(newAudioDriver) };
                not result.has_value()) {
                // The engine keeps its previous driver, and so does the dropdown
                m_settingsDialog.postToast(result.error());
                return false;
            }

            // No devices are open anymore, and the selections made for the previous driver go
            m_mixerManager.hide();
            m_inputDevices.clear();
            m_outputDevices.clear();
            m_pending = AudioSelection {};
            m_applied = AudioSelection {};
            display();
            return true;
        });

    // The driver the engine runs, which the menu may not list: Null, in a release build
    const auto& drivers { audio_engine::audio_driver::availableAudioDrivers };
    m_settingsDialog.showSelection(SettingsDropdown::AudioDriver, MenuItem {
        static_cast<unsigned int>(std::ranges::distance(std::ranges::begin(drivers), std::ranges::find(drivers, audioDriver))),
        audio_engine::audio_driver::toString(audioDriver).value() });
}

auto AudioSettingsManager::setupSampleRateDropdown() -> void {
    m_settingsDialog.configureDropdown(SettingsDropdown::SampleRate,
        [] { return ui::components::makeMenuItems(ALLOWED_SAMPLE_RATES.size(), sampleRateItem); },
        [this](const unsigned int id, std::string_view) {
            m_pending.m_sampleRateIndex = id;
            return true;
        });
}

auto AudioSettingsManager::setupDeviceDropdowns() -> void {
    m_settingsDialog.configureDropdown(SettingsDropdown::InputDevice,
        [this] {
            if (m_pending.m_loopback) {
                m_settingsDialog.postToast("Can not select input device when loopback is enabled");
                return std::vector<MenuItem> {};
            }

            listDevices(m_appController.inputAudioDeviceSummaryList(), m_inputDevices);
            // The selections' rows, in the lists as they are now
            display();

            return ui::components::makeMenuItems(m_inputDevices.size(), [this](const unsigned int index) {
                return MenuItem { index, m_inputDevices[index].m_deviceName };
            });
        },
        [this](const unsigned int id, std::string_view) {
            // "No device" has no channels
            const auto device { (m_inputDevices[id].m_channels == 0) ? std::nullopt : std::optional { m_inputDevices[id] } };

            if (not canPairDevices(device, m_pending.m_outputDevice))
                return false;

            m_pending.m_inputDevice = device;
            return true;
        });

    m_settingsDialog.configureDropdown(SettingsDropdown::OutputDevice,
        [this] {
            listDevices(m_appController.outputAudioDeviceSummaryList(), m_outputDevices);
            // The selections' rows, in the lists as they are now
            display();

            return ui::components::makeMenuItems(m_outputDevices.size(), [this](const unsigned int index) {
                return MenuItem { index, m_outputDevices[index].m_deviceName };
            });
        },
        [this](const unsigned int id, std::string_view) {
            // "No device" has no channels
            const auto device { (m_outputDevices[id].m_channels == 0) ? std::nullopt : std::optional { m_outputDevices[id] } };

            if (not canPairDevices(m_pending.m_inputDevice, device))
                return false;

            m_pending.m_outputDevice = device;
            return true;
        });
}

auto AudioSettingsManager::setupBufferLengthDropdown() -> void {
    m_settingsDialog.configureDropdown(SettingsDropdown::BufferLength,
        [] { return ui::components::makeMenuItems(ALLOWED_BUFFER_LENGTHS.size(), bufferLengthItem); },
        [this](const unsigned int id, std::string_view) {
            m_pending.m_bufferLengthIndex = id;
            return true;
        });
}

auto AudioSettingsManager::setupLoopbackToggle() -> void {
    m_settingsDialog.configureLoopbackToggle([this] (const bool toggleOn) {
        if (toggleOn) {
            if (const auto audioDriver { m_appController.audioDriver() }; not audioDriver.has_value()) {
                m_settingsDialog.postToast(audioDriver.error());
                return false;
            } else {
                if (not audio_engine::audio_driver::isLoopbackSupported(audioDriver.value())) {
                    m_settingsDialog.postToast("Loopback is not supported by the current audio driver");
                    return false;
                }

                if (m_pending.m_inputDevice.has_value()) {
                    m_settingsDialog.postToast("Loopback cannot be enabled while an input device is selected");
                    return false;
                }
            }
        }

        m_pending.m_loopback = toggleOn;
        return true;
    });
}

auto AudioSettingsManager::listDevices(std::expected<std::vector<AudioDeviceSummary>, std::string> listed,
                                       std::vector<AudioDeviceSummary>& devices) -> void {
    if (not listed.has_value()) {
        m_settingsDialog.postToast(listed.error());
        return;
    }

    devices = std::move(listed).value();
    devices.emplace(devices.begin(), std::string { NO_DEVICE }, audio_engine::audio_device::ChannelCount_t { 0 });
}

auto AudioSettingsManager::display() const -> void {
    // Without a device, the "No device" item: Apply opens none
    const AudioDeviceSummary noDevice { std::string { NO_DEVICE }, audio_engine::audio_device::ChannelCount_t { 0 } };

    m_settingsDialog.showSelection(SettingsDropdown::SampleRate, sampleRateItem(m_pending.m_sampleRateIndex));
    m_settingsDialog.showSelection(SettingsDropdown::InputDevice, deviceItem(m_inputDevices, m_pending.m_inputDevice.value_or(noDevice)));
    m_settingsDialog.showSelection(SettingsDropdown::OutputDevice, deviceItem(m_outputDevices, m_pending.m_outputDevice.value_or(noDevice)));
    m_settingsDialog.showSelection(SettingsDropdown::BufferLength, bufferLengthItem(m_pending.m_bufferLengthIndex));
    m_settingsDialog.showLoopback(m_pending.m_loopback);
}

auto AudioSettingsManager::canPairDevices([[maybe_unused]] const std::optional<AudioDeviceSummary>& input,
                                          [[maybe_unused]] const std::optional<AudioDeviceSummary>& output) const -> bool {
#ifdef _WIN32
    if (not input.has_value() or not output.has_value() or input->m_deviceName == output->m_deviceName)
        return true;

    // A process can load only one ASIO driver, so a stream with both input and output must use the same ASIO device
    if (const auto audioDriver { m_appController.audioDriver() }; not audioDriver.has_value()) {
        m_settingsDialog.postToast(audioDriver.error());
        return false;
    } else if (audioDriver.value() == audio_engine::audio_driver::AudioDriver::Asio) {
        m_settingsDialog.postToast("ASIO only supports the same device in duplex mode");
        return false;
    }
#endif

    return true;
}

}
