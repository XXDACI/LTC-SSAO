#pragma once
#include "CommandParser.h"
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>

class DebugConsole {
public:
    void Start();
    ~DebugConsole();

    // Called only from the FreeGLUT thread. True requests a clean exit.
    bool Pump(Camera& camera, Scene& scene);

private:
    void ReadLoop(std::stop_token stop);
    bool Submit(std::string line, std::stop_token stop);

    CommandParser parser_;
    std::mutex mutex_;
    std::condition_variable_any ready_;
    // A one-slot queue keeps the next prompt behind the response to the last line.
    std::optional<std::string> pending_;
    std::optional<std::string> response_;
    std::jthread reader_;
};
