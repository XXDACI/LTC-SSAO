#pragma once
#include <deque>
#include <filesystem>
#include <string>

class Camera;
struct Scene;

class CommandParser {
public:
    explicit CommandParser(std::filesystem::path directory = "presets");
    std::string Execute(const std::string& line, Camera& camera, Scene& scene);
    bool QuitRequested() const { return quit_; }

private:
    std::filesystem::path directory_;
    std::deque<std::string> history_;
    bool quit_ = false;
};
