#pragma once

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// The engine-free half of the situation category rules (mod API 1.1): the table of who a mod gave a category to
// for which situation, the record that carries it in the co-save, and the small rules the dressing code asks.
// FormIDs are plain integers here; situations are OutfitSituation 1..6 (Adventuring, Town, Home, Sleep, Swimming,
// Warm). A category id of 0 or less is no category.
namespace Tailor::Api
{
    struct ActorRuleEntry
    {
        std::uint32_t actor = 0;
        int situation = 0;
        int category = 0;
    };

    struct FactionRuleEntry
    {
        std::uint32_t faction = 0;
        int situation = 0;
        int category = 0;
        std::uint64_t sequence = 0;   // later rules have larger numbers; the newest fitting rule wins
    };

    inline constexpr int kRuleSituations = 6;

    [[nodiscard]] constexpr bool ValidRuleSituation(int situation) noexcept
    {
        return situation >= 1 && situation <= kRuleSituations;
    }

    class RuleTable
    {
    public:
        struct Forgotten
        {
            std::vector<std::uint32_t> actors;   // whose rules went
            bool factions = false;               // any faction rule went
        };

        void SetActor(std::uint32_t actor, int situation, int category)
        {
            if (!ValidRuleSituation(situation) || category <= 0) return;
            actors_[actor][static_cast<std::size_t>(situation - 1)] = category;
        }

        // Situation 0 clears every situation. False when nothing was cleared.
        bool ClearActor(std::uint32_t actor, int situation)
        {
            const auto it = actors_.find(actor);
            if (it == actors_.end()) return false;
            bool cleared = false;
            if (situation == 0) {
                for (int& category : it->second) {
                    if (category > 0) cleared = true;
                    category = 0;
                }
            } else if (ValidRuleSituation(situation)) {
                int& category = it->second[static_cast<std::size_t>(situation - 1)];
                cleared = category > 0;
                category = 0;
            }
            if (Empty(it->second)) actors_.erase(it);
            return cleared;
        }

        [[nodiscard]] int ActorCategory(std::uint32_t actor, int situation) const
        {
            if (!ValidRuleSituation(situation)) return 0;
            const auto it = actors_.find(actor);
            return it == actors_.end() ? 0 : it->second[static_cast<std::size_t>(situation - 1)];
        }

        [[nodiscard]] bool HasActorRules(std::uint32_t actor) const
        {
            return actors_.contains(actor);
        }

        [[nodiscard]] std::vector<std::uint32_t> RuleActors() const
        {
            std::vector<std::uint32_t> out;
            out.reserve(actors_.size());
            for (const auto& [actor, categories] : actors_) out.push_back(actor);
            return out;
        }

        // Setting a rule again makes it the newest.
        void SetFaction(std::uint32_t faction, int situation, int category)
        {
            if (!ValidRuleSituation(situation) || category <= 0) return;
            factions_[{faction, situation}] = {category, nextSequence_++};
        }

        // Situation 0 clears every situation. False when nothing was cleared.
        bool ClearFaction(std::uint32_t faction, int situation)
        {
            if (situation == 0) {
                bool cleared = false;
                for (int s = 1; s <= kRuleSituations; ++s) cleared = factions_.erase({faction, s}) > 0 || cleared;
                return cleared;
            }
            return factions_.erase({faction, situation}) > 0;
        }

        [[nodiscard]] int FactionCategory(std::uint32_t faction, int situation) const
        {
            const auto it = factions_.find({faction, situation});
            return it == factions_.end() ? 0 : it->second.category;
        }

        [[nodiscard]] std::vector<FactionRuleEntry> FactionRules() const
        {
            return FactionEntries();
        }

        [[nodiscard]] bool HasFactionRules() const
        {
            return !factions_.empty();
        }

