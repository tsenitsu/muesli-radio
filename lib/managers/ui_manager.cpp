module ui_manager;

import utils;

import dropdown;
import audio_driver;
import audio_format;
import folder_picker;

namespace managers {

using RoutingList = std::vector<std::unique_ptr<audio_engine::audio_mixer::ChannelRouting>>;

auto makeRoutingItems(const RoutingList& routingList) -> std::vector<ui::components::MenuItem> {
    std::vector<ui::components::MenuItem> items;
    items.reserve(routingList.size());
    unsigned int id { 0 };
    std::ranges::transform(routingList, std::back_inserter(items), [&id](const auto& routing) {
        return ui::components::MenuItem { id++, toString(*routing) };
    });
    return items;
}

template <typename Range, typename Proj>
auto makeMenuItems(const Range& range, Proj projection) -> std::vector<ui::components::MenuItem> {
    std::vector<ui::components::MenuItem> items;
    if constexpr (std::ranges::sized_range<Range>) {
        items.reserve(std::ranges::size(range));
    }

    unsigned int id { 0 };
    for (const auto& item : range) {
        items.emplace_back(id++, projection(item));
    }

    return items;
}

UiManager::UiManager(std::expected<AppController*, std::string>&& appController)
 :  m_appController { nullptr },
    m_inputAudioDeviceSummaryList {},
    m_outputAudioDeviceSummaryList {},
    m_selectedSampleRateIndex { std::nullopt },
    m_selectedInputDeviceIndex { std::nullopt },
    m_selectedOutputDeviceIndex { std::nullopt },
    m_selectedBufferLengthIndex { std::nullopt },
    m_selectedSampleFormatIndex { std::nullopt },
    m_selectedFolder { std::filesystem::current_path() },
    m_inputLevels {},
    m_outputLevels {},
    m_inputRowStates {},
    m_inputRoutingList {},
    m_outputRoutingList {},
    m_loopbackToggleOn { false },
    m_mainWindow { std::make_unique<ui::components::MainWindow>() } {

    if (not appController.has_value()) {
        m_mainWindow->enableControls(false);
        m_mainWindow->postToast(std::move(appController).error());
        return;
    }

    m_appController = appController.value();
    if (m_appController == nullptr) {
        m_mainWindow->enableControls(false);
        m_mainWindow->postToast("An error occurred while trying to initialize the audio engine");
        return;
    }

    const auto currentAudioDriver { m_appController->audioDriver() };
    if (not currentAudioDriver.has_value()) {
        m_mainWindow->enableControls(false);
        m_mainWindow->postToast(currentAudioDriver.error());
        return;
    }

    const std::pair defaultDriver {
        static_cast<int>(std::distance(
            std::ranges::begin(audio_engine::audio_driver::availableAudioDrivers),
            std::ranges::find(audio_engine::audio_driver::availableAudioDrivers, currentAudioDriver.value()))),
        audio_engine::audio_driver::toString(currentAudioDriver.value()).value()
    };

    setupDriverDropdown(defaultDriver);
    setupSampleRateDropdown();
    setupDeviceDropdowns();
    setupBufferLengthDropdown();
    setupOpenDevicesButton();
    setupSampleFormatDropdown();
    setupRecordingToggle();
    setupSelectFolderButton();
    setupLoopbackToggle();
    setupEventPolling();
}

auto UiManager::setupDriverDropdown(std::pair<int, std::string> defaultDriver) -> void {
    m_mainWindow->configureAudioDriverDropdown(
        [] {
            return makeMenuItems(
                audio_engine::audio_driver::availableAudioDrivers,
                [](const auto& driver) {
                    return audio_engine::audio_driver::toString(driver).value();
                }
            );
        },
        [this](const unsigned int id, std::string_view) {
            // Stops the recording first
            if (auto result { m_appController->audioDriver(audio_engine::audio_driver::availableAudioDrivers[id]) };
                not result.has_value()) {
                // The engine keeps its previous driver, and so does the dropdown
                m_mainWindow->postToast(result.error());
                return false;
            }
            m_mainWindow->resetAudioDevicesControls();
            m_inputLevels.clear();
            m_outputLevels.clear();
            m_inputAudioDeviceSummaryList.clear();
            m_outputAudioDeviceSummaryList.clear();
            m_selectedSampleRateIndex = std::nullopt;
            m_selectedInputDeviceIndex = std::nullopt;
            m_selectedOutputDeviceIndex = std::nullopt;
            m_selectedBufferLengthIndex = std::nullopt;
            return true;
        },
        std::move(defaultDriver));
}

auto UiManager::setupSampleRateDropdown() -> void {
    m_mainWindow->configureSampleRateDropdown(
        [] {
            return makeMenuItems(
                AppController::allowedSampleRates(),
                [](const auto& sampleRate) { return std::format("{} Hz", std::to_string(sampleRate)); }
            );
        },
        [this](const unsigned int id, std::string_view) {
            m_selectedSampleRateIndex = id;
            return true;
        });
}

auto UiManager::setupDeviceDropdowns() -> void {
    m_mainWindow->configureInputDeviceDropdown(
        [this] {
            if (m_loopbackToggleOn) {
                m_mainWindow->postToast("Can not select input device when loopback is enabled");
                return std::vector<ui::components::MenuItem>  {};
            }

            std::vector<ui::components::MenuItem> items;
            if (auto taskResult { m_appController->inputAudioDeviceSummaryList() };
                not taskResult.has_value()) {
                m_mainWindow->postToast(taskResult.error());
            } else {
                m_inputAudioDeviceSummaryList = std::move(taskResult).value();
                m_inputAudioDeviceSummaryList.emplace_back("No device", audio_engine::audio_device::ChannelCount_t { 0 });
            }

            return makeMenuItems(
                m_inputAudioDeviceSummaryList,
                [](const auto& summary) { return summary.m_deviceName; }
            );
        },
        [this](const unsigned int id, std::string_view) {
            const auto selection { (m_inputAudioDeviceSummaryList[id].m_channels == 0)
                ? std::nullopt
                : std::optional { id } };

            if (not canPairDevices(selection, m_selectedOutputDeviceIndex))
                return false;

            m_selectedInputDeviceIndex = selection;
            return true;
        });

    m_mainWindow->configureOutputDeviceDropdown(
        [this] {
            std::vector<ui::components::MenuItem> items;
            if (auto taskResult { m_appController->outputAudioDeviceSummaryList() };
                not taskResult.has_value()) {
                m_mainWindow->postToast(taskResult.error());
            } else {
                m_outputAudioDeviceSummaryList = std::move(taskResult).value();
                m_outputAudioDeviceSummaryList.emplace_back("No device", audio_engine::audio_device::ChannelCount_t { 0 });
            }

            return makeMenuItems(
                m_outputAudioDeviceSummaryList,
                [](const auto& summary) { return summary.m_deviceName; }
            );
        },
        [this](const unsigned int id, std::string_view) {
            const auto selection { (m_outputAudioDeviceSummaryList[id].m_channels == 0)
                ? std::nullopt
                : std::optional { id } };

            if (not canPairDevices(m_selectedInputDeviceIndex, selection))
                return false;

            m_selectedOutputDeviceIndex = selection;
            return true;
        });
}

auto UiManager::setupBufferLengthDropdown() -> void {
    m_mainWindow->configureBufferLengthDropdown(
        [] {
            return makeMenuItems(
                AppController::allowedBufferLengths(),
                [](const auto& bufferLength) { return std::to_string(bufferLength); }
            );
        },
        [this](const unsigned int id, std::string_view) {
            m_selectedBufferLengthIndex = id;
            return true;
        });
}

auto UiManager::setupOpenDevicesButton() -> void {
    m_mainWindow->configureOpenDevicesButton([this] {
        if (not m_selectedSampleRateIndex.has_value()) {
            m_mainWindow->postToast("Sample rate not selected");
            return;
        }

        if (not m_selectedBufferLengthIndex.has_value()) {
            m_mainWindow->postToast("Buffer length not selected");
            return;
        }

        std::vector<float> localInputLevels;
        std::vector<float> localOutputLevels;
        RoutingList localInputRoutingList;
        RoutingList localOutputRoutingList;

        std::optional<std::string> inputDeviceName;
        if (m_selectedInputDeviceIndex.has_value()) {
            const auto& inputSummary { m_inputAudioDeviceSummaryList[m_selectedInputDeviceIndex.value()] };
            inputDeviceName = inputSummary.m_deviceName;
            localInputLevels.assign(inputSummary.m_channels, 0.f);
            localInputRoutingList = audio_engine::audio_mixer::makeRoutingList(
                static_cast<audio_engine::audio_mixer::Routing_t>(inputSummary.m_channels));
        } else {
            localInputRoutingList = audio_engine::audio_mixer::makeRoutingList(0);
        }

        std::optional<std::string> outputDeviceName;
        std::optional<std::string> loopbackDeviceName;

        if (m_selectedOutputDeviceIndex.has_value()) {
            const auto& outputSummary { m_outputAudioDeviceSummaryList[m_selectedOutputDeviceIndex.value()] };

            if (not m_loopbackToggleOn) {
                outputDeviceName = outputSummary.m_deviceName;
            } else {
                loopbackDeviceName = outputSummary.m_deviceName;
            }

            localOutputLevels.assign(outputSummary.m_channels, 0.f);
            localOutputRoutingList = audio_engine::audio_mixer::makeStereoRoutingList(
                static_cast<audio_engine::audio_mixer::Routing_t>(outputSummary.m_channels));
        } else {
            localOutputRoutingList = audio_engine::audio_mixer::makeStereoRoutingList(0);
        }

        // Stops the recording first
        auto result { m_appController->openDevices(AudioStreamSettings {
            .m_inputDeviceName = std::move(inputDeviceName),
            .m_outputDeviceName = std::move(outputDeviceName),
            .m_loopbackDeviceName = std::move(loopbackDeviceName),
            .m_bufferLength = AppController::allowedBufferLengths()[m_selectedBufferLengthIndex.value()],
            .m_sampleRate = AppController::allowedSampleRates()[m_selectedSampleRateIndex.value()] }) };

        if (not result.has_value()) {
            m_mainWindow->postToast(result.error());

            // The previous devices closed on the way: their rows and meters go with them. Otherwise the UI stays as it was
            if (not m_appController->areDevicesOpen()) {
                hideDevices();
            }

            return;
        }

        m_inputLevels = std::move(localInputLevels);
        m_outputLevels = std::move(localOutputLevels);
        m_inputRoutingList = std::move(localInputRoutingList);
        m_outputRoutingList = std::move(localOutputRoutingList);

        showDevices();
        m_mainWindow->postToast("Device(s) opened");
    });
}

auto UiManager::setupEventPolling() -> void {
    m_mainWindow->configurePolling(POLL_INTERVAL, [this] { showReaction(m_appController->poll()); });
}

auto UiManager::showDevices() -> void {
    m_mainWindow->clearInputs();
    m_mainWindow->clearOutputs();
    m_mainWindow->clearMeters();

    m_inputRowStates.assign(m_inputLevels.size(), InputRowState {});

    m_mainWindow->configureMeters(
        static_cast<unsigned int>(m_inputLevels.size()),
        static_cast<unsigned int>(m_outputLevels.size()),
        [this]() -> std::span<const float> {
            m_appController->inputLevels(m_inputLevels);
            return m_inputLevels;
        },
        [this]() -> std::span<const float> {
            m_appController->outputLevels(m_outputLevels);
            return m_outputLevels;
        });

    addInputRows();
    addOutputRows();
}

auto UiManager::hideDevices() -> void {
    m_mainWindow->clearInputs();
    m_mainWindow->clearOutputs();
    m_mainWindow->clearMeters();

    m_inputLevels.clear();
    m_outputLevels.clear();
    m_inputRowStates.clear();
}

auto UiManager::showReaction(const Reaction& reaction) -> void {
    if (reaction.m_stopRecording) {
        m_mainWindow->updateRecordingToggle(false);
        m_mainWindow->enableControls(true);
    }

    if (reaction.m_closeDevices) {
        hideDevices();
    }

    for (const auto& message : reaction.m_messages) {
        m_mainWindow->postToast(message);
    }
}

// Returns false, after telling the user, when the input and output devices can not be used together
auto UiManager::canPairDevices([[maybe_unused]] const std::optional<unsigned int> inputIndex,
                               [[maybe_unused]] const std::optional<unsigned int> outputIndex) const -> bool {
#ifdef _WIN32
    if (not inputIndex.has_value() or not outputIndex.has_value())
        return true;

    if (m_inputAudioDeviceSummaryList[inputIndex.value()].m_deviceName == m_outputAudioDeviceSummaryList[outputIndex.value()].m_deviceName)
        return true;

    // A process can load only one ASIO driver, so a stream with both input and output must use the same ASIO device
    if (const auto currentAudioDriver { m_appController->audioDriver() }; not currentAudioDriver.has_value()) {
        m_mainWindow->postToast(currentAudioDriver.error());
    } else if (currentAudioDriver.value() == audio_engine::audio_driver::AudioDriver::Asio) {
        m_mainWindow->postToast("ASIO only supports the same device in duplex mode");
        return false;
    }
#endif

    return true;
}

auto UiManager::addInputRows() -> void {
    for (std::size_t i { 0 }; i < m_inputLevels.size(); ++i) {
        m_mainWindow->addInputRow(
            m_appController->inputChannelName(
                static_cast<audio_engine::audio_device::ChannelCount_t>(i)),
            [this, i](std::string channelName) {
                m_appController->inputChannelName(
                    std::move(channelName),
                    static_cast<audio_engine::audio_device::ChannelCount_t>(i));
            },
            [this] { return makeRoutingItems(m_inputRoutingList); },
            [this, i](unsigned int id, std::string_view) {
                m_inputRowStates[i].fromRoutingIndex = id;
                const auto& toRouting {
                    m_inputRowStates[i].toRoutingIndex.has_value()
                        ? *m_outputRoutingList[m_inputRowStates[i].toRoutingIndex.value()]
                        : *m_outputRoutingList.back()
                };
                m_appController->inputChannelRouting(
                    std::make_pair(*m_inputRoutingList[id], toRouting),
                    static_cast<audio_engine::audio_device::ChannelCount_t>(i));
                return true;
            },
            [this] { return makeRoutingItems(m_outputRoutingList); },
            [this, i](unsigned int id, std::string_view) {
                m_inputRowStates[i].toRoutingIndex = id;
                if (not m_inputRowStates[i].fromRoutingIndex.has_value()) return true; // from not yet selected
                m_appController->inputChannelRouting(
                    std::make_pair(
                        *m_inputRoutingList[m_inputRowStates[i].fromRoutingIndex.value()],
                        *m_outputRoutingList[id]),
                    static_cast<audio_engine::audio_device::ChannelCount_t>(i));
                return true;
            });
    }
}

auto UiManager::addOutputRows() const -> void {
    for (std::size_t i { 0 }; i < m_outputLevels.size() / 2; ++i) {
        m_mainWindow->addOutputRow(
            m_appController->outputChannelName(
                static_cast<audio_engine::audio_device::ChannelCount_t>(i)),
            [this, i](std::string channelName) {
                m_appController->outputChannelName(
                    std::move(channelName),
                    static_cast<audio_engine::audio_device::ChannelCount_t>(i));
            },
            [this] { return makeRoutingItems(m_outputRoutingList); },
            [this, i](unsigned int id, std::string_view) {
                m_appController->outputChannelRouting(
                    *m_outputRoutingList[id],
                    static_cast<audio_engine::audio_device::ChannelCount_t>(i));
                return true;
            });
    }
}

auto UiManager::setupSampleFormatDropdown() -> void {
    m_mainWindow->configureSampleFormatDropdown(
        [] {
            return makeMenuItems(
                audio_engine::audio_format::availableRecordingFormats,
                [](const auto& format) {
                    return audio_engine::audio_format::toString(format).value();
                }
            );
        },
        [this](const unsigned int id, std::string_view) {
            m_selectedSampleFormatIndex = id;
            return true;
        });
}

auto UiManager::setupRecordingToggle() const -> void {
    m_mainWindow->configureRecordingToggle([this] (const bool toggleOn) {
        if (not m_selectedSampleFormatIndex.has_value()) {
            m_mainWindow->postToast("Sample format not selected");
            return false;
        }

        if (toggleOn) {
            if (auto taskResult { m_appController->startRecording(
                    audio_engine::audio_format::availableRecordingFormats[m_selectedSampleFormatIndex.value()],
                    m_selectedFolder) };
                not taskResult.has_value()) {
                m_mainWindow->postToast(taskResult.error());
                return false;
            }
            m_mainWindow->enableControls(false, true);
            m_mainWindow->postToast("Recording started");
            return true;
        }

        m_appController->stopRecording();
        m_mainWindow->enableControls(true);
        m_mainWindow->postToast("Recording stopped");
        return true;
    });
}

auto UiManager::setupSelectFolderButton() -> void {
    m_mainWindow->configureSelectFolderButton([this] {
        const ui::components::FolderPicker picker {};
        auto folderResult { picker.pick() };

        if (not folderResult.has_value()) {
            m_mainWindow->postToast(folderResult.error());
            return;
        }

        auto folder { std::move(folderResult).value() };

        if (not folder.has_value()) {
            return;
        }

        if (std::error_code ec {}; not std::filesystem::is_directory(folder.value(), ec) or ec) {
            m_mainWindow->postToast("Output folder does not exist");
            return;
        }

        m_mainWindow->updateOutputFolderPath(utils::pathToUtf8(folder.value()));
        m_selectedFolder = std::move(folder).value();
    });
}

auto UiManager::setupLoopbackToggle() -> void {
    m_mainWindow->configureLoopbackToggle([this] (const bool toggleOn)  {
        if (toggleOn) {
            if (auto taskResult { m_appController->audioDriver() }; not taskResult.has_value()) {
                m_mainWindow->postToast(taskResult.error());
            } else {
                if (not audio_engine::audio_driver::isLoopbackSupported(taskResult.value())) {
                    m_mainWindow->postToast("Loopback is not supported by the current audio driver");
                    return false;
                }

                if (m_selectedInputDeviceIndex.has_value()) {
                    m_mainWindow->postToast("Loopback cannot be enabled while an input device is selected");
                    return false;
                }
            }

            m_loopbackToggleOn = toggleOn;
            return true;
        }

        m_loopbackToggleOn = toggleOn;
        return true;
    });
}

auto UiManager::run() const -> void {
    m_mainWindow->run();
}

auto makeUiManager(std::expected<AppController*, std::string>&& appController) -> std::unique_ptr<UiManager> {
    return std::make_unique<UiManager>(std::move(appController));
}

}