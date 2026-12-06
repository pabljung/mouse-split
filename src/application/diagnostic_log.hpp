#pragma once

#include "platform/win32/session.hpp"

#include <array>
#include <filesystem>
#include <mutex>

namespace ms {

struct TraceSnapshot {
    std::uint64_t first;
    std::uint64_t next;
    std::vector<RunEvent> events;
};

class DiagnosticLog {
public:
    void add(RunEvent event);
    TraceSnapshot read(std::uint64_t from);

private:
    static constexpr std::size_t capacity = 16384;
    std::vector<RunEvent> events_{capacity};
    std::mutex mutex_;
    std::uint64_t next_ = 0;
};

std::wstring describe_event(const RunEvent& event);
void export_diagnostic_csv(const std::filesystem::path& path, const TraceSnapshot& snapshot);

}  // namespace ms