        // A category was deleted: its rules go, and the caller is told whose they were.
        Forgotten ForgetCategory(int category)
        {
            Forgotten out;
            if (category <= 0) return out;
            for (auto it = actors_.begin(); it != actors_.end();) {
                bool had = false;
                for (int& value : it->second) {
                    if (value == category) {
                        value = 0;
                        had = true;
                    }
                }
                if (had) out.actors.push_back(it->first);
                it = Empty(it->second) ? actors_.erase(it) : std::next(it);
            }
            for (auto it = factions_.begin(); it != factions_.end();) {
                if (it->second.category == category) {
                    out.factions = true;
                    it = factions_.erase(it);
                } else {
                    ++it;
                }
            }
            return out;
        }

        // Pruning: the listed actors lose every rule and their dressed mark.
        void EraseActors(const std::vector<std::uint32_t>& actors)
        {
            for (const auto actor : actors) {
                actors_.erase(actor);
                dressed_.erase(actor);
            }
        }

        // NPCs dressed only by rules whom Tailor put a rule's outfit on, until Tailor gives their own outfit back or a
        // release lets them go. The outfit's items stay in their saved inventory, so the mark is saved with the rules.
        void MarkDressed(std::uint32_t actor)
        {
            dressed_.insert(actor);
        }

        // False when they weren't marked.
        bool ForgetDressed(std::uint32_t actor)
        {
            return dressed_.erase(actor) > 0;
        }

        [[nodiscard]] bool IsDressed(std::uint32_t actor) const
        {
            return dressed_.contains(actor);
        }

        [[nodiscard]] std::vector<std::uint32_t> DressedActors() const
        {
            std::vector<std::uint32_t> out(dressed_.begin(), dressed_.end());
            std::ranges::sort(out);
            return out;
        }

        [[nodiscard]] std::vector<ActorRuleEntry> ActorEntries() const
        {
            std::vector<ActorRuleEntry> out;
            for (const auto& [actor, categories] : actors_)
                for (int s = 1; s <= kRuleSituations; ++s)
                    if (const int category = categories[static_cast<std::size_t>(s - 1)]; category > 0)
                        out.push_back({actor, s, category});
            return out;
        }

        [[nodiscard]] std::vector<FactionRuleEntry> FactionEntries() const
        {
            std::vector<FactionRuleEntry> out;
            out.reserve(factions_.size());
            for (const auto& [key, rule] : factions_) out.push_back({key.first, key.second, rule.category, rule.sequence});
            return out;
        }

        // Load: the entries replace everything; the next sequence number follows the largest loaded.
        void Replace(std::vector<ActorRuleEntry> actors, std::vector<FactionRuleEntry> factions,
            std::vector<std::uint32_t> dressed)
        {
            Clear();
            dressed_.insert(dressed.begin(), dressed.end());
            for (const auto& entry : actors) SetActor(entry.actor, entry.situation, entry.category);
            for (const auto& entry : factions) {
                if (!ValidRuleSituation(entry.situation) || entry.category <= 0) continue;
                factions_[{entry.faction, entry.situation}] = {entry.category, entry.sequence};
                nextSequence_ = std::max(nextSequence_, entry.sequence + 1);
            }
        }

        void Clear()
        {
            actors_.clear();
            factions_.clear();
            dressed_.clear();
            nextSequence_ = 1;
        }

    private:
        struct FactionRule
        {
            int category = 0;
            std::uint64_t sequence = 0;
        };

        static bool Empty(const std::array<int, kRuleSituations>& categories)
        {
            return std::ranges::all_of(categories, [](int category) { return category <= 0; });
        }

        std::unordered_map<std::uint32_t, std::array<int, kRuleSituations>> actors_;
        std::map<std::pair<std::uint32_t, int>, FactionRule> factions_;
        std::unordered_set<std::uint32_t> dressed_;
        std::uint64_t nextSequence_ = 1;
    };

