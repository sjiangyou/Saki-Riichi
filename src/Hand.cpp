#include <iostream>
#include <string>
#include <array>
#include <unordered_map>

#include "Hand.h"
#include "utils/Shanten.h"

void Hand::setIsHandOpen(bool open){
    isHandOpen = open;
}

std::array<int, 34>& Hand::getHand(){
    return hand;
}

int Hand::getDrawnTile(){
    return drawnTile;
}

std::vector<int>& Hand::getDiscardPond(){
    return discardPond;
}

bool Hand::getIsHandOpen(){
    return isHandOpen;
}

bool Hand::getCanChii(){
    return canChii;
}

bool Hand::getCanPon(){
    return canPon;
}

bool Hand::getCanAnkan(){
    return canAnkan;
}

bool Hand::getCanDaiminkan(){
    return canDaiminkan;
}

bool Hand::getCanShouminkan(){
    return canShouminkan;
}

bool Hand::getCanRon(){
    return canRon;
}

bool Hand::getCanTsumo(){
    return canTsumo;
}

bool Hand::setCanChii(){
    for(int suit = 0; suit < 3; suit++){
        for(int num = 0; num < 8; num++){
            tile = 9 * suit + num;
            if(hand[tile] - melded[tile] && hand[tile + 1] - melded[tile + 1]){
                return true;
            }
        }
    }
    return false;
}

bool Hand::setCanPon(){
    for(int tile = 0; tile < 34; tile++){
        if(hand[tile] - melded[tile] >= 2){
            return true;
        }
    }
    return false;
}

bool Hand::setCanAnkan(){
    for(int tile = 0; tile < 34; tile++){
        if(hand[tile] - melded[tile] >= 3){
            return true;
        }
    }
    return false;
}

bool Hand::setCanDaiminkan(){
    for(int tile == 0; tile < 34; tile++){
        if(hand[tile] - melded[tile] == 3){
            return true;
        }
    }
    return false;
}

bool Hand::setCanShouminkan(){
    for(int meld = 0; meld < melds.size(); meld++){
        if(melds[meld].getCanShouminkan()){
            return true;
        }
    }
}

void Hand::setAllMeldFlags(bool overwriteChii, bool overwritePon, bool overwriteAnkan, bool overwriteDaiminkan, bool overwriteShouminkan){
    canChii = !overwriteChii && setCanChii();
    canPon = !overwritePon && setCanPon();
    canAnkan = !overwriteAnkan && setCanAnkan();
    canDaiminkan = !overwriteDaiminkan && setCanDaiminkan();
    canShouminkan = !overwriteShouminkan && setCanShouminkan();
}


void Hand::setWinningFlags(bool overwriteRon, bool overwriteTsumo){
    // TODO: Placeholder
    bool isTenpai = tenpai(hand, convertTileToString(drawnTile), melds);
    bool isFuriten
    canRon = !overwriteRon && isTenpai;
    canTsumo = !overwriteTsumo && isTenpai;
}

std::string convertTileToString(int tile){
    std::unordered_map<int, std::string> tileMap = {
        {0, "1m"}, {1, "2m"}, {2, "3m"}, {3, "4m"}, {4, "5m"}, {5, "6m"}, {6, "7m"}, {7, "8m"}, {8, "9m"},
        {9, "1p"}, {10, "2p"}, {11, "3p"}, {12, "4p"}, {13, "5p"}, {14, "6p"}, {15, "7p"}, {16, "8p"}, {17, "9p"},
        {18, "1s"}, {19, "2s"}, {20, "3s"}, {21, "4s"}, {22, "5s"}, {23, "6s"}, {24, "7s"}, {25, "8s"}, {26, "9s"},
        {27, "E"}, {28, "S"}, {29, "W"}, {30, "N"},
        {31, "Wh"}, {32, "G"}, {33, "R"}
    };

    if(tileMap.find(tile) != tileMap.end()){
        return tileMap[tile];
    } else {
        std::cerr << "Invalid tile: " << tile << std::endl;
        return ""; // Return empty string for invalid tiles
    }
}

std::string Hand::printHand(){
    std::string handString = "[ ";
    for(int i = 0; i < 34; i++){
        for(int j = 0; j < hand[i]; j++){
            handString += convertTileToString(i) + " ";
        }
    }
    handString += "]";
    handString += " " + convertTileToString(drawnTile);
    return handString;
}


void Hand::resetHand(){
    hand = EMPTY_HAND;
    drawnTile = -1;
    discardPond.clear();
    melds.clear();
}

void Hand::draw(int tile){
    drawnTile = tile;
}

void Hand::addToHand(int tile){
    hand[tile]++;
}

void Hand::discard(int tile){
    hand[tile]--;
    if(hand[tile] < 0){
        throw std::runtime_error("Cannot discard a tile that is not in the hand."); // Here for if I'm stupid
    }
    discardPond.push_back(tile);
    drawnTile = -1;
}

void Hand::drawHaipai(Wall& wall){
    resetHand();

    for(int i = 0; i < 13; i++){
        int tile = wall.drawTile();
        addToHand(tile);
    }
}
