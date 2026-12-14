#include "UpdateChecker.h"
#include "vendor/json.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <set>
#include <thread>
#include <utility>

namespace gett1::updates
{
namespace
{
using Json = nlohmann::json;

struct Version
{
    std::array<unsigned, 3> numbers{};
    bool stable = true;
};

std::optional<Version> parseVersion(std::string_view input)
{
    Version version;
    const auto suffix = input.find('-');
    auto numeric = input.substr(0, suffix);
    for (size_t i = 0; i < version.numbers.size(); ++i)
    {
        const auto separator = numeric.find('.');
        if ((i == 2) != (separator == numeric.npos))
            return {};
        const auto part = numeric.substr(0, separator);
        if (part.empty() || (part.size() > 1 && part.front() == '0'))
            return {};
        const auto end = part.data() + part.size();
        const auto parsed = std::from_chars(part.data(), end, version.numbers[i]);
        if (parsed.ec != std::errc{} || parsed.ptr != end)
            return {};
        if (separator != numeric.npos)
            numeric.remove_prefix(separator + 1);
    }
    if (suffix == input.npos)
        return version;

    std::string lower(input.substr(suffix + 1));
    std::transform(lower.begin(), lower.end(), lower.begin(), [](char ch) {
        return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch + ('a' - 'A')) : ch;
    });
    auto prerelease = std::string_view(lower);
    for (auto prefix : { std::string_view("rc"), std::string_view("beta"), std::string_view("alpha") })
    {
        if (!prerelease.starts_with(prefix))
            continue;
        prerelease.remove_prefix(prefix.size());
        const bool numbered = !prerelease.empty();
        if (numbered && prerelease.front() == '.')
            prerelease.remove_prefix(1);
        unsigned serial = 0;
        if (numbered)
        {
            if (prerelease.empty())
                return {};
            const auto end = prerelease.data() + prerelease.size();
            const auto parsed = std::from_chars(prerelease.data(), end, serial);
            if (parsed.ec != std::errc{} || parsed.ptr != end)
                return {};
        }
        version.stable = false;
        return version;
    }
    return {};
}

bool validDate(const std::string& date)
{
    if (date.size() != 10 || date[4] != '-' || date[7] != '-')
        return false;
    auto read = [&date](int start, int count) {
        const auto* begin = date.data() + start;
        int value{};
        const auto parsed = std::from_chars(begin, begin + count, value);
        return parsed.ec == std::errc{} && parsed.ptr == begin + count ? value : -1;
    };
    const auto year = read(0, 4);
    return year > 0 && std::chrono::year_month_day(std::chrono::year(year),
        std::chrono::month(static_cast<unsigned>(read(5, 2))),
        std::chrono::day(static_cast<unsigned>(read(8, 2)))).ok();
}

Json boundedJson(std::string_view input)
{
    if (input.empty() || input.size() > manifestLimit)
        return Json::value_t::discarded;

    bool valid = true;
    std::array<std::set<std::string>, 8> members;
    const auto check = [&](int depth, Json::parse_event_t event, Json& value) {
        if (depth < 0 || depth >= static_cast<int>(members.size()))
            return valid = false;
        const auto index = static_cast<size_t>(depth);
        if (event == Json::parse_event_t::object_start && index + 1 < members.size())
            members[index + 1].clear();
        if (event == Json::parse_event_t::key && !members[index].insert(value.get<std::string>()).second)
            return valid = false;
        return true;
    };
    auto result = Json::parse(input, check, false);
    return valid ? std::move(result) : Json(Json::value_t::discarded);
}

Clock::time_point timeFromJson(const Json& json, const char* key)
{
    const auto it = json.find(key);
    if (it == json.end() || !it->is_number_integer() || (it->is_number_unsigned() && *it > 4102444800LL))
        return {};
    const auto seconds = it->get<int64_t>();
    return seconds > 0 && seconds <= 4102444800LL ? Clock::time_point(std::chrono::seconds(seconds))
                                                   : Clock::time_point{};
}

auto secondsSinceEpoch(Clock::time_point value)
{
    return std::chrono::duration_cast<std::chrono::seconds>(value.time_since_epoch()).count();
}
}

bool isNewerStable(std::string_view remote, std::string_view installed)
{
    const auto latest = parseVersion(remote);
    const auto current = parseVersion(installed);
    return latest && current && latest->stable
        && (latest->numbers > current->numbers || (latest->numbers == current->numbers && !current->stable));
}

