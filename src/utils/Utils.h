#pragma once

#ifndef __APPLE__
#include <charconv>
#endif
#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <clap/stream.h>

namespace stfefane::utils {

constexpr auto kPI = std::numbers::pi_v<float>;
constexpr auto kTWO_PI = 2.f * kPI;
constexpr auto kPI_64 = std::numbers::pi_v<double>;
constexpr auto kTWO_PI_64 = 2. * kPI_64;

template<typename FLOATING_TYPE>
[[nodiscard]] bool almostEqual(FLOATING_TYPE a, FLOATING_TYPE b) {
    constexpr auto kEpsilon = static_cast<FLOATING_TYPE>(1e-12);
    return std::fabs(a - b) < kEpsilon;
}

// Parses the number at the beginning of the string (leading spaces allowed, e.g. " 12 dB" -> 12).
// Returns nothing if there's no number: never throws, it's called from noexcept host callbacks.
[[nodiscard]] inline std::optional<double> stringToDouble(const std::string& str) {
    const auto start = str.find_first_not_of(' ');
    if (start == std::string::npos) {
        return std::nullopt;
    }
#ifdef __APPLE__
    // std::from_chars for floating point needs macOS 13.3.
    const char* begin = str.c_str() + start;
    char* end = nullptr;
    const double result = std::strtod(begin, &end);
    if (end == begin) {
        return std::nullopt;
    }
    return result;
#else
    // from_chars doesn't accept a leading '+'.
    const char* begin = str.c_str() + start + (str[start] == '+' ? 1 : 0);
    double result = 0.0;
    if (auto [ptr, ec] = std::from_chars(begin, str.c_str() + str.size(), result); ec != std::errc{}) {
        return std::nullopt;
    }
    return result;
#endif
}

[[nodiscard]] inline double dbToLinear(double dB) {
    return std::pow(10.0, dB / 20.0);
}

[[nodiscard]] inline double linearToDB(double linear) {
    return 20.0 * std::log10(std::max(linear, 1e-10));
}

// Define a concept to check if a type is a range
template <typename T>
concept Range = requires(T t) {
    std::ranges::begin(t);
    std::ranges::end(t);
};

template <Range R>
std::string rangeValues(const R& r, const std::string_view sep = ", ") {
    std::stringstream ss;
    ss << "[";
    std::ranges::for_each(r, [&](const auto& v) {
        ss << v << sep;
    });
    // Remove the last separator
    ss.seekp(- static_cast<std::stringstream::off_type>(sep.size()), std::stringstream::end);
    ss << "]";
    return ss.str();
}

inline bool writeToClapStream(const std::string& str, const clap_ostream* stream) {
    if (!stream || !stream->write) {
        return false;
    }

    // CLAP streams may have size limitations, so we need to write in chunks
    const auto* buffer = str.data();

    auto remaining = str.size();
    while (remaining > 0) {
        // Try to write remaining bytes
        const auto written = stream->write(stream, buffer + (str.size() - remaining), remaining);
        // -1 is an error, 0 means the host can't take more: stop instead of looping forever.
        if (written <= 0) {
            return false;
        }
        remaining -= written;
    }

    return true;
}

inline std::optional<std::vector<char>> readFromClapStream(const clap_istream* stream) {
    if (!stream || !stream->read) {
        return std::nullopt;
    }

    // Read the JSON string from the stream in chunks
    constexpr auto chunkSize = 4096;
    std::vector<char> buffer;
    buffer.reserve(chunkSize);
    char chunk[chunkSize];

    while (true) {
        int64_t bytesRead = stream->read(stream, chunk, chunkSize);
        if (bytesRead < 0) {
            return std::nullopt; // Read error
        }
        if (bytesRead == 0) {
            break; // End of stream
        }
        buffer.insert(buffer.end(), chunk, chunk + bytesRead);
    }

    // No state to load but I guess that's ok
    if (buffer.empty()) {
        return std::nullopt;
    }

    buffer.push_back('\0'); // Ensure buffer is null-terminated
    return buffer;
}

}