#pragma once
#include <span>
#include <string>

// The language of the editor. The English text in the code is also the key:
// a text without a translation stays English.
namespace Language {
    struct Text { const char *english, *chinese; };
    std::span<const Text> Table();
    void Attach(); // Before the layout file is read. ImGui saves the choice there.
    void AddFont(float size); // Behind the main font, for the characters it lacks.
    extern const char* const NativeName; // "Chinese", written in Chinese.
    bool Available(); // False on a computer without a Chinese font.
    bool Chinese();
    void Choose(bool chinese);
    std::string Line(const std::string& text); // A log line, with or without a [TAG].
}

const char* Tr(const char* english); // Text to read.
const char* Label(const char* english); // Text on a widget. A shared translation keeps its own identity.