    // The co-save record: {"actors":[[actor,situation,category],...],"factions":[[faction,situation,category,sequence],...],
    // "dressed":[actor,...]}
    [[nodiscard]] inline std::string EncodeRules(const std::vector<ActorRuleEntry>& actors,
        const std::vector<FactionRuleEntry>& factions, const std::vector<std::uint32_t>& dressed)
    {
        auto actorRows = nlohmann::json::array();
        for (const auto& entry : actors) actorRows.push_back(nlohmann::json::array({entry.actor, entry.situation, entry.category}));
        auto factionRows = nlohmann::json::array();
        for (const auto& entry : factions)
            factionRows.push_back(nlohmann::json::array({entry.faction, entry.situation, entry.category, entry.sequence}));
        nlohmann::json root = nlohmann::json::object();
        root["actors"] = std::move(actorRows);
        root["factions"] = std::move(factionRows);
        root["dressed"] = dressed;
        return root.dump();
    }

    namespace detail
    {
        // Row values are whole numbers in range; anything else makes the row bad.
        [[nodiscard]] inline bool RowNumber(const nlohmann::json& value, std::uint64_t maximum, std::uint64_t& out)
        {
            if (!value.is_number_integer()) return false;
            if (value.is_number_unsigned()) {
                out = value.get<std::uint64_t>();
            } else {
                if (value.get<std::int64_t>() < 0) return false;
                out = static_cast<std::uint64_t>(value.get<std::int64_t>());
            }
            return out <= maximum;
        }

        [[nodiscard]] inline bool RuleRow(const nlohmann::json& row, std::size_t size, std::uint32_t& form, int& situation,
            int& category, std::uint64_t& sequence)
        {
            if (!row.is_array() || row.size() != size) return false;
            std::uint64_t a = 0, b = 0, c = 0;
            if (!RowNumber(row[0], 0xFFFFFFFFull, a) || !RowNumber(row[1], 6, b) || !RowNumber(row[2], 0x7FFFFFFFull, c)) return false;
            if (!ValidRuleSituation(static_cast<int>(b)) || c == 0) return false;
            if (size == 4 && !RowNumber(row[3], ~0ull, sequence)) return false;
            form = static_cast<std::uint32_t>(a);
            situation = static_cast<int>(b);
            category = static_cast<int>(c);
            return true;
        }
    }

    // False only when the payload is not that object. Bad rows are skipped and counted.
    [[nodiscard]] inline bool DecodeRules(std::string_view payload, std::vector<ActorRuleEntry>& actors,
        std::vector<FactionRuleEntry>& factions, std::vector<std::uint32_t>& dressed, std::size_t& skipped)
    {
        skipped = 0;
        const auto root = nlohmann::json::parse(payload.begin(), payload.end(), nullptr, false);
        if (root.is_discarded() || !root.is_object()) return false;

        if (const auto it = root.find("actors"); it != root.end() && it->is_array()) {
            for (const auto& row : *it) {
                ActorRuleEntry entry;
                std::uint64_t unused = 0;
                if (detail::RuleRow(row, 3, entry.actor, entry.situation, entry.category, unused)) actors.push_back(entry);
                else ++skipped;
            }
        }
        if (const auto it = root.find("factions"); it != root.end() && it->is_array()) {
            for (const auto& row : *it) {
                FactionRuleEntry entry;
                if (detail::RuleRow(row, 4, entry.faction, entry.situation, entry.category, entry.sequence)) factions.push_back(entry);
                else ++skipped;
            }
        }
        if (const auto it = root.find("dressed"); it != root.end() && it->is_array()) {
            for (const auto& value : *it) {
                std::uint64_t actor = 0;
                if (detail::RowNumber(value, 0xFFFFFFFFull, actor)) dressed.push_back(static_cast<std::uint32_t>(actor));
                else ++skipped;
            }
        }
        return true;
    }

    // Of the faction rules that match an NPC, the newest whose category has an outfit that fits wins; older ones are
    // the fallback. pick(category) gives the outfit chosen from that category, 0 when none fits.
    template <class Pick>
    [[nodiscard]] int NewestFactionPick(std::vector<FactionRuleEntry> matching, Pick&& pick)
    {
        std::ranges::sort(matching, [](const FactionRuleEntry& a, const FactionRuleEntry& b) { return a.sequence > b.sequence; });
        for (const auto& rule : matching)
            if (const int picked = pick(rule.category); picked != 0) return picked;
        return 0;
    }

