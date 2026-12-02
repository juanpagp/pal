#include <fstream>
#include <iostream>
#include <mutex>
#include <pal/core/core.h>

namespace pal {
double Clock::tick() noexcept {
    auto now = Source::now();
    double elapsed = previous_ ? std::chrono::duration<double>(now - *previous_).count() : 0;
    previous_ = now;
    return elapsed;
}
Result<Bytes> readFile(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    auto n = stream.tellg();
    if (n < 0)
        return fail(ErrorCategory::asset, ErrorCode::io, "Cannot open " + path.string());
    Bytes data(static_cast<std::size_t>(n));
    stream.seekg(0);
    if (!stream.read(reinterpret_cast<char*>(data.data()), n))
        return fail(ErrorCategory::asset, ErrorCode::io, "Cannot read " + path.string());
    return data;
}
void log(LogLevel level, std::string_view message) {
    constexpr std::string_view levels[] = {"info", "warning", "error"};
    static std::mutex mutex;
    std::lock_guard lock(mutex);
    std::clog << "PAL [" << levels[static_cast<int>(level)] << "] " << message << '\n';
}
} // namespace pal
