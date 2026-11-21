#include <iostream>
#include <string>
#include <array>

#include "Hand.h"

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
