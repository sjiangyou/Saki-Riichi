#include <array>
#include <vector>
#include <unordered_set>

#include "Shanten.h"


int shanten(std::array<int, 34> hand, std::array<int, 34> melded, int numMelds){
    // TODO: Implement shanten calculation
    // Assumes the hand contains 13 tiles and melds.
    bool isOpen = !melds.empty();
    int chiitoi = chiitoiShanten(hand, isOpen);
    int kokushi = kokushiShanten(hand, isOpen);
    int normal = normalShanten(hand, melded, numMelds);
    return std::min({chiitoi, kokushi, normal});
}

bool tenpai(std::array<int, 34> hand, std::array<int, 34> melded, int numMelds){
    return shanten(hand, melded, numMelds) == 0;
}

int chiitoiShanten(std::array<int, 34> hand, bool isOpen){
    if(isOpen) return 6;
    int pairCount = 0;
    int uniqueTiles = 0;
    for(int count : hand){
        if(count >= 2) pairCount++;
        if(count > 0) uniqueTiles++;
    }
    return 6 - pairCount + std::max(0, 7 - uniqueTiles);
}

int kokushiShanten(std::array<int, 34>, isOpen){
    if(isOpen){
        return 13;
    }
    int uniqueTerminalsAndHonors = 0;
    bool hasPair = false;
    for(int tile = 0; tile < 34; tile++){
        if((tile % 9 == 0 || tile % 9 == 8 || tile >= 27) && hand[tile] > 0){
            uniqueTerminalsAndHonors++;
            if(hand[tile] >= 2){
                hasPair = true;
            }
        }
    }
    return 13 - hasPair - uniqueTerminalsAndHonors;
}

int normalShanten(std::array<int, 34> hand, std::array<int, 34> melded, int numMelds){
    std::array<int, 34> closed{};
    for(int tile = 0; tile < 34; tile++){
        closed[tile] = hand[tile] - melded[tile];
    }

    int best = 8 - numMelds * 2;

    // Try every possible interpretation of the first remaining tile.
    // The formula is: 8 - 2 * melds - taatsu - pair.
    auto search = [&](auto&& search, int index, int melds, int taatsu, bool hasPair) -> void {
        while(index < 34 && closed[index] == 0){
            index++;
        }

        if(index == 34){
            int usableTaatsu = taatsu;
            int taatsuLimit = 4 - melds;
            if(usableTaatsu > taatsuLimit){
                usableTaatsu = taatsuLimit;
            }

            int current = 8 - 2 * melds - usableTaatsu - (hasPair ? 1 : 0);
            if(current < best){
                best = current;
            }
            return;
        }

        // Ignore this tile for this decomposition.
        closed[index]--;
        search(search, index, melds, taatsu, hasPair);
        closed[index]++;

        if(melds < 4 && closed[index] >= 3){
            closed[index] -= 3;
            search(search, index, melds + 1, taatsu, hasPair);
            closed[index] += 3;
        }

        // Sequences are possible only in the three numbered suits.
        if(melds < 4 && index < 27 && index % 9 <= 6 && closed[index + 1] > 0 && closed[index + 2] > 0){
            closed[index]--;
            closed[index + 1]--;
            closed[index + 2]--;

            search(search, index, melds + 1, taatsu, hasPair);

            closed[index]++;
            closed[index + 1]++;
            closed[index + 2]++;
        }

        if(closed[index] >= 2){
            // A pair can be the required eyes.
            if(!hasPair){
                closed[index] -= 2;
                search(search, index, melds, taatsu, true);
                closed[index] += 2;
            }

            // Or it can be an incomplete group.
            if(taatsu < 4){
                closed[index] -= 2;
                search(search, index, melds, taatsu + 1, hasPair);
                closed[index] += 2;
            }
        }

        if(taatsu < 4 && index < 27 && index % 9 <= 7 &&
           closed[index + 1] > 0){
            closed[index]--;
            closed[index + 1]--;

            search(search, index, melds, taatsu + 1, hasPair);

            closed[index]++;
            closed[index + 1]++;
        }

        if(taatsu < 4 && index < 27 && index % 9 <= 6 &&
           closed[index + 2] > 0){
            closed[index]--;
            closed[index + 2]--;

            search(search, index, melds, taatsu + 1, hasPair);

            closed[index]++;
            closed[index + 2]++;
        }
    };

    search(search, 0, numMelds, 0, false);
    return best;
}

bool isWinningHand(std::array<int, 34> hand, std::array<int, 34> melded){
    std::array<int, 34> closed;
    for(int tile = 0; tile < 34; tile++){
        closed[tile] = hand[tile] - melded[tile];
    }
    
}

std::vector<int> waitingTiles(std::array<int, 34> hand, std::vector<Meld> melds){
    for(int possible = 0; possible < 34; possible++){
        
    }
}

bool furiten(std::array<int, 34> hand, std::array<int, 34> melded, int numMelds, std::vector<int> discardPond){
    if(!tenpai(hand, melded, numMelds)) return false;
    for(int wait : waitingTiles(hand, melds)){
        if(discardPond.contains(wait)) return true;
    }
}
