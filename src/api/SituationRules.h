#pragma once

#include "api/SituationRulePolicy.h"

#include <mutex>
#include <string>
#include <string_view>
#include <vector>

// Situation category rules (mod API 1.1): which category a mod gave an NPC or a faction for which situation, until
// it lets go. Per save (co-save record SRUL). A locked wrapper over the engine-free RuleTable; the dressing code
// asks here from SituationHandler.
class SituationRules
{
public:
    using Forgotten = Tailor::Api::RuleTable::Forgotten;

    static SituationRules& GetSingleton();

    void SetActor(RE::FormID actor, int situation, int category);
    // Situation 0 clears every situation. False when nothing was cleared.
    bool ClearActor(RE::FormID actor, int situation);
    [[nodiscard]] int ActorCategory(RE::FormID actor, int situation) const;
    [[nodiscard]] bool HasActorRules(RE::FormID actor) const;
    [[nodiscard]] std::vector<RE::FormID> RuleActors() const;

    void SetFaction(RE::FormID faction, int situation, int category);
    bool ClearFaction(RE::FormID faction, int situation);
    [[nodiscard]] int FactionCategory(RE::FormID faction, int situation) const;
    [[nodiscard]] std::vector<Tailor::Api::FactionRuleEntry> FactionRules() const;
    [[nodiscard]] bool HasFactionRules() const;

    // A deleted category: its rules go; says whose they were.
    Forgotten ForgetCategory(int category);
    void EraseActors(const std::vector<RE::FormID>& actors);

    // NPCs dressed only by rules whom Tailor put a rule's outfit on: saved with the rules, since the outfit's items
    // stay in their saved inventory. Forgotten when Tailor gives their own outfit back or a release lets them go.
    void MarkDressed(RE::FormID actor);
    bool ForgetDressed(RE::FormID actor);
    [[nodiscard]] bool IsDressed(RE::FormID actor) const;
    [[nodiscard]] std::vector<RE::FormID> DressedActors() const;

    [[nodiscard]] std::vector<Tailor::Api::ActorRuleEntry> ActorEntries() const;
    [[nodiscard]] std::vector<Tailor::Api::FactionRuleEntry> FactionEntries() const;

    // Actors that are dead, children or missing 0xFF references lose their rules and their dressed mark.
    void Prune();

    // Prunes, then encodes; empty when no rule and no dressed mark is left, so the co-save writes no record.
    [[nodiscard]] std::string Save() const;
    void Load(std::string_view payload, const SKSE::SerializationInterface* serialization);
    void ClearAll();

private:
    SituationRules() = default;

    Tailor::Api::RuleTable _table;
    // Never held while calling out.
    mutable std::mutex _mutex;
};
