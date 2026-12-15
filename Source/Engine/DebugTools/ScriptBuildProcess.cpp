#include "Engine/DebugTools/ScriptBuildProcess.h"

#if ENGINE_DEBUG_TOOLS

#include <format>
#include <system_error>

#include <Windows.h>

#include "Engine/DebugTools/ExternalEditor.h"
#include "Engine/DebugTools/ScriptAutoReload.h"
#include "Engine/Utility/FileRead.h"
#include "Engine/Utility/StringConvert.h"

namespace Engine {
    struct ScriptBuildProcess::State final {
        HANDLE m_job = nullptr;
        HANDLE m_process = nullptr;
        std::filesystem::path m_logFile;
        std::chrono::steady_clock::time_point m_start{};

        State() = default;
        State(const State&) = delete;
        State& operator=(const State&) = delete;
        ~State() { CloseRun(); }

        /// @brief 走らせた物の持ち手を閉じる（ジョブを閉じると、まだ走っている MSBuild と子は止まる）。
        void CloseRun() {
            if (m_process != nullptr) {
                ::CloseHandle(m_process);
                m_process = nullptr;
            }
            if (m_job != nullptr) {
                ::CloseHandle(m_job);
                m_job = nullptr;
            }
        }
    };

    ScriptBuildProcess::ScriptBuildProcess() : m_state(std::make_unique<State>()) {}

    ScriptBuildProcess::~ScriptBuildProcess() = default;

    bool ScriptBuildProcess::Start(const Request& request, std::string& outError) {
        State& state = *m_state;
        if (state.m_process != nullptr) {
            outError = "a script build is already running";
            return false;
        }
        std::error_code error;
        std::filesystem::create_directories(request.m_logFile.parent_path(), error);
        std::filesystem::remove(request.m_logFile, error);
        // 引数（shell を通さない。/nodeReuse:false で、終わった後に MSBuild の手伝いのプロセスを残さない。参照する Engine はビルドしない）
        std::wstring commandLine = QuoteCommandLineArgument(request.m_msBuild.native());
        const std::wstring arguments[] = {
            request.m_project.native(),
            L"/nologo",
            L"/m",
            L"/nodeReuse:false",
            L"/noConsoleLogger",
            L"/t:Build",
            L"/p:Configuration=" + std::wstring(request.m_configuration.begin(), request.m_configuration.end()), // 構成の名前は ASCII
            L"/p:Platform=x64",
            L"/p:BuildProjectReferences=false",
            L"/flp:LogFile=" + request.m_logFile.native() + L";Encoding=UTF-8;Verbosity=minimal",
        };
        for (const std::wstring& argument : arguments) {
            commandLine += L' ';
            commandLine += QuoteCommandLineArgument(argument);
        }
        HANDLE job = ::CreateJobObjectW(nullptr, nullptr);
        if (job == nullptr) {
            outError = std::format("CreateJobObject failed (error {})", ::GetLastError());
            return false;
        }
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
        limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (::SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof(limit)) == FALSE) {
            outError = std::format("SetInformationJobObject failed (error {})", ::GetLastError());
            ::CloseHandle(job);
            return false;
        }
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        // 止めた形で作り、ジョブに入れてから動かす（子もジョブに入る）
        const std::wstring workingDirectory = request.m_project.parent_path().native();
        if (::CreateProcessW(request.m_msBuild.c_str(), commandLine.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, workingDirectory.c_str(), &startup,
                &process) == FALSE) {
            outError = std::format("CreateProcess failed (error {}): {}", ::GetLastError(), PathToUtf8(request.m_msBuild));
            ::CloseHandle(job);
            return false;
        }
        if (::AssignProcessToJobObject(job, process.hProcess) == FALSE) {
            outError = std::format("AssignProcessToJobObject failed (error {})", ::GetLastError());
            ::TerminateProcess(process.hProcess, 1);
            ::CloseHandle(process.hThread);
            ::CloseHandle(process.hProcess);
            ::CloseHandle(job);
            return false;
        }
        ::ResumeThread(process.hThread);
        ::CloseHandle(process.hThread);
        state.m_job = job;
        state.m_process = process.hProcess;
        state.m_logFile = request.m_logFile;
        state.m_start = std::chrono::steady_clock::now();
        return true;
    }

    bool ScriptBuildProcess::IsRunning() const { return m_state->m_process != nullptr; }

    std::optional<ScriptBuildProcess::Result> ScriptBuildProcess::Poll() {
        State& state = *m_state;
        if (state.m_process == nullptr || ::WaitForSingleObject(state.m_process, 0) != WAIT_OBJECT_0) {
            return std::nullopt;
        }
        DWORD exitCode = 1;
        ::GetExitCodeProcess(state.m_process, &exitCode);
        Result result;
        result.m_exitCode = exitCode;
        result.m_isSucceeded = exitCode == 0;
        result.m_elapsed = std::chrono::steady_clock::now() - state.m_start;
        if (const std::optional<std::string> log = TryReadFile(state.m_logFile)) {
            result.m_errorLines = ExtractBuildErrorLines(*log);
        }
        state.CloseRun();
        return result;
    }
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
