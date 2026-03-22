#include "clicker_engine.h"

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif

#include <windows.h>

#include <chrono>

namespace {
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

HANDLE CreateHighResTimer() {
    using CreateWaitableTimerExWFn = HANDLE (WINAPI*)(
        LPSECURITY_ATTRIBUTES,
        LPCWSTR,
        DWORD,
        DWORD
    );

    HANDLE timer = nullptr;
    HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
    if (kernel32) {
        auto createWaitableTimerExW = reinterpret_cast<CreateWaitableTimerExWFn>(
            GetProcAddress(kernel32, "CreateWaitableTimerExW")
        );
        if (createWaitableTimerExW) {
            timer = createWaitableTimerExW(
                nullptr,
                nullptr,
                CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                TIMER_ALL_ACCESS
            );
        }
    }

    if (!timer) {
        timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    }

    return timer;
}

bool ArmPeriodicTimer(HANDLE timer, int intervalMs) {
    LARGE_INTEGER dueTime;
    dueTime.QuadPart = -10000LL * intervalMs;
    return SetWaitableTimer(timer, &dueTime, intervalMs, nullptr, nullptr, FALSE) != 0;
}

}  // namespace

ClickerEngine::ClickerEngine() {
    worker_ = std::thread(&ClickerEngine::workerLoop, this);
}

ClickerEngine::~ClickerEngine() {
    running_.store(false, std::memory_order_release);
    exitRequested_.store(true, std::memory_order_release);
    stateCv_.notify_all();

    if (worker_.joinable()) {
        worker_.join();
    }
}

void ClickerEngine::setConfig(const Config& cfg) {
    std::lock_guard<std::mutex> lk(configMutex_);
    config_ = cfg;
}

ClickerEngine::Config ClickerEngine::getConfig() const {
    std::lock_guard<std::mutex> lk(configMutex_);
    return config_;
}

void ClickerEngine::start() {
    running_.store(true, std::memory_order_release);
    stateCv_.notify_all();
}

void ClickerEngine::stop() {
    running_.store(false, std::memory_order_release);
}

void ClickerEngine::toggle() {
    const bool next = !running_.load(std::memory_order_acquire);
    running_.store(next, std::memory_order_release);
    if (next) {
        stateCv_.notify_all();
    }
}

bool ClickerEngine::isRunning() const {
    return running_.load(std::memory_order_acquire);
}

std::uint64_t ClickerEngine::clickCount() const {
    return clickCount_.load(std::memory_order_relaxed);
}

void ClickerEngine::setAutoStopCallback(std::function<void()> cb) {
    std::lock_guard<std::mutex> lk(callbackMutex_);
    autoStopCallback_ = std::move(cb);
}

void ClickerEngine::sendSingleClick(bool rightButton) {
    INPUT inputs[2] = {};
    inputs[0].type = INPUT_MOUSE;
    inputs[1].type = INPUT_MOUSE;

    if (rightButton) {
        inputs[0].mi.dwFlags = MOUSEEVENTF_RIGHTDOWN;
        inputs[1].mi.dwFlags = MOUSEEVENTF_RIGHTUP;
    } else {
        inputs[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        inputs[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    }

    const UINT sent = SendInput(2, inputs, sizeof(INPUT));
    if (sent == 2) {
        // Count one logical click (down+up pair).
    }
}

void ClickerEngine::workerLoop() {
    HANDLE timer = CreateHighResTimer();
    if (!timer) {
        return;
    }

    while (!exitRequested_.load(std::memory_order_acquire)) {
        {
            std::unique_lock<std::mutex> lk(stateMutex_);
            stateCv_.wait(lk, [this] {
                return running_.load(std::memory_order_acquire) ||
                       exitRequested_.load(std::memory_order_acquire);
            });
        }

        if (exitRequested_.load(std::memory_order_acquire)) {
            break;
        }

        const Config cfg = getConfig();

        if (cfg.intervalMs <= 0) {
            const bool runForeverAtZero = (cfg.intervalMs == -1);
            const auto start = std::chrono::steady_clock::now();

            while (running_.load(std::memory_order_acquire) &&
                   !exitRequested_.load(std::memory_order_acquire)) {
                sendSingleClick(cfg.rightButton);
                clickCount_.fetch_add(1, std::memory_order_relaxed);
                SwitchToThread();

                if (!runForeverAtZero) {
                    const auto elapsed = std::chrono::steady_clock::now() - start;
                    if (elapsed >= std::chrono::seconds(30)) {
                        running_.store(false, std::memory_order_release);

                        std::function<void()> cb;
                        {
                            std::lock_guard<std::mutex> lk(callbackMutex_);
                            cb = autoStopCallback_;
                        }
                        if (cb) {
                            cb();
                        }
                        break;
                    }
                }
            }
        } else {
            if (!ArmPeriodicTimer(timer, cfg.intervalMs)) {
                break;
            }

            while (running_.load(std::memory_order_acquire) &&
                   !exitRequested_.load(std::memory_order_acquire)) {
                const DWORD waitRes = WaitForSingleObject(timer, INFINITE);
                if (waitRes != WAIT_OBJECT_0) {
                    break;
                }

                if (running_.load(std::memory_order_acquire) &&
                    !exitRequested_.load(std::memory_order_acquire)) {
                    sendSingleClick(cfg.rightButton);
                    clickCount_.fetch_add(1, std::memory_order_relaxed);
                }
            }

            CancelWaitableTimer(timer);
        }
    }

    CloseHandle(timer);
}
