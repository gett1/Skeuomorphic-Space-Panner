#include "../UpdateChecker.h"

#include <atomic>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
using namespace gett1::updates;

namespace
{
const Product product { "skeuomorphic-space-panner", "free", "1.1.1",
    "https://raw.githubusercontent.com/gett1/Skeuomorphic-Space-Panner/main/update.json",
    "https://gett1.gumroad.com/l/SkeuomorphicPannerunpluginVST3" };

void expect(bool success, const char* description)
{
    if (!success)
    {
        std::cerr << "FAIL " << description << '\n';
        std::exit(1);
    }
    std::cout << "PASS " << description << '\n';
}

std::string manifest(std::string version)
{
    return R"({"schemaVersion":1,"product":"skeuomorphic-space-panner","edition":"free","latestVersion":")"
        + version + R"(","releaseDate":"2026-12-14","channel":"stable","downloadUrl":")"
        + product.downloadPage + R"(","releaseNotes":["QA fixture"]})";
}

std::string replace(std::string text, std::string_view from, std::string_view to)
{
    text.replace(text.find(from), from.size(), to);
    return text;
}

template <typename Predicate>
bool waitFor(Predicate ready)
{
    const auto end = std::chrono::steady_clock::now() + 2s;
    while (!ready() && std::chrono::steady_clock::now() < end)
        std::this_thread::sleep_for(2ms);
    return ready();
}

struct Fixture
{
    std::mutex mutex;
    std::string stored;
    Response response{ State::idle, manifest("1.2.0") };
    std::atomic<int> requests = 0;
    std::atomic<int64_t> seconds{ 1800000000 };

    Dependencies dependencies()
    {
        return {
            [this](const std::atomic_bool&, std::string_view) {
                ++requests;
                std::lock_guard lock(mutex);
                return response;
            },
            [this] { std::lock_guard lock(mutex); return stored; },
            [this](const std::string& value) {
                std::lock_guard lock(mutex);
                stored = value;
                return true;
            },
            [this] { return Clock::time_point(std::chrono::seconds(seconds.load())); }
        };
    }

    void reply(State state, std::string body = {})
    {
        std::lock_guard lock(mutex);
        response = { state, std::move(body) };
    }
};
}

