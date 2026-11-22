#include <iostream>
#include <string>
#include <array>

#include "Hand.h"
#include "utils/Shanten.h"

void Hand::setIsHandOpen(bool open){
    isHandOpen = open;
}

std::array<std::string, 13>& Hand::getHand(){
    return hand;
}

std::string Hand::getDrawnTile(){
    return drawnTile;
}

std::vector<std::string>& Hand::getDiscardPond(){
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

void Hand::setAllMeldFlags(bool overwriteChii, bool overwritePon, bool overwriteAnkan, bool overwriteDaiminkan, bool overwriteShouminkan){
    for(int i = 0; i < 12; i++){
        if(hand[i] != ""){
            std::string tile1 = hand[i];
            char suit1 = tile1.back();
            int num1 = std::stoi(tile.substr(0, tile.size() - 1));
            std::string tile2 = hand[i + 1];
            char suit2 = tile2.back();
            int num2 = std::stoi(tile2.substr(0, tile2.size() - 1));
            if(suit1 != suit2){
                continue;
            }
            canChii = (num1 + 1 == num2) && !overwriteChii;
            if(num1 == num2){
                canPon = !overwritePon;
                if(i + 2 < 13 && hand[i + 2] == tile1){
                    canAnkan = !overwriteAnkan;
                    canDaiminkan = !overwriteDaiminkan;
                }
            }
        }
    }
    for(int j = 0; j < melds.size(); j++){
        std::string meld = melds[j];
        if(meld.size() == 3 && meld[0] == meld[1]){
            canShouminkan = !overwriteShouminkan;
        }
    }
}

void Hand::setWinningFlags(bool overwriteRon, bool overwriteTsumo){
    if(!tenpai13(hand, drawnTile)){
        canRon = false;
        canTsumo = false;
        return;
    }
    canRon = !overwriteRon;
    canTsumo = !overwriteTsumo;
}


std::string Hand::printHand(){
    std::string handString = "";
    for(int i = 0; i < 13; i++){
        if(hand[i] != ""){
            handString += hand[i] + " ";
        }
    }
    return handString;
}


void Hand::resetHand(){
    hand = {};
    drawnTile = "";
    discardPond.clear();
}

void Hand::draw(std::string tile){
    drawnTile = tile;
}

void Hand::addToHand(std::string tile){
    for(int i = 0; i < 13; i++){
        if(hand[i] == ""){
            hand[i] = tile;
            break;
        }
    }
}

void Hand::arrangeHand(){
    std::string suitOrder = "mpsz";
    std::array<std::string, 13> arrangedHand = {};
    int index = 0;
    for(char suit : suitOrder){
        for(int num = 1; num <= 9; num++){
            if(suit == 'z' && num > 7){
                break;
            }
            std::string tile = std::to_string(num) + suit;
            for(int i = 0; i < 13; i++){
                if(hand[i] == tile){
                    arrangedHand[index] = tile;
                    index++;
                }
            }
        }
    }
    hand = arrangedHand;
}

std::string Hand::discard(int handIndex){
    std::string discardedTile;
    // Tsumogiri
    if(handIndex == 13){
        discardedTile = drawnTile;
        drawnTile = "";
        return discardedTile;
    }
    // Tedashi
    discardedTile = hand[handIndex];
    hand[handIndex] = "";
    addToHand(drawnTile);
    arrangeHand();
    drawnTile = "";
    return discardedTile;
}

void Hand::drawHaipai(Wall& wall){
    resetHand();

    for(int i = 0; i < 13; i++){
        std::string tile = wall.drawTile();
        addToHand(tile);
    }

    arrangeHand();

    std::cout << "Initial Hand: " << printHand() << std::endl;
}
