// Rapport de plantage : une faute grave (accès mémoire, pile épuisée, abort, exception non rattrapée) est écrite dans le
// journal avec la pile d'appels, en adresses relatives au module (à traduire avec llvm-symbolizer sur l'exécutable).
#include "CrashReport.hpp"

#include <csignal>
#include <cstdint>
#include <cstdio>
#include <exception>

#include <spdlog/spdlog.h>

#include "afl/core/Log.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#endif

namespace afl_game {
namespace {

#ifdef _WIN32
void writeStack(void* const* frames, unsigned count) {
    for (unsigned i = 0; i < count; ++i) {
        HMODULE module = nullptr;
        char name[MAX_PATH] = "?";
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               static_cast<LPCSTR>(frames[i]), &module) && module) {
            GetModuleFileNameA(module, name, MAX_PATH);
        }
        const auto offset = reinterpret_cast<uintptr_t>(frames[i]) - reinterpret_cast<uintptr_t>(module);
        AFL_ERROR("  #{:02} {}+0x{:x}", i, name, offset);
    }
}

void writeHere(const char* what) {
    AFL_ERROR("Plantage : {}", what);
    void* frames[48];
    writeStack(frames, RtlCaptureStackBackTrace(1, 48, frames, nullptr));
    spdlog::default_logger()->flush();
}

LONG WINAPI onFault(EXCEPTION_POINTERS* info) {
    const auto* record = info->ExceptionRecord;
    HMODULE module = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       static_cast<LPCSTR>(record->ExceptionAddress), &module);
    AFL_ERROR("Plantage : exception 0x{:08x} à +0x{:x}{}", static_cast<unsigned>(record->ExceptionCode),
              reinterpret_cast<uintptr_t>(record->ExceptionAddress) - reinterpret_cast<uintptr_t>(module),
              record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2
                  ? (record->ExceptionInformation[0] ? " (écriture)" : " (lecture)")
                  : "");
    // Pile : depuis le gestionnaire (les premières lignes sont celles du système), puis le code fautif.
    void* frames[64];
    writeStack(frames, RtlCaptureStackBackTrace(0, 64, frames, nullptr));
    spdlog::default_logger()->flush();
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

} // namespace

void installCrashReport() {
#ifdef _WIN32
    SetUnhandledExceptionFilter(onFault);
    // Pile épuisée : il faut un peu de place pour écrire le rapport.
    ULONG reserve = 64 * 1024;
    SetThreadStackGuarantee(&reserve);
    std::signal(SIGABRT, [](int) { writeHere("abort"); });
    std::set_terminate([] {
        try {
            if (const auto e = std::current_exception()) std::rethrow_exception(e);
            writeHere("terminate sans exception");
        } catch (const std::exception& e) {
            AFL_ERROR("Exception non rattrapée : {}", e.what());
            writeHere("terminate");
        } catch (...) {
            writeHere("terminate (exception inconnue)");
        }
        std::_Exit(3);
    });
#endif
}

long long processMemoryMb() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters{};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) return static_cast<long long>(counters.WorkingSetSize >> 20);
#endif
    return -1;
}

} // namespace afl_game
