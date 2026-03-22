#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>

class ClickerEngine {
public:
    struct Config {
        int intervalMs = 10;   // -1: run forever at 0ms, 0: auto-stop after 30s, >0: periodic
        bool rightButton = false;
    };

    ClickerEngine();
    ~ClickerEngine();

    void setConfig(const Config& cfg);
    Config getConfig() const;

    void start();
    void stop();
    void toggle();

    bool isRunning() const;
    std::uint64_t clickCount() const;

    void setAutoStopCallback(std::function<void()> cb);

private:
    void workerLoop();
    static void sendSingleClick(bool rightButton);

    mutable std::mutex configMutex_;
    Config config_;

    std::atomic<bool> running_{false};
    std::atomic<bool> exitRequested_{false};
    std::atomic<std::uint64_t> clickCount_{0};

    std::mutex stateMutex_;
    std::condition_variable stateCv_;

    std::mutex callbackMutex_;
    std::function<void()> autoStopCallback_;

    std::thread worker_;
};
