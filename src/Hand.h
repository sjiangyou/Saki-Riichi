#ifndef HAND_H
#define HAND_H

#include <array>
#include <vector>

#include "Wall.h"
#include "Meld.h"

class Hand{
    std::array<int, 34> EMPTY_HAND = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    std::array<int, 34> hand;
    int drawnTile = -1;
    std::array<int, 34> melded;
    std::vector<Meld> melds;
    std::vector<int> discardPond;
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
    std::array<int, 34>& getHand();
    int getDrawnTile();
    std::vector<int>& getDiscardPond();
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
    void draw(int tile);
    void addToHand(int tile);
    void discard(int handIndex);
    void drawHaipai(Wall& wall);
    void chii();
    void pon();
    void ankan();
    void daiminkan();
    void shouminkan();
    void ron();
    void tsumo();
};

std::string convertTileToString(int tile);

#endif
