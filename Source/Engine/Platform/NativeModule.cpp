#include "Engine/Platform/NativeModule.h"

#include <format>

#include <Windows.h>

namespace Engine {
    std::optional<NativeModule> LoadNativeModule(const std::filesystem::path& path, std::string& outError) {
        const HMODULE module = ::LoadLibraryW(path.c_str());
        if (module == nullptr) {
            outError = std::format("LoadLibrary failed (error {})", ::GetLastError());
            return std::nullopt;
        }
        return NativeModule{ reinterpret_cast<const void*>(module) };
    }

    void* FindNativeModuleFunction(NativeModule module, const char* name) {
        if (module.m_base == nullptr) {
            return nullptr;
        }
        const HMODULE handle = reinterpret_cast<HMODULE>(const_cast<void*>(module.m_base));
        return reinterpret_cast<void*>(::GetProcAddress(handle, name));
    }

    const void* FindNativeModuleBaseOf(const void* address) {
        HMODULE module = nullptr;
        if (address == nullptr ||
            ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(address), &module) == FALSE) {
            return nullptr;
        }
        return reinterpret_cast<const void*>(module);
    }

    unsigned long GetCurrentProcessNumber() { return ::GetCurrentProcessId(); }
} // namespace Engine
