#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace ssp_safety
{
    // Deliberately far above any sensible audio level. This is a fault detector,
    // not a musical limiter or an alternative gain law.
    constexpr float maxInternalMagnitude = 1.0e6f;
    static_assert(sizeof(float) == sizeof(std::uint32_t) && std::numeric_limits<float>::is_iec559);

    inline bool finite(float x) noexcept
    {
        std::uint32_t bits;
        std::memcpy(&bits, &x, sizeof bits);
        return (bits & 0x7f800000u) != 0x7f800000u;
    }
    inline bool inRange(float x, float lo, float hi) noexcept
    {
        return finite(x) && x >= lo && x <= hi;
    }
    inline bool safeSample(float x) noexcept
    {
        return inRange(x, -maxInternalMagnitude, maxInternalMagnitude);
    }
    struct ReadPosition { int first, second; float fraction; };

    // Keep the 1.1.0 float delay calculation; do the wrap in double and
    // independently guarantee valid indices. No unvalidated float-to-int cast.
    inline bool readPosition(int write, int size, float delay, ReadPosition& out) noexcept
    {
        if (size <= 1 || write < 0 || write >= size || !finite(delay)
            || delay < 0.0f || static_cast<double>(delay) >= static_cast<double>(size))
            return false;
        double position = static_cast<double>(write) - static_cast<double>(delay);
        if (position < 0.0) position += static_cast<double>(size);
        // If an extremely tiny positive delay rounds the double to size,
        // wrap again rather than relying on its precision.
        if (position >= static_cast<double>(size)) position -= static_cast<double>(size);
        const int base = static_cast<int>(position);
        if (base < 0 || base >= size) return false;
        out = { base, base == size - 1 ? 0 : base + 1,
                static_cast<float>(position - static_cast<double>(base)) };
        return true;
    }
}
