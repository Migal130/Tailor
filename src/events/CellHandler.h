#pragma once

class CellHandler : public RE::BSTEventSink<RE::TESCellAttachDetachEvent>,
                    public RE::BSTEventSink<RE::TESCellFullyLoadedEvent>,
                    public RE::BSTEventSink<RE::MenuOpenCloseEvent>
{
public:
    static CellHandler* GetSingleton();
    static void         Register();
    static void QueueOutfitReEquip(RE::ActorHandle actorHandle, int32_t delayMs = 0, bool waitForPostLoadSettle = false);
    static void QueueWigReEquip(RE::ActorHandle actorHandle, int32_t delayMs = 80, bool waitForPostLoadSettle = false);
    static void InvalidatePendingOutfitTasks();

private:
    CellHandler() = default;

    RE::BSEventNotifyControl ProcessEvent(
        const RE::TESCellAttachDetachEvent*                 event,
        RE::BSTEventSource<RE::TESCellAttachDetachEvent>*) override;

    RE::BSEventNotifyControl ProcessEvent(
        const RE::TESCellFullyLoadedEvent*                  event,
        RE::BSTEventSource<RE::TESCellFullyLoadedEvent>*) override;

    RE::BSEventNotifyControl ProcessEvent(
        const RE::MenuOpenCloseEvent*                       event,
        RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override;
};
