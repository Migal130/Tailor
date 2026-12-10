#pragma once

#include "api/TailorInterface1.h"

// Version 2 of the C++ interface Tailor gives other SKSE plugins through RequestTailorInterface(2) (TailorAPI.cpp),
// implemented in CppInterface.cpp over the core in ModApi.h. It adds the situation category rules of API 1.1 to
// everything of version 1. docs/api/TailorAPI.h holds an identical copy of everything from here to the end of
// ITailorInterface2 right after the copy of ITailorInterface1 (ModApiContractTests checks it): change both
// together. Version 2 is frozen once released; additions come as a new interface version.
namespace TailorAPI
{
    // Tailor's mod API, version 2: everything of ITailorInterface1, plus the functions of API 1.1, the situation
    // category rules of Tailor.psc. Ask for it with RequestTailorInterface(2); a pointer to it works as an
    // ITailorInterface1* as well. The notes that open TailorAPI.h's mod API give the rules every function shares,
    // and the notes below give the rules of the situation category rules. Tailor owns the interface, which lasts
    // as long as the game: never delete it (the destructor is protected).
    class ITailorInterface2 : public ITailorInterface1
    {
    public:
        // ---- Situation category rules ----
        //
        // How a rule works: it gives an NPC, or every NPC in a faction, a category for one situation; Tailor
        // dresses them in a random outfit they can wear from it whenever that situation applies, until the rule
        // is cleared.
        // - situations are named as in HasSituation; categories as in OverrideWithCategory: an armor type, a
        //   situation pool or a custom category
        // - a rule is for NPCs: never the player, a child, the dead or a creature
        // - one rule per NPC (or faction) and situation: setting it again replaces the earlier one, whichever
        //   mod set it; an NPC can have a rule for each situation
        // - it is kept in the save, and lasts through saving and loading until it is cleared; deleting its
        //   category clears it, as does the player confirming or clearing that situation's outfit for that NPC
        //   in Tailor's screens, and resetting or setting their outfit there (the faction's rules stay: the
        //   player's own choice for a situation simply outranks them)
        // - the outfit is picked once per game day, and kept until the next day, as Tailor's own Random is
        // - rules follow Tailor's situation order: where nothing answers Home, a Town rule covers it; the
        //   player's own choice for a situation outranks a faction's rule, and the NPC's own rule outranks
        //   both; an OverrideWith... override outranks all of them
        // - an NPC with no rule that applies keeps what they wore before: their regular outfit in Tailor, or
        //   their own outfit
        // - a faction rule covers every loaded member, checked about once a second, so an NPC added to or
        //   removed from the faction is dressed or released within a few seconds
        // Every function here is game thread only.

        // Gives the NPC a rule: in that situation they wear a random outfit they can wear from that category. A
        // loaded NPC is dressed from the next frame on; one who isn't loaded is dressed when they load.
        // Same as Tailor.SetSituationCategory in Papyrus. Required API version: 1.1. Game thread only.
        // - actor: the NPC
        // - situation: "adventuring", "town", "home", "sleep", "swimming" or "warm" (any capitals)
        // - category: the category's name as Tailor shows it
        // - returns true when accepted; false when actor is nullptr, the player, dead, a child or a creature,
        //   situation is not a situation or is nullptr, the category doesn't exist, or no outfit in it fits the
        //   NPC's sex now
        virtual bool SetSituationCategory(RE::Actor* actor, const char* situation, const char* category) = 0;

        // Ends the NPC's rule for the situation, whichever mod set it; when it was their last rule they are
        // dressed by their usual rules, or get their own outfit back.
        // Same as Tailor.ClearSituationCategory in Papyrus. Required API version: 1.1. Game thread only.
        // - actor: the NPC
        // - situation: a situation as in SetSituationCategory; "" (or nullptr) clears every one of their rules
        // - returns true when a rule was cleared; false when there was none, actor is nullptr or a child, or
        //   situation is not a situation
        virtual bool ClearSituationCategory(RE::Actor* actor, const char* situation) = 0;

        // The category of the NPC's own rule for the situation, as it was set; not a faction's rule, not what
        // Tailor would put on them, and not whether the player's choice hides it.
        // Same as Tailor.GetSituationCategory in Papyrus, with the name handed to a callback. Required API
        // version: 1.1. Game thread only.
        // - actor: the NPC
        // - situation: a situation as in SetSituationCategory
        // - callback: called once, before GetSituationCategory returns, with the category's name as Tailor
        //   shows it, or "" when they have no rule for it; not called when actor is nullptr or a child, or
        //   situation is not a situation or is nullptr
        // - returns false when actor is nullptr or a child, or situation is not a situation or is nullptr; true
        //   otherwise
        virtual bool GetSituationCategory(RE::Actor* actor, const char* situation, StringCallback callback, void* context) = 0;

        // Gives every NPC in the faction a rule, as SetSituationCategory does for one; the sex of the NPCs isn't
        // checked here: an NPC for whom no outfit in the category fits is left as they are. Rules for factions
        // are kept in the order they were set, and the newest wins where two apply to one NPC in the same
        // situation.
        // Same as Tailor.SetFactionSituationCategory in Papyrus. Required API version: 1.1. Game thread only.
        // - faction: the faction
        // - situation: "adventuring", "town", "home", "sleep", "swimming" or "warm" (any capitals)
        // - category: the category's name as Tailor shows it
        // - returns true when accepted; false when faction is nullptr, situation is not a situation or is
        //   nullptr, or the category doesn't exist
        virtual bool SetFactionSituationCategory(RE::TESFaction* faction, const char* situation, const char* category) = 0;

        // Ends the faction's rule for the situation, whichever mod set it; NPCs it dressed and no other rule
        // covers are released within a few seconds.
        // Same as Tailor.ClearFactionSituationCategory in Papyrus. Required API version: 1.1. Game thread only.
        // - faction: the faction
        // - situation: a situation as in SetSituationCategory; "" (or nullptr) clears every one of the
        //   faction's rules
        // - returns true when a rule was cleared; false when there was none, faction is nullptr, or situation
        //   is not a situation
        virtual bool ClearFactionSituationCategory(RE::TESFaction* faction, const char* situation) = 0;

        // The category of the faction's rule for the situation, as it was set.
        // Same as Tailor.GetFactionSituationCategory in Papyrus, with the name handed to a callback. Required
        // API version: 1.1. Game thread only.
        // - faction: the faction
        // - situation: a situation as in SetSituationCategory
        // - callback: called once, before GetFactionSituationCategory returns, with the category's name as
        //   Tailor shows it, or "" when the faction has no rule for it; not called when faction is nullptr, or
        //   situation is not a situation or is nullptr
        // - returns false when faction is nullptr, or situation is not a situation or is nullptr; true otherwise
        virtual bool GetFactionSituationCategory(RE::TESFaction* faction, const char* situation, StringCallback callback, void* context) = 0;

    protected:
        ~ITailorInterface2() = default;
    };
}