int main()
{
    expect(isNewerStable("1.1.1", "1.1.0"), "stable patch");
    expect(!isNewerStable("1.1.1", "1.1.1"), "already updated");
    expect(isNewerStable("1.2.0", "1.1.1"), "stable minor");
    expect(isNewerStable("1.10.0", "1.9.0"), "multi-digit version");
    expect(!isNewerStable("1.1.1", "1.2.0"), "remote older");
    expect(isNewerStable("1.1.1", "1.1.1-RC1"), "stable supersedes installed RC");
    expect(!isNewerStable("1.1.1", "1.2.0-beta.2"), "stable never downgrades newer installed beta");
    expect(isNewerStable("1.2.1", "1.2.0-alpha"), "stable supersedes prior alpha");
    expect(!isNewerStable("42949672960.0.0", "1.1.1"), "numeric overflow rejected");

    const auto good = manifest("1.1.1");
    expect(parseManifest(good, product).has_value(), "valid manifest");
    expect(!parseManifest("{ broken", product), "malformed JSON");
    expect(!parseManifest(good + " garbage", product), "trailing garbage");
    expect(!parseManifest(replace(good, R"(,"releaseNotes":["QA fixture"])", ""), product), "missing field");
    expect(!parseManifest(replace(good, "space-panner", "space-panner-other"), product), "wrong product");
    expect(!parseManifest(replace(good, R"("free")", R"("pro")"), product), "wrong edition");
    expect(!parseManifest(replace(good, R"("stable")", R"("beta")"), product), "wrong channel");
    expect(!parseManifest(replace(good, R"("schemaVersion":1)", R"("schemaVersion":2)"), product), "wrong schema");
    expect(!parseManifest(replace(good, "2026-12-14", "2026-02-29"), product), "invalid calendar date");
    expect(!parseManifest(replace(good, R"("schemaVersion":1)", R"("schemaVersion":2,"schemaVersion":1)"), product), "duplicate field");
    for (auto v : { "2.0.0-rc.1", "2.0.0-beta", "2.0.0-ALPHA", "01.2.0", "2.0", "2.0.0.0" })
        expect(!parseManifest(manifest(v), product), v);
    for (auto url : { "http://gett1.gumroad.com/l/SkeuomorphicPannerunpluginVST3",
                      "https://gett1.gumroad.com.evil.example/l/SkeuomorphicPannerunpluginVST3",
                      "https://gett1.gumroad.com@evil.example/l/SkeuomorphicPannerunpluginVST3",
                      "https://gett1.gumroad.com/l/another-product",
                      "https://gett1.gumroad.com/l/SkeuomorphicPannerunpluginVST3?ref=tracker" })
        expect(!parseManifest(replace(good, product.downloadPage, url), product), "unapproved download URL");
    expect(!parseManifest(std::string(manifestLimit + 1, ' '), product), "oversized response");
    expect(!parseManifest(replace(good, R"(["QA fixture"])", R"([[[[[[[[[["x"]]]]]]]]]])"), product), "depth limit");

    Fixture fixture;
    {
        UpdateChecker service(product, fixture.dependencies());
        expect(waitFor([&] { return service.snapshot().ready; }), "worker loads settings");
        service.checkAutomatically();
        expect(waitFor([&] { return service.snapshot().notify; }), "first automatic check finds update");
        for (int i = 0; i < 50; ++i)
            service.checkAutomatically();
        std::this_thread::sleep_for(40ms);
        expect(fixture.requests == 1, "50 automatic callers share one request");
        service.remindLater("1.2.0");
        expect(waitFor([&] { return !service.snapshot().notify; }), "remind hides notification");
        service.setAutomatic(false);
        expect(waitFor([&] { return !service.snapshot().automatic; }), "automatic checks disabled");
    }
    {
        UpdateChecker service(product, fixture.dependencies());
        expect(waitFor([&] { return service.snapshot().ready; })
            && !service.snapshot().automatic && !service.snapshot().notify
            && service.snapshot().update->version == "1.2.0", "settings, snooze and cache survive restart");

        fixture.seconds += 86399;
        service.checkAutomatically();
        std::this_thread::sleep_for(30ms);
        expect(fixture.requests == 1 && !service.snapshot().notify, "snooze before 24h and no disabled request");
        ++fixture.seconds;
        service.checkAutomatically();
        expect(waitFor([&] { return service.snapshot().notify; }) && fixture.requests == 1,
            "snooze expires after 24h");
        service.skipVersion("1.2.0");
        expect(waitFor([&] { return !service.snapshot().notify; }), "skip hides exact version");

        service.checkManually();
        expect(waitFor([&] { return service.snapshot().state == State::available; })
            && fixture.requests == 2 && !service.snapshot().notify, "manual while disabled observes skip");
        fixture.reply(State::idle, manifest("1.3.0"));
        service.checkManually();
        expect(waitFor([&] { return service.snapshot().notify; }), "later version appears");
        fixture.reply(State::offline);
        service.checkManually();
        expect(waitFor([&] { return service.snapshot().state == State::offline; })
            && service.snapshot().update->version == "1.3.0", "offline retains cache");
        fixture.reply(State::connectionError);
        service.checkManually();
        expect(waitFor([&] { return service.snapshot().state == State::connectionError; }), "transport timeout / HTTP error state");
        fixture.reply(State::idle, "not json");
        service.checkManually();
        expect(waitFor([&] { return service.snapshot().state == State::invalidResponse; }), "invalid response state");
        fixture.reply(State::idle, manifest("1.0.0"));
        service.checkManually();
        expect(waitFor([&] { return service.snapshot().state == State::upToDate; })
            && !service.snapshot().update, "older remote clears stale update");
    }
    {
        Fixture reopened;
        {
            UpdateChecker service(product, reopened.dependencies());
            service.checkAutomatically();
            expect(waitFor([&] { return service.snapshot().notify; }), "persist initial automatic result");
            service.skipVersion("1.2.0");
        }
        UpdateChecker service(product, reopened.dependencies());
        service.checkAutomatically();
        expect(waitFor([&] { return service.snapshot().ready; })
            && !service.snapshot().notify && reopened.requests == 1, "restart enforces persisted 24h and skip");
        reopened.seconds += 86400;
        service.checkAutomatically();
        expect(waitFor([&] { return reopened.requests == 2; }), "automatic request after 24h");
    }
    {
        Fixture disabling;
        auto dependencies = disabling.dependencies();
        std::atomic_bool started{false};
        std::atomic_bool cancelled{false};
        dependencies.fetch = [&](const std::atomic_bool& stop, std::string_view) {
            started = true;
            while (!stop)
                std::this_thread::sleep_for(1ms);
            cancelled = true;
            return Response{};
        };
        UpdateChecker service(product, std::move(dependencies));
        service.checkAutomatically();
        expect(waitFor([&] { return started.load(); }), "automatic transfer started");
        service.setAutomatic(false);
        expect(waitFor([&] { return service.snapshot().state == State::disabled; }) && cancelled,
            "disabling cancels an active automatic request");
    }
    {
        Fixture concurrent;
        auto dependencies = concurrent.dependencies();
        std::atomic_bool began{false};
        std::atomic_bool cancelled{false};
        dependencies.fetch = [&](const std::atomic_bool& stop, std::string_view) {
            ++concurrent.requests;
            began = true;
            while (!stop)
                std::this_thread::sleep_for(1ms);
            cancelled = true;
            return Response{};
        };
        auto service = std::make_unique<UpdateChecker>(product, std::move(dependencies));
        service->checkAutomatically();
        expect(waitFor([&] { return began.load(); }), "request in flight");
        std::vector<std::thread> callers;
        for (int i = 0; i < 50; ++i)
            callers.emplace_back([&] { service->checkManually(); service->snapshot(); });
        for (auto& caller : callers)
            caller.join();
        expect(concurrent.requests == 1, "50 concurrent callers coalesced");
        const auto start = std::chrono::steady_clock::now();
        service.reset();
        expect(cancelled && std::chrono::steady_clock::now() - start < 200ms, "destruction cancels and joins worker");
    }
}
