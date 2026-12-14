#pragma once

#include <chrono>
#include <string>

namespace gett1::updates
{
inline constexpr auto checkInterval = std::chrono::hours(24);

struct UpdateSettings
{
    bool automatic = true;
    std::chrono::system_clock::time_point lastCheck{};
    std::chrono::system_clock::time_point remindAfter{};
    std::string remindedVersion;
    std::string skippedVersion;
};
}
