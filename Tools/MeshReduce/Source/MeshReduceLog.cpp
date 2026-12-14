// Engine::Logger::Write の道具の版（Engine/Utility/Logger.cpp の代わりにビルドする）。
// Engine の部品（JSON、WIC の画像の読みなど）と道具の読み書きが出すログの行を、標準エラーに UTF-8 で出す（コンソールで読めるように。
// Engine の版は OutputDebugStringW にだけ出す）。ログの溜め（ENGINE_DEBUG_TOOLS のログの窓の物）は持たない（道具に窓は無い）。

#include "Engine/Utility/Logger.h"

#include <cstdio>
#include <string>

namespace Engine {
    namespace {
        /// @brief 重大度をログの接頭辞に変える（Engine の版と同じ字）。
        std::string_view ToPrefix(LogLevel level) {
            switch (level) {
            case LogLevel::Info:  return "[Info] ";
            case LogLevel::Warn:  return "[Warn] ";
            case LogLevel::Error: return "[Error] ";
            }
            return "[?] ";
        }
    } // namespace

    void Logger::Write(LogLevel level, std::string_view origin, std::string_view message) {
        std::string line;
        line.reserve(origin.size() + message.size() + 16);
        line += ToPrefix(level);
        line += origin;
        line += ": ";
        line += message;
        line += '\n';
        // 1 行を 1 回の fwrite で出す（CRT が FILE ごとに鍵を取るので、ほかのスレッドの行と混ざらない）
        std::fwrite(line.data(), 1, line.size(), stderr);
        std::fflush(stderr);
    }
} // namespace Engine