std::optional<Manifest> parseManifest(std::string_view body, const Product& product)
{
    const auto json = boundedJson(body);
    if (!json.is_object())
        return {};
    const auto string = [&json](const char* key) {
        const auto it = json.find(key);
        return it != json.end() && it->is_string() ? it->get<std::string>() : std::string{};
    };
    const auto schema = json.find("schemaVersion");
    if (schema == json.end() || !schema->is_number_integer() || *schema != 1
        || string("product") != product.product || string("edition") != product.edition
        || string("channel") != "stable" || !validDate(string("releaseDate")))
        return {};

    Manifest result { string("latestVersion"), string("downloadUrl"), string("releaseDate"), {} };
    const auto version = parseVersion(result.version);
    if (!version || !version->stable || result.downloadUrl != product.downloadPage
        || !result.downloadUrl.starts_with("https://"))
        return {};

    const auto notes = json.find("releaseNotes");
    if (notes == json.end() || !notes->is_array() || notes->empty() || notes->size() > 8)
        return {};
    for (const auto& note : *notes)
    {
        if (!note.is_string())
            return {};
        auto line = note.get<std::string>();
        if (line.empty() || line.size() > 160
            || std::any_of(line.begin(), line.end(), [](unsigned char ch) { return ch < 32 || ch == 127; }))
            return {};
        result.notes.push_back(std::move(line));
    }
    return result;
}

struct UpdateChecker::Worker
{
    enum class Action { automatic, manual, enable, disable, remind, skip };
    struct Command { Action action; std::string version; };

    Worker(Product info, Dependencies services)
        : product(std::move(info)), dependencies(std::move(services)),
          thread([this] { run(stopping); })
    {
    }

    ~Worker()
    {
        {
            std::lock_guard lock(mutex);
            stopping.store(true, std::memory_order_relaxed);
            requestCancelled.store(true, std::memory_order_relaxed);
        }
        pending.notify_one();
        thread.join();
    }

    void post(Action action, std::string version = {})
    {
        {
            std::lock_guard lock(mutex);
            if (action == Action::automatic || action == Action::manual)
            {
                if (inFlight || (!commands.empty() && commands.back().action == action))
                    return;
            }
            if (action == Action::disable && automaticInFlight)
                requestCancelled.store(true, std::memory_order_relaxed);
            commands.push_back({ action, std::move(version) });
        }
        pending.notify_one();
    }

    Snapshot read() const
    {
        std::lock_guard lock(mutex);
        return published;
    }

private:
    void publish()
    {
        const auto now = dependencies.now();
        const auto notify = latest && settings.skippedVersion != latest->version
            && (settings.remindedVersion != latest->version || now >= settings.remindAfter);
        std::lock_guard lock(mutex);
        published = { state, true, settings.automatic, notify, settingsSaved, latest };
    }

    void restore()
    {
        const auto json = boundedJson(dependencies.load());
        if (!json.is_object() || json.value("format", Json{}) != 1)
            return;
        const auto readString = [&json](const char* key) {
            const auto it = json.find(key);
            return it != json.end() && it->is_string() ? it->get<std::string>() : std::string{};
        };
        const auto automatic = json.find("automatic");
        if (automatic != json.end() && automatic->is_boolean())
            settings.automatic = automatic->get<bool>();
        settings.lastCheck = timeFromJson(json, "lastCheck");
        settings.remindAfter = timeFromJson(json, "remindAfter");
        settings.remindedVersion = readString("remindedVersion");
        settings.skippedVersion = readString("skippedVersion");
        const auto it = json.find("manifest");
        if (it != json.end() && it->is_object())
        {
            if (auto parsed = parseManifest(it->dump(), product))
            {
                cached = *it;
                if (isNewerStable(parsed->version, product.installedVersion))
                    latest = std::move(parsed);
                state = latest ? State::available : State::upToDate;
            }
        }
        if (!settings.automatic)
            state = State::disabled;
    }

    void save()
    {
        const Json json = { { "format", 1 }, { "automatic", settings.automatic },
            { "lastCheck", secondsSinceEpoch(settings.lastCheck) },
            { "remindAfter", secondsSinceEpoch(settings.remindAfter) },
            { "remindedVersion", settings.remindedVersion },
            { "skippedVersion", settings.skippedVersion }, { "manifest", cached } };
        settingsSaved = dependencies.save(json.dump());
    }

