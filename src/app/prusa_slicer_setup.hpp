#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>

namespace ms {
enum class PrusaSetupPhase : int { Idle, CheckingRelease, Downloading, Extracting };

struct PrusaSetupProgress {
    std::atomic_uint64_t bytesReceived{0};
    std::atomic_uint64_t bytesTotal{0};
    std::atomic<PrusaSetupPhase> phase{PrusaSetupPhase::Idle};
};

std::filesystem::path downloadAndInstallPrusaSlicer(
    const std::filesystem::path& projectRoot,
    const std::atomic_bool& cancel,
    PrusaSetupProgress& progress);
}
