#pragma once
#include "Hand.h"
#include <map>
namespace riichi {
    struct Discard {
        TileId tile;
        bool tsumogiri;
        bool faceUp = true;
        bool claimed = false;
        bool uncallable = false;
        bool nagashiExempt = false;
        bool riichiDeclaration = false;
    };
    struct Player {
        std::string name;
        int score = 25000;
        Hand hand;
        std::vector<Discard> pond;
        // Historical metadata survives a call that removes the physical tile from the pond.
        std::vector<Discard> discardHistory;
        // Original discarded types remain available to historical ability effects.
        std::vector<int> discardedTypes;
        // Face-up pond tiles and tiles previously called from this player.
        std::vector<TileId> furitenTiles;
        bool temporaryFuriten = false;
        bool riichiFuriten = false;
        bool riichi = false;
        bool doubleRiichi = false;
        bool ippatsu = false;
        bool active = true;
        std::map<std::string, int> abilityState;
    };
} // namespace riichi
