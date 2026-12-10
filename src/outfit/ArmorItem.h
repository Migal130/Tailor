#pragma once

#include "outfit/CraftedPiece.h"
#include "outfit/Utf8.h"
#include "persistence/AssignmentIdentity.h"

#include <cstdint>
#include <optional>
#include <string>

struct ArmorItem
{
    RE::FormID  formId = 0;
    std::string plugin;
    std::string name;

    // What the piece carried in the player's pack. Not part of operator==: an outfit holds a record once.
    std::optional<Tailor::Outfits::CraftedPiece> crafted;

    bool operator==(const ArmorItem& other) const
    {
        return formId == other.formId && plugin == other.plugin;
    }

    RE::TESObjectARMO* Resolve() const
    {
        auto* dataHandler = RE::TESDataHandler::GetSingleton();
        return Tailor::Persistence::LookupFormChecked<RE::TESObjectARMO>(dataHandler, formId, plugin);
    }
};

struct ModArmorList
{
    std::string             modName;
    std::vector<ArmorItem>  armors;
};
