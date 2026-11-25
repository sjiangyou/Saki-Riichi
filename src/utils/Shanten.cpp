#include <string>
#include <array>
#include <vector>
#include <unordered_set>

#include "Shanten.h"

bool tenpai(std::array<int, 34> hand, std::string drawnTile, std::vector<int> melds){
    return shanten(hand, drawnTile, melds) == 0;
}

int shanten(std::array<std::string, 13> hand, std::string drawnTile, std::vector<int> melds){
    bool isOpen = !melds.empty();
    return 6;
}

int chiitoiShanten(std::array<std::string, 13>, std::string drawnTile, isOpen){
    if(isOpen){
        return 6;
    }
    pairs = std::unordered_set<std::string>();
    for(int i = 0; i < 13; i++){
        if(hand[i] == drawnTile){
            pairs.insert(hand[i]);
        }
        if(i < 12 && hand[i] == hand[i + 1]){
            pairs.insert(hand[i]);
        }
    }
    return 6 - pairs.size();
}

int kokushiShanten(std::array<std::string, 13>, std::string drawnTile, isOpen){
    if(isOpen){
        return 13;
    }
    std::unordered_set<std::string> uniqueTerminalsAndHonors = std::unordered_set<std::string>();
    for(int i = 0; i < 13; i++){
        if(hand[i] == drawnTile){
            uniqueTerminalsAndHonors.insert(hand[i]);
        }
        if(i < 12 && hand[i] == hand[i + 1]){
            uniqueTerminalsAndHonors.insert(hand[i]);
        }
    }
    return 13 - uniqueTerminalsAndHonors.size();
}

int normalShanten(std::array<std::string, 13>, std::string drawnTile, std::vector<std::string> melds){
    int shanten = 8;
    shanten -= melds.size() * 2;

}

bool furiten(std::array<std::string, 13> hand, std::string drawnTile, std::vector<std::string> discardPond){
    for(int i = 0; i < discardPond.size(); i++){
        if(discardPond[i] == drawnTile){
            return true;
        }
    }
    return false;
}
