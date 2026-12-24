#include "Shanten.h"
#include <algorithm>
#include <set>
#include <stdexcept>
namespace riichi {
    int normalShanten(std::array<int, 34> hand, std::array<int, 34> melded,
                      int numMelds, bool fixedPair, SequenceRule rule) {
        std::array<int, 34> closed{};
        for (int tile = 0; tile < 34; tile++) {
            closed[tile] = hand[tile] - melded[tile];
        }

        int best = 8 - numMelds * 2 - (fixedPair ? 1 : 0);
        const std::vector<std::array<int, 3>> patterns = sequencePatterns(rule);
        std::array<std::set<int>, 34> partners;
        for (const std::array<int, 3>& pattern : patterns) {
            partners[pattern[0]].insert(pattern[1]);
            partners[pattern[0]].insert(pattern[2]);
            partners[pattern[1]].insert(pattern[2]);
        }

        // Try every possible interpretation of the first remaining tile.
        // The formula is: 8 - 2 * melds - taatsu - pair.
        auto search = [&](auto&& search, int index, int melds, int taatsu, bool hasPair) -> void {
            while (index < 34 && closed[index] == 0) {
                index++;
            }

            if (index == 34) {
                int usableTaatsu = taatsu;
                int taatsuLimit = 4 - melds;
                if (usableTaatsu > taatsuLimit) {
                    usableTaatsu = taatsuLimit;
                }

                int current = 8 - 2 * melds - usableTaatsu - (hasPair ? 1 : 0);
                if (current < best) {
                    best = current;
                }
                return;
            }

            // Ignore this tile for this decomposition.
            closed[index]--;
            search(search, index, melds, taatsu, hasPair);
            closed[index]++;

            if (melds < 4 && closed[index] >= 3) {
                closed[index] -= 3;
                search(search, index, melds + 1, taatsu, hasPair);
                closed[index] += 3;
            }

            for (const std::array<int, 3>& pattern : patterns) {
                if (melds < 4 && pattern[0] == index &&
                    closed[pattern[1]] > 0 && closed[pattern[2]] > 0) {
                    --closed[pattern[0]];
                    --closed[pattern[1]];
                    --closed[pattern[2]];
                    search(search, index, melds + 1, taatsu, hasPair);
                    ++closed[pattern[0]];
                    ++closed[pattern[1]];
                    ++closed[pattern[2]];
                }
            }

            if (closed[index] >= 2) {
                // A pair can be the required eyes.
                if (!hasPair) {
                    closed[index] -= 2;
                    search(search, index, melds, taatsu, true);
                    closed[index] += 2;
                }

                // Or it can be an incomplete group.
                if (taatsu < 4) {
                    closed[index] -= 2;
                    search(search, index, melds, taatsu + 1, hasPair);
                    closed[index] += 2;
                }
            }

            for (int partner : partners[index]) {
                if (taatsu < 4 && closed[partner] > 0) {
                    --closed[index];
                    --closed[partner];
                    search(search, index, melds, taatsu + 1, hasPair);
                    ++closed[index];
                    ++closed[partner];
                }
            }
        };

        search(search, 0, numMelds, 0, fixedPair);
        return best;
    }

    int shanten(Counts hand, int numMelds) {
        return shanten(hand, numMelds, SequenceRule::Ordinary);
    }
    int shanten(Counts hand, int numMelds, SequenceRule rule) {
        if (numMelds < 0 || numMelds > 4) {
            throw std::invalid_argument("Invalid meld count");
        }
        for (int n : hand) {
            if (n < 0 || n > 4) {
                throw std::invalid_argument("Invalid tile count");
            }
        }
        int best = normalShanten(hand, {}, numMelds, false, rule);
        if (numMelds == 0) {
            int pairs = 0, unique = 0, terminals = 0;
            bool terminalPair = false;
            for (int t = 0; t < 34; ++t) {
                pairs += hand[t] >= 2;
                unique += hand[t] > 0;
                if (t >= 27 || t % 9 == 0 || t % 9 == 8) {
                    terminals += hand[t] > 0;
                    terminalPair |= hand[t] >= 2;
                }
            }
            best = std::min(
                {best, 6 - pairs + std::max(0, 7 - unique), 13 - terminals - int(terminalPair)});
        }
        return best;
    }
    int shantenWithFixedPair(Counts hand, int fixedGroups) {
        return shantenWithFixedPair(hand, fixedGroups, SequenceRule::Ordinary);
    }
    int shantenWithFixedPair(Counts hand, int fixedGroups, SequenceRule rule) {
        if (fixedGroups < 0 || fixedGroups > 4 ||
            std::any_of(hand.begin(), hand.end(), [](int count) {
                return count < 0 || count > 4;
            })) {
            throw std::invalid_argument("Invalid fixed-pair shanten input");
        }
        return normalShanten(hand, {}, fixedGroups, true, rule);
    }
    std::vector<int> waitingTiles(Counts hand, int melds) {
        return waitingTiles(hand, melds, SequenceRule::Ordinary);
    }
    std::vector<int> waitingTiles(Counts hand, int melds, SequenceRule rule) {
        std::vector<int> result;
        int total = 0;
        for (int n : hand) {
            total += n;
        }
        if (total != 13 - 3 * melds) {
            throw std::invalid_argument("Wait analysis requires a pre-draw concealed hand");
        }
        for (int t = 0; t < 34; ++t) {
            if (hand[t] < 4) {
                ++hand[t];
                if (shanten(hand, melds, rule) == -1) {
                    result.push_back(t);
                }
                --hand[t];
            }
        }
        return result;
    }
} // namespace riichi
