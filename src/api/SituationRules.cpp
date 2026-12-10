#include "api/SituationRules.h"

#include "outfit/OutfitLibrary.h"

namespace
{
    bool ShouldPruneActor(RE::FormID actorId)
    {
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(actorId);
        if (!actor) return (actorId >> 24) == 0xFF;
        return actor->IsDead() || actor->IsChild();
    }
}

SituationRules& SituationRules::GetSingleton()
{
    static SituationRules singleton;
    return singleton;
}

void SituationRules::SetActor(RE::FormID actor, int situation, int category)
{
    std::scoped_lock lock(_mutex);
    _table.SetActor(actor, situation, category);
}

bool SituationRules::ClearActor(RE::FormID actor, int situation)
{
    std::scoped_lock lock(_mutex);
    return _table.ClearActor(actor, situation);
}

int SituationRules::ActorCategory(RE::FormID actor, int situation) const
{
    std::scoped_lock lock(_mutex);
    return _table.ActorCategory(actor, situation);
}

bool SituationRules::HasActorRules(RE::FormID actor) const
{
    std::scoped_lock lock(_mutex);
    return _table.HasActorRules(actor);
}

std::vector<RE::FormID> SituationRules::RuleActors() const
{
    std::scoped_lock lock(_mutex);
    return _table.RuleActors();
}

void SituationRules::SetFaction(RE::FormID faction, int situation, int category)
{
    std::scoped_lock lock(_mutex);
    _table.SetFaction(faction, situation, category);
}

bool SituationRules::ClearFaction(RE::FormID faction, int situation)
{
    std::scoped_lock lock(_mutex);
    return _table.ClearFaction(faction, situation);
}

int SituationRules::FactionCategory(RE::FormID faction, int situation) const
{
    std::scoped_lock lock(_mutex);
    return _table.FactionCategory(faction, situation);
}

std::vector<Tailor::Api::FactionRuleEntry> SituationRules::FactionRules() const
{
    std::scoped_lock lock(_mutex);
    return _table.FactionRules();
}

bool SituationRules::HasFactionRules() const
{
    std::scoped_lock lock(_mutex);
    return _table.HasFactionRules();
}

SituationRules::Forgotten SituationRules::ForgetCategory(int category)
{
    std::scoped_lock lock(_mutex);
    return _table.ForgetCategory(category);
}

void SituationRules::EraseActors(const std::vector<RE::FormID>& actors)
{
    std::scoped_lock lock(_mutex);
    _table.EraseActors(actors);
}

void SituationRules::MarkDressed(RE::FormID actor)
{
    std::scoped_lock lock(_mutex);
    _table.MarkDressed(actor);
}

bool SituationRules::ForgetDressed(RE::FormID actor)
{
    std::scoped_lock lock(_mutex);
    return _table.ForgetDressed(actor);
}

bool SituationRules::IsDressed(RE::FormID actor) const
{
    std::scoped_lock lock(_mutex);
    return _table.IsDressed(actor);
}

std::vector<RE::FormID> SituationRules::DressedActors() const
{
    std::scoped_lock lock(_mutex);
    return _table.DressedActors();
}

std::vector<Tailor::Api::ActorRuleEntry> SituationRules::ActorEntries() const
{
    std::scoped_lock lock(_mutex);
    return _table.ActorEntries();
}

std::vector<Tailor::Api::FactionRuleEntry> SituationRules::FactionEntries() const
{
    std::scoped_lock lock(_mutex);
    return _table.FactionEntries();
}

void SituationRules::Prune()
{
    // The engine is asked outside the lock.
    std::vector<RE::FormID> stale;
    for (const auto actor : RuleActors()) {
        if (ShouldPruneActor(actor)) stale.push_back(actor);
    }
    for (const auto actor : DressedActors()) {
        if (ShouldPruneActor(actor)) stale.push_back(actor);
    }
    if (!stale.empty()) EraseActors(stale);
}

std::string SituationRules::Save() const
{
    auto actors = ActorEntries();
    const auto factions = FactionEntries();
    auto dressed = DressedActors();
    std::erase_if(actors, [](const Tailor::Api::ActorRuleEntry& entry) { return ShouldPruneActor(entry.actor); });
    std::erase_if(dressed, ShouldPruneActor);
    if (actors.empty() && factions.empty() && dressed.empty()) return {};
    return Tailor::Api::EncodeRules(actors, factions, dressed);
}

void SituationRules::Load(std::string_view payload, const SKSE::SerializationInterface* serialization)
{
    std::vector<Tailor::Api::ActorRuleEntry> savedActors;
    std::vector<Tailor::Api::FactionRuleEntry> savedFactions;
    std::vector<std::uint32_t> savedDressed;
    std::size_t skipped = 0;
    if (!Tailor::Api::DecodeRules(payload, savedActors, savedFactions, savedDressed, skipped)) {
        logger::warn("Situation rules: the saved rules could not be read");
        return;
    }

    // The library and the engine have their own locks, so the rows are built first and swapped in under ours.
    const auto& library = OutfitLibrary::GetSingleton();
    std::vector<Tailor::Api::ActorRuleEntry> actors;
    for (auto entry : savedActors) {
        RE::FormID actor = 0;
        if (!serialization->ResolveFormID(entry.actor, actor) || !library.GetCategoryById(entry.category) || ShouldPruneActor(actor)) {
            ++skipped;
            continue;
        }
        entry.actor = actor;
        actors.push_back(entry);
    }
    std::vector<Tailor::Api::FactionRuleEntry> factions;
    for (auto entry : savedFactions) {
        RE::FormID faction = 0;
        if (!serialization->ResolveFormID(entry.faction, faction) || !RE::TESForm::LookupByID<RE::TESFaction>(faction) ||
            !library.GetCategoryById(entry.category)) {
            ++skipped;
            continue;
        }
        entry.faction = faction;
        factions.push_back(entry);
    }
    // Resolved and pruned as the actor rules are; the mark needs no rule, since the outfit stays on without one.
    std::vector<std::uint32_t> dressed;
    for (const auto saved : savedDressed) {
        RE::FormID actor = 0;
        if (!serialization->ResolveFormID(saved, actor) || ShouldPruneActor(actor)) {
            ++skipped;
            continue;
        }
        dressed.push_back(actor);
    }

    const auto actorCount = actors.size();
    const auto factionCount = factions.size();
    const auto dressedCount = dressed.size();
    {
        std::scoped_lock lock(_mutex);
        _table.Replace(std::move(actors), std::move(factions), std::move(dressed));
    }
    if (skipped) {
        logger::warn("Situation rules: {} saved rule(s) or dressed mark(s) could not be read, resolved or no longer have their category",
            skipped);
    }
    logger::info("Situation rules: {} actor rule(s), {} faction rule(s) and {} dressed NPC(s) loaded", actorCount, factionCount,
        dressedCount);
}

void SituationRules::ClearAll()
{
    std::scoped_lock lock(_mutex);
    _table.Clear();
}
