#include "DebugConsole.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <iostream>
#include <utility>

void DebugConsole::Start()
{
    reader_ = std::jthread([this](std::stop_token stop) { ReadLoop(stop); });
}

DebugConsole::~DebugConsole()
{
    if (!reader_.joinable()) return;
    reader_.request_stop();
    // A stop token wakes the response wait but not a synchronous ReadFile.
    // Retry to cover shutdown between the stop check and entry into ReadFile.
    const HANDLE reader = reader_.native_handle();
    while (WaitForSingleObject(reader, 10) == WAIT_TIMEOUT)
        CancelSynchronousIo(reader);
    reader_.join();
}

bool DebugConsole::Submit(std::string line, std::stop_token stop)
{
    std::unique_lock lock(mutex_);
    pending_.emplace(std::move(line));
    if (!ready_.wait(lock, stop, [&] { return response_.has_value(); })) return false;
    auto message = std::move(*response_);
    response_.reset();
    lock.unlock();

    if (!message.empty()) std::cout << message << '\n' << std::flush;
    return !stop.stop_requested();
}

void DebugConsole::ReadLoop(std::stop_token stop)
{
    const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    if (!input || input == INVALID_HANDLE_VALUE) return;
    DWORD mode;
    const bool interactive = GetConsoleMode(input, &mode) != FALSE;
    std::cout << "\nLTC + SSAO | Type help for commands, info for settings, quit to exit.\n"
              << std::flush;
    auto prompt = [&] { if (interactive) std::cout << "> " << std::flush; };
    prompt();
    std::string line;
    char buffer[2048];
    while (!stop.stop_requested()) {
        DWORD count = 0;
        const bool ok = ReadFile(input, buffer, sizeof(buffer), &count, nullptr) != FALSE;
        if (!ok || count == 0) {
            if (!line.empty() && !stop.stop_requested()) Submit(std::move(line), stop);
            break;
        }
        for (DWORD i = 0; i < count && !stop.stop_requested(); ++i) {
            if (buffer[i] == '\n') {
                if (!Submit(std::move(line), stop)) return;
                line.clear();
                prompt();
            } else if (buffer[i] != '\r' && line.size() <= 1024) {
                // Keep one excess byte so the parser rejects the whole oversized line.
                line.push_back(buffer[i]);
            }
        }
    }
}

bool DebugConsole::Pump(Camera& camera, Scene& scene)
{
    std::string line;
    {
        std::lock_guard lock(mutex_);
        if (!pending_) return false;
        line = std::move(*pending_);
        pending_.reset();
    }

    auto message = parser_.Execute(line, camera, scene);
    {
        std::lock_guard lock(mutex_);
        response_.emplace(std::move(message));
    }
    ready_.notify_one();
    return parser_.QuitRequested();
}