    void check(bool manual)
    {
        const auto now = dependencies.now();
        if (!manual && (!settings.automatic || (settings.lastCheck != Clock::time_point{} && now >= settings.lastCheck
                                                && now - settings.lastCheck < checkInterval)))
            return;

        {
            std::lock_guard lock(mutex);
            if (stopping.load(std::memory_order_relaxed)
                || (!manual && std::any_of(commands.begin(), commands.end(), [](const auto& command) {
                        return command.action == Action::disable;
                    })))
                return;
            inFlight = true;
            automaticInFlight = !manual;
            requestCancelled.store(false, std::memory_order_relaxed);
        }
        settings.lastCheck = now;
        state = State::checking;
        publish();
        save();
        auto response = dependencies.fetch(requestCancelled, product.endpoint);
        if (requestCancelled.load(std::memory_order_relaxed))
            return;
        state = response.state;
        if (state == State::idle)
        {
            if (auto parsed = parseManifest(response.body, product))
            {
                cached = { { "schemaVersion", 1 }, { "product", product.product },
                           { "edition", product.edition }, { "channel", "stable" },
                           { "releaseDate", parsed->releaseDate }, { "latestVersion", parsed->version },
                           { "downloadUrl", parsed->downloadUrl }, { "releaseNotes", parsed->notes } };
                latest = isNewerStable(parsed->version, product.installedVersion)
                    ? std::move(parsed) : std::nullopt;
                state = latest ? State::available : State::upToDate;
            }
            else
                state = State::invalidResponse;
        }
        save();
    }

    void run(const std::atomic_bool& stop)
    {
        restore();
        publish();
        while (true)
        {
            Command command;
            {
                std::unique_lock lock(mutex);
                pending.wait(lock, [this] { return stopping.load(std::memory_order_relaxed) || !commands.empty(); });
                if (commands.empty())
                    return;
                command = std::move(commands.front());
                commands.pop_front();
            }

            switch (command.action)
            {
                case Action::automatic:
                case Action::manual:
                    if (!stop.load(std::memory_order_relaxed))
                        check(command.action == Action::manual);
                    break;
                case Action::enable:
                case Action::disable:
                    settings.automatic = command.action == Action::enable;
                    if (settings.automatic && state == State::disabled)
                        state = latest ? State::available : State::idle;
                    if (!settings.automatic)
                        state = State::disabled;
                    save();
                    if (settings.automatic && !stop.load(std::memory_order_relaxed))
                        check(false);
                    break;
                case Action::remind:
                    settings.remindedVersion = command.version;
                    settings.remindAfter = dependencies.now() + checkInterval;
                    save();
                    break;
                case Action::skip:
                    settings.skippedVersion = command.version;
                    save();
                    break;
            }
            {
                std::lock_guard lock(mutex);
                inFlight = false;
                automaticInFlight = false;
            }
            publish();
        }
    }

    Product product;
    Dependencies dependencies;
    UpdateSettings settings;
    Json cached;
    std::optional<Manifest> latest;
    State state = State::idle;
    bool settingsSaved = true;

    mutable std::mutex mutex;
    std::condition_variable pending;
    std::deque<Command> commands;
    bool inFlight = false;
    bool automaticInFlight = false;
    Snapshot published;
    std::atomic_bool stopping{ false };
    std::atomic_bool requestCancelled{ false };
    std::thread thread;
};

UpdateChecker::UpdateChecker(Product product, Dependencies dependencies)
    : worker(std::make_unique<Worker>(std::move(product), std::move(dependencies))) {}
UpdateChecker::~UpdateChecker() = default;
Snapshot UpdateChecker::snapshot() const { return worker->read(); }
void UpdateChecker::checkAutomatically() { worker->post(Worker::Action::automatic); }
void UpdateChecker::checkManually() { worker->post(Worker::Action::manual); }
void UpdateChecker::setAutomatic(bool value)
{
    worker->post(value ? Worker::Action::enable : Worker::Action::disable);
}
void UpdateChecker::remindLater(std::string version) { worker->post(Worker::Action::remind, std::move(version)); }
void UpdateChecker::skipVersion(std::string version) { worker->post(Worker::Action::skip, std::move(version)); }
}
