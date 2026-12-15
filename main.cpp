import std;

import async_task_scheduler;
import app_controller;
import ui_manager;

using namespace async_task_scheduler;

auto main() -> int {
    // Declared in this order, so that they are destroyed in reverse: the UI, then the controller with its managers, then the
    // scheduler their tasks run on. A failure goes on to the UI, which shows it
    auto asyncTaskScheduler { makeAsyncTaskScheduler(managers::NUMBER_OF_THREADS) };
    auto appController { asyncTaskScheduler.and_then([] (const auto& scheduler) { return managers::makeAppController(*scheduler); }) };
    const auto uiManager { managers::makeUiManager(appController.transform([] (const auto& controller) { return controller.get(); })) };

    uiManager->run();

    return 0;
}
