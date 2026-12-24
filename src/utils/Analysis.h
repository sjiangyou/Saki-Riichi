#pragma once
#include "../Meld.h"

namespace riichi {
    enum class SequenceRule { Ordinary, Honor, Wrapping, Arithmetic };
    enum class HandShape { Standard, SevenPairs, ThirteenOrphans, Shiisuupuutaa };
    enum class WaitShape { Ryanmen, Kanchan, Penchan, Tanki, Shanpon, Special };

    struct Group {
        MeldKind kind;
        int type;
        bool concealed;
        bool fixed;
        std::array<int, 3> sequenceTypes{};
    };

    struct Decomposition {
        HandShape shape = HandShape::Standard;
        std::vector<Group> groups;
        int pair = -1;
        bool pairFixed = false;
        WaitShape wait = WaitShape::Special;
        // Index of the concealed group receiving the winning tile; -1 for a pair/special hand.
        int winningGroup = -1;
    };

    // Validates tile counts and fixed melds. Saki's interpreted West can exceed
    // four interpreted copies while physical tile ownership remains separate.
    // Does not assert completion or permission to win.
    void validateOrdinaryHand(const Counts& concealed, const std::vector<Meld>& melds,
                              bool honorSequences = false);
    bool isSequence(const std::array<int, 3>& types, bool honorSequences = false);
    bool isSequence(const std::array<int, 3>& types, SequenceRule rule);
    std::vector<std::array<int, 3>> sequencePatterns(SequenceRule rule);
    bool isShiisuupuutaa(const Counts& counts);
    void validateOrdinaryHand(const Counts& concealed, const std::vector<Meld>& melds,
                              SequenceRule rule, bool windsAsWest = false,
                              int wildcardType = -1);

    // Concealed counts already include the winning tile. Fixed kans occupy one group.
    // Returns every valid structure and winning-tile placement, independent of yaku.
    std::vector<Decomposition>
    winningDecompositions(Counts concealed, const std::vector<Meld>& melds, int winningType,
                          bool honorSequences = false);
    std::vector<Decomposition>
    winningDecompositions(Counts concealed, const std::vector<Meld>& melds, int winningType,
                          SequenceRule rule, bool concealedSpecial = true,
                          bool windsAsWest = false,
                          bool allowShiisuupuutaa = false,
                          int wildcardType = -1);
} // namespace riichi
