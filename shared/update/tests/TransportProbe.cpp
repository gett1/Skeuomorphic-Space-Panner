#include "../UpdateChecker.h"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>

int main(int argc, char** argv)
{
    using namespace gett1::updates;
    const auto cancelAfter = argc > 1 ? std::atoi(argv[1]) : 0;
    const auto endpoint = argc > 2 ? std::string_view(argv[2])
        : "https://raw.githubusercontent.com/gett1/Skeuomorphic-Space-Panner/main/update.json";
    std::atomic_bool cancelled{ false };
    std::thread cancellation;
    if (cancelAfter > 0)
    {
        cancellation = std::thread([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(cancelAfter));
            cancelled = true;
        });
    }
    const auto before = std::chrono::steady_clock::now();
    const auto response = fetchHttps(cancelled, endpoint);
    const auto elapsed = std::chrono::steady_clock::now() - before;
    if (cancellation.joinable())
        cancellation.join();
    std::cout << static_cast<int>(response.state) << ' '
              << std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count() << '\n';
}