    // Who is answering for a look: a per-NPC rule, then the player's own choice, then a faction rule.
    enum class RuleSource
    {
        None,
        ActorRule,
        PlayerChoice,
        FactionRule
    };

    [[nodiscard]] constexpr RuleSource Answering(bool actorRule, bool playerChoice, bool factionRule) noexcept
    {
        if (actorRule) return RuleSource::ActorRule;
        if (playerChoice) return RuleSource::PlayerChoice;
        if (factionRule) return RuleSource::FactionRule;
        return RuleSource::None;
    }

    [[nodiscard]] constexpr bool ShowsRuleNote(RuleSource source) noexcept
    {
        return source == RuleSource::ActorRule || source == RuleSource::FactionRule;
    }

    struct LoadedActor
    {
        std::uint32_t actor = 0;
        std::uint32_t base = 0;
        bool managed = false;   // has an assignment, an override or a per-NPC rule
        bool factionMatched = false;
    };

    // Actors that share a base record share their template-driven looks, so a faction rule dresses one of them:
    // where another actor of the base is managed, every unmanaged faction-matched one is skipped; otherwise all but
    // the lowest-FormID faction-matched one are.
    [[nodiscard]] inline std::vector<std::uint32_t> SharedBaseSkips(std::vector<LoadedActor> loaded)
    {
        std::map<std::uint32_t, std::vector<const LoadedActor*>> byBase;
        for (const auto& actor : loaded) byBase[actor.base].push_back(&actor);

        std::vector<std::uint32_t> skips;
        for (const auto& [base, group] : byBase) {
            if (group.size() < 2) continue;
            const bool anyManaged = std::ranges::any_of(group, [](const LoadedActor* a) { return a->managed; });
            const LoadedActor* lowest = nullptr;
            for (const auto* actor : group) {
                if (!actor->factionMatched || actor->managed) continue;
                if (!lowest || actor->actor < lowest->actor) lowest = actor;
            }
            for (const auto* actor : group) {
                if (!actor->factionMatched || actor->managed) continue;
                if (anyManaged || actor != lowest) skips.push_back(actor->actor);
            }
        }
        return skips;
    }

    // What happens to an NPC whose last rule went (cleared, their faction's rule cleared, they left the faction, its
    // category deleted). Someone Tailor still dresses (an override, an assignment, rules, a faction match) is dressed
    // again by their usual rules. Anyone else is owed their own outfit back only if Tailor dressed them: the rules'
    // dressed mark, or an outfit Tailor applied; everyone else already wears it and is only forgotten, with no equip.
    enum class RuleRelease
    {
        Redress,
        GiveOwnOutfitBack,
        Forget,
    };

    [[nodiscard]] constexpr RuleRelease DecideRuleRelease(bool managed, bool dressedMark, bool hasAppliedOutfit) noexcept
    {
        if (managed) return RuleRelease::Redress;
        return dressedMark || hasAppliedOutfit ? RuleRelease::GiveOwnOutfitBack : RuleRelease::Forget;
    }

    // Re-dresses and releases the rules queue are spread this far apart, however many are queued at once.
    inline constexpr long long kRuleStaggerMs = 50;

    // Hands out the delays of a series of re-dresses, kRuleStaggerMs apart: the first queued after a quiet spell goes
    // at once, each one after it a step later than the one before.
    class RuleStagger
    {
    public:
        // The delay, in ms from nowMs, for the next one.
        [[nodiscard]] long long Next(long long nowMs) noexcept
        {
            const long long at = std::max(nowMs, next_);
            next_ = at + kRuleStaggerMs;
            return at - nowMs;
        }

    private:
        long long next_ = 0;
    };

    // A reference made at run time (FormID 0xFF......) can come back under its FormID as someone else once the game
    // deleted it. A faction match remembers the NPC record such an actor had: one with another record is a stranger.
    // Other actors keep their FormID for good.
    [[nodiscard]] constexpr bool SameMatchedActor(std::uint32_t actor, std::uint32_t recordedBase, std::uint32_t base) noexcept
    {
        return (actor >> 24) != 0xFF || recordedBase == base;
    }
}
