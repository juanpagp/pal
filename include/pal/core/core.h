#pragma once
#include <chrono>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <pal/core/version.h>
#include <span>
#include <string>
#include <vector>

namespace pal {
enum class ErrorCategory { core, scene, platform, render, app, asset };
enum class ErrorCode {
    invalidState,
    invalidArgument,
    staleHandle,
    duplicate,
    busy,
    featureUnavailable,
    backendFailure,
    io
};
struct Error {
    ErrorCategory category;
    ErrorCode code;
    std::string message;
    std::optional<std::string> backend;
};
template <class T> using Result = std::expected<T, Error>;
using Status = Result<void>;
inline auto fail(ErrorCategory category, ErrorCode code, std::string message,
                 std::optional<std::string> backend = {}) {
    return std::unexpected(Error{category, code, std::move(message), std::move(backend)});
}
using Bytes = std::vector<std::byte>;
PAL_API Result<Bytes> readFile(const std::filesystem::path& path);
enum class LogLevel { info, warning, error };
using Logger = std::function<void(LogLevel, std::string_view)>;
PAL_API void log(LogLevel level, std::string_view message);

/// Monotonic seconds since the previous tick. The first tick returns zero.
class PAL_API Clock {
    using Source = std::chrono::steady_clock;
    std::optional<Source::time_point> previous_;

  public:
    double tick() noexcept;
    void reset() noexcept { previous_.reset(); }
};
class Timer {
    using Source = std::chrono::steady_clock;
    Source::time_point start_ = Source::now();

  public:
    void reset() noexcept { start_ = Source::now(); }
    double elapsed() const noexcept { return std::chrono::duration<double>(Source::now() - start_).count(); }
};

struct Extent {
    unsigned width{}, height{};
    bool operator==(const Extent&) const = default;
};
} // namespace pal
