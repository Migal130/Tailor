#include "compat/SKEECompat.h"
#include "DelayedTask.h"
#include "Settings.h"
#include "compat/OBodyCompat.h"

SKEECompat& SKEECompat::GetSingleton()
{
    static SKEECompat singleton;
    return singleton;
}

void SKEECompat::RequestAPI()
{
    if (_requested.exchange(true)) {
        return;
    }

    auto* messaging = SKSE::GetMessagingInterface();
    if (!messaging) {
        return;
    }

    SKEE::InterfaceExchangeMessage msg{};
    messaging->Dispatch(
        SKEE::InterfaceExchangeMessage::kMessage_ExchangeInterface,
        &msg,
        sizeof(msg),
        "skee");

    if (!msg.interfaceMap) {
        logger::info("SKEECompat: skee64 not detected");
        return;
    }

    auto* raw = msg.interfaceMap->QueryInterface("BodyMorph");
    if (!raw) {
        logger::warn("SKEECompat: BodyMorph interface unavailable");
        return;
    }

    auto* bm = static_cast<SKEE::IBodyMorphInterface*>(raw);
    const auto version = bm->GetVersion();
    if (version < 4) {
        logger::warn("SKEECompat: BodyMorph interface v{} is too old (need v4+ for HasMorphs)", version);
        return;
    }

    _bodyMorph.store(bm, std::memory_order_release);
    logger::info("SKEECompat: acquired BodyMorph interface (v{})", version);
}

void SKEECompat::ResetForGameLoad()
{
    std::lock_guard lock(_pendingMutex);
    _pendingTokens.clear();
}

bool SKEECompat::ApplyBodyMorphs(RE::Actor* actor) const
{
    if (!Settings::GetSingleton().GetRefreshMorphs()) {
        return false;
    }

    auto* bm = _bodyMorph.load(std::memory_order_acquire);
    if (!bm || !actor || !actor->Is3DLoaded() || actor->IsDead()) {
        return false;
    }

    if (!OBodyCompat::GetSingleton().IsSafeToApplyMorphs(actor)) {
        return false;
    }

    if (!bm->HasMorphs(actor)) {
        return false;
    }

    bm->ApplyBodyMorphs(actor, true);
    return true;
}

void SKEECompat::QueueApplyBodyMorphs(RE::ActorHandle handle, std::chrono::milliseconds delay)
{
    if (!Settings::GetSingleton().GetRefreshMorphs() || !IsAvailable() || !handle) {
        return;
    }

    const auto key = handle.native_handle();
    std::uint64_t token = 0;
    {
        std::lock_guard lock(_pendingMutex);
        token = ++_nextToken;
        _pendingTokens[key] = token;
    }

    Tailor::Delayed::AddTask(delay, [this, handle, key, token]() {
        {
            std::lock_guard lock(_pendingMutex);
            const auto it = _pendingTokens.find(key);
            if (it == _pendingTokens.end() || it->second != token) {
                return;
            }
            _pendingTokens.erase(it);
        }

        if (auto actorPtr = handle.get()) {
            ApplyBodyMorphs(actorPtr.get());
        }
    });
}
