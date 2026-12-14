#pragma once

#include "UpdateSettings.h"

#include <functional>
#include <memory>
#include <optional>
#include <atomic>
#include <string>
#include <string_view>
#include <vector>

namespace gett1::updates
{
inline constexpr size_t manifestLimit = 16 * 1024;

enum class State { idle, checking, upToDate, available, offline, connectionError,
                   invalidResponse, disabled };

struct Product
{
    std::string product, edition, installedVersion, endpoint, downloadPage;
};

struct Manifest
{
    std::string version, downloadUrl, releaseDate;
    std::vector<std::string> notes;
};

struct Snapshot
{
    State state = State::idle;
    bool ready = false;
    bool automatic = true;
    bool notify = false;
    bool settingsSaved = true;
    std::optional<Manifest> update;
};

struct Response
{
    State state = State::connectionError;
    std::string body;
};

using Clock = std::chrono::system_clock;
struct Dependencies
{
    std::function<Response(const std::atomic_bool&, std::string_view)> fetch;
    std::function<std::string()> load;
    std::function<bool(const std::string&)> save;
    std::function<Clock::time_point()> now = [] { return Clock::now(); };
};

std::optional<Manifest> parseManifest(std::string_view, const Product&);
bool isNewerStable(std::string_view remote, std::string_view installed);
Response fetchHttps(const std::atomic_bool&, std::string_view);

class UpdateChecker
{
public:
    UpdateChecker(Product, Dependencies);
    ~UpdateChecker();

    UpdateChecker(const UpdateChecker&) = delete;
    UpdateChecker& operator=(const UpdateChecker&) = delete;

    Snapshot snapshot() const;
    void checkAutomatically();
    void checkManually();
    void setAutomatic(bool);
    void remindLater(std::string version);
    void skipVersion(std::string version);

private:
    struct Worker;
    std::unique_ptr<Worker> worker;
};
}
