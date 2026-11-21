#ifndef HAND_H
#define HAND_H

#include <string>
#include <array>
#include <vector>

#include "Wall.h"

class Hand{
    std::array<std::string, 13> hand = {};
    std::string drawnTile;
    std::vector<std::string> discardPond = {};
    bool isHandOpen = false;

public:
    void setIsHandOpen(bool open);
    std::array<std::string, 13>& getHand();
    std::string getDrawnTile();
    std::vector<std::string>& getDiscardPond();
    bool getIsHandOpen();

    std::string printHand();

    void resetHand();
    void draw(std::string tile);
    void addToHand(std::string tile);
    void arrangeHand();
    std::string discard(int handIndex);
    void drawHaipai(Wall& wall);
};

#endif
