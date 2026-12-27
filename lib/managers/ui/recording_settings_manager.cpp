module recording_settings_manager;

import utils;

import dropdown;
import audio_format;

namespace managers {

namespace {

// The item of the format at index, in its menu and as the selection shown: its id is the index
[[nodiscard]] auto formatItem(const unsigned int index) -> ui::components::MenuItem {
    return { index, audio_engine::audio_format::toString(audio_engine::audio_format::availableRecordingFormats[index]).value() };
}

}

RecordingSettingsManager::RecordingSettingsManager(AppController& appController, const ui::components::SettingsDialog& settingsDialog)
 :  m_appController { appController },
    m_settingsDialog { settingsDialog },
    m_pending { .m_formatIndex = 0, .m_folder = std::filesystem::current_path() },
    m_applied { m_pending } {

    m_settingsDialog.configureDropdown(ui::components::SettingsDropdown::SampleFormat,
        [] { return ui::components::makeMenuItems(audio_engine::audio_format::availableRecordingFormats.size(), formatItem); },
        [this](const unsigned int id, std::string_view) {
            m_pending.m_formatIndex = id;
            return true;
        });

    m_settingsDialog.configureSelectFolderButton([this] {
        auto folderResult { m_settingsDialog.pickFolder() };

        if (not folderResult.has_value()) {
            m_settingsDialog.postToast(folderResult.error());
            return;
        }

        auto folder { std::move(folderResult).value() };

        if (not folder.has_value()) {
            return;
        }

        if (std::error_code ec {}; not std::filesystem::is_directory(folder.value(), ec) or ec) {
            m_settingsDialog.postToast("Output folder does not exist");
            return;
        }

        m_pending.m_folder = std::move(folder).value();
        display();
    });

    display();
}

auto RecordingSettingsManager::apply() -> void {
    m_applied = m_pending;
}

auto RecordingSettingsManager::revert() -> void {
    m_pending = m_applied;
    display();
}

auto RecordingSettingsManager::startRecording() const -> std::expected<void, std::string> {
    return m_appController.startRecording(audio_engine::audio_format::availableRecordingFormats[m_applied.m_formatIndex], m_applied.m_folder);
}

auto RecordingSettingsManager::display() const -> void {
    m_settingsDialog.showSelection(ui::components::SettingsDropdown::SampleFormat, formatItem(m_pending.m_formatIndex));
    m_settingsDialog.showOutputFolder(utils::pathToUtf8(m_pending.m_folder));
}

}
