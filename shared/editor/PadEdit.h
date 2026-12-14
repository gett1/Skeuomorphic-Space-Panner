#pragma once

#include <juce_audio_processors_headless/juce_audio_processors_headless.h>
#include <atomic>
#include <bit>
#include <cstdint>
#include <memory>
#include <optional>

namespace Steinberg::Vst { class IComponentHandler2; }

namespace ssp
{
class PadEditHost final : public juce::VST3ClientExtensions
{
public:
    using GroupHandler = std::shared_ptr<Steinberg::Vst::IComponentHandler2>;

    void setIComponentHandler(Steinberg::FUnknown*) override;
    GroupHandler startGroup();

private:
    juce::CriticalSection lock;
    GroupHandler handler;
};

// Only manual pad audition uses this override. The saved host parameters remain separate.
class PadPreview
{
public:
    struct Position { float x, y; };

    void set(Position position) noexcept
    {
        packed.store(std::bit_cast<uint64_t>(position), std::memory_order_relaxed);
    }

    void clear() noexcept { packed.store(inactive, std::memory_order_relaxed); }

    std::optional<Position> get() const noexcept
    {
        const auto value = packed.load(std::memory_order_relaxed);
        if (value == inactive)
            return {};
        return std::bit_cast<Position>(value);
    }

    std::atomic<bool> transportPlaying { true };

private:
    static_assert(sizeof(Position) == sizeof(uint64_t));
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    static constexpr uint64_t inactive = UINT64_MAX;
    std::atomic<uint64_t> packed { inactive };
};

class PadEdit
{
public:
    explicit PadEdit(PadEditHost& editHost) : host(editHost) {}
    ~PadEdit() { finish(); }

    void select(juce::RangedAudioParameter&, juce::RangedAudioParameter&, PadPreview* = nullptr);
    void move(float x, float y);
    void finish();

private:
    void openGestures();
    void sendValues(float normalX, float normalY);
    void closeGestures();

    PadEditHost& host;
    PadPreview* preview = nullptr;
    juce::RangedAudioParameter* xParameter = nullptr;
    juce::RangedAudioParameter* yParameter = nullptr;
    bool started = false;
};
}
