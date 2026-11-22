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
    std::vector<std::string> melds = {};
    bool isHandOpen = false;
    bool canChii = false;
    bool canPon = false;
    bool canAnkan = false;
    bool canDaiminkan = false;
    bool canShouminkan = false;
    bool canRon = false;
    bool canTsumo = false;

public:
    void setIsHandOpen(bool open);
    std::array<std::string, 13>& getHand();
    std::string getDrawnTile();
    std::vector<std::string>& getDiscardPond();
    bool getIsHandOpen();
    bool getCanChii();
    bool getCanPon();
    bool getCanAnkan();
    bool getCanDaiminkan();
    bool getCanShouminkan();
    bool getCanRon();
    bool getCanTsumo();
    void setAllMeldFlags(bool overwriteChii, bool overwritePon, bool overwriteAnkan, bool overwriteDaiminkan, bool overwriteShouminkan);
    void setWinningFlags(bool overwriteRon, bool overwriteTsumo);

    std::string printHand();

    void resetHand();
    void draw(std::string tile);
    void addToHand(std::string tile);
    void arrangeHand();
    std::string discard(int handIndex);
    void drawHaipai(Wall& wall);
    void chii();
    void pon();
    void ankan();
    void daiminkan();
    void shouminkan();
    void ron();
    void tsumo();
};

#endif
