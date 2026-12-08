import std;

import audio_engine_manager;
import audio_recorder_manager;

import logger;
import logger_manager;

import async_task_scheduler;
import task_manager;
using namespace async_task_scheduler;

import main_window;
import ui_manager;
using namespace ui;

// Each manager runs its tasks on a scheduler thread of its own, one after the other. The UI has a thread of its own
constexpr auto AUDIO_ENGINE_THREAD_ID { 0u };
constexpr auto AUDIO_RECORDER_THREAD_ID { 1u };
constexpr auto LOGGER_THREAD_ID { 2u };
constexpr auto NUMBER_OF_THREADS { 3u };

auto main() -> int {
    std::expected<managers::AudioEngineManager*, std::string> result { nullptr };

    std::unique_ptr<managers::LoggerManager> loggerManager { nullptr };
    std::unique_ptr<AsyncTaskScheduler> asyncTaskScheduler { nullptr };
    std::unique_ptr<managers::AudioEngineManager> audioEngineManager { nullptr };
    // Destroyed before the engine manager it records from
    std::unique_ptr<managers::AudioRecorderManager> audioRecorderManager { nullptr };

    if (auto asyncTaskSchedulerResult { makeAsyncTaskScheduler(NUMBER_OF_THREADS) }; not asyncTaskSchedulerResult.has_value()) {
        result = std::unexpected { asyncTaskSchedulerResult.error() };
    } else {
        asyncTaskScheduler.swap(asyncTaskSchedulerResult.value());
    }


    if (result.has_value()) {
        if (auto loggerManagerResult  { managers::makeLoggerManager(*asyncTaskScheduler, LOGGER_THREAD_ID) }; not loggerManagerResult.has_value()) {
            result = std::unexpected { std::move(loggerManagerResult.error()) };
        } else {
            loggerManager.swap(loggerManagerResult.value());
        }

        if (result.has_value()) {
            auto audioEngineManagerResult { managers::makeAudioEngineManager(
                *asyncTaskScheduler, AUDIO_ENGINE_THREAD_ID, *loggerManager
            ) };

            if (not audioEngineManagerResult.has_value()) {
                result = std::unexpected { std::move(audioEngineManagerResult.error()) };
            } else {
                audioEngineManager = std::move(audioEngineManagerResult.value());
                result = audioEngineManager.get();
            }
        }

        if (result.has_value()) {
            if (auto audioRecorderManagerResult { managers::makeAudioRecorderManager(*asyncTaskScheduler, AUDIO_RECORDER_THREAD_ID, *audioEngineManager) };
                not audioRecorderManagerResult.has_value()) {
                result = std::unexpected { std::move(audioRecorderManagerResult.error()) };
            } else {
                audioRecorderManager.swap(audioRecorderManagerResult.value());
            }
        }
    }

    const auto uiManager { managers::makeUiManager(std::move(result), audioRecorderManager.get()) };
    uiManager->run();

    return 0;
}
