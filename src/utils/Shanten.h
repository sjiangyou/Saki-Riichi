#pragma once
#include "../Tile.h"
#include "Analysis.h"
#include <vector>
namespace riichi {
    // Counts contain concealed tiles only; each fixed meld occupies one group.
    int shanten(Counts hand, int numMelds = 0);
    int shanten(Counts hand, int numMelds, SequenceRule rule);
    int shantenWithFixedPair(Counts hand, int fixedGroups);
    int shantenWithFixedPair(Counts hand, int fixedGroups, SequenceRule rule);
    std::vector<int> waitingTiles(Counts hand, int numMelds = 0);
    std::vector<int> waitingTiles(Counts hand, int numMelds, SequenceRule rule);
} // namespace riichi
