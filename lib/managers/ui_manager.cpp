module ui_manager;

namespace managers {

UiManager::UiManager(std::expected<AppController*, std::string>&& appController)
 :  m_appController { nullptr },
    m_mainWindow { std::make_unique<ui::components::MainWindow>() },
    m_settingsDialog { std::make_unique<ui::components::SettingsDialog>() },
    m_mixerSection { nullptr },
    m_audioSettings { nullptr },
    m_recordingSettings { nullptr } {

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

    m_mixerSection = std::make_unique<MixerSection>(*m_appController, *m_mainWindow);
    m_audioSettings = std::make_unique<AudioSettings>(*m_appController, currentAudioDriver.value(), *m_mainWindow, *m_settingsDialog, *m_mixerSection);
    m_recordingSettings = std::make_unique<RecordingSettings>(*m_appController, *m_settingsDialog);

    setupSettingsDialog();
    setupRecordingToggle();
    setupEventPolling();
}

auto UiManager::setupSettingsDialog() const -> void {
    m_mainWindow->configureSettingsButton([this] { m_settingsDialog->show(); });
    // The application quits once no window shows
    m_mainWindow->configureHide([this] { m_settingsDialog->hide(); });

    m_settingsDialog->onVisibilityChange([this](const bool isShowing) {
        m_mainWindow->enableRecordingToggle(not isShowing);

        // Whatever closed the dialog, the selections not applied go
        if (not isShowing) {
            m_audioSettings->revert();
            m_recordingSettings->revert();
        }
    });

    m_settingsDialog->onApply([this](const ui::components::SettingsPage page) {
        if (page == ui::components::SettingsPage::Audio)
            return m_audioSettings->apply();

        m_recordingSettings->apply();
        return true;
    });
}

auto UiManager::setupRecordingToggle() const -> void {
    m_mainWindow->configureRecordingToggle([this] (const bool toggleOn) {
        if (not toggleOn) {
            m_appController->stopRecording();
            m_mainWindow->enableControls(true);
            m_mainWindow->postToast("Recording stopped");
            return true;
        }

        if (auto result { m_recordingSettings->startRecording() }; not result.has_value()) {
            m_mainWindow->postToast(result.error());
            return false;
        }

        m_mainWindow->enableControls(false, true);
        m_mainWindow->postToast("Recording started");
        return true;
    });
}

auto UiManager::setupEventPolling() -> void {
    m_mainWindow->configurePolling(POLL_INTERVAL, [this] { showReaction(m_appController->poll()); });
}

auto UiManager::showReaction(const Reaction& reaction) -> void {
    if (reaction.m_stopRecording) {
        m_mainWindow->updateRecordingToggle(false);
        m_mainWindow->enableControls(true);
    }

    if (reaction.m_closeDevices) {
        m_mixerSection->hide();
    }

    for (const auto& message : reaction.m_messages) {
        m_mainWindow->postToast(message);
    }
}

auto UiManager::run() const -> void {
    m_mainWindow->run();
}

auto makeUiManager(std::expected<AppController*, std::string>&& appController) -> std::unique_ptr<UiManager> {
    return std::make_unique<UiManager>(std::move(appController));
}

}
