export module result;

import std;

namespace async_task_scheduler {

export template <typename Res>
class Result {
public:
    explicit Result(const std::shared_future<Res>& result) : m_result { result } {}

    // Waits for the task, then returns its value or throws its exception. Result<void> has no value, so its get() is not
    // [[nodiscard]]: IDEs would flag every call that only waits
    [[nodiscard]] auto get() const -> auto requires (not std::is_void_v<Res>) { return m_result.get(); }
                  auto get() const -> void requires std::is_void_v<Res> { m_result.get(); }
    [[nodiscard]] auto ready() const -> bool { return m_result.wait_for(std::chrono::milliseconds::zero()) == std::future_status::ready; }

private:
    std::shared_future<Res> m_result;
};

}