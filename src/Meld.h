#ifndef MELD_H
#define MELD_H

#include <unordered_set>

class Meld{
    std::unordered_set<int> meldTiles;
    bool canShouminkan;
    int calledTile;
    int addedTile;

public:
    Meld(std::unordered_set<int> tiles, bool shouminkan, int called);
    std::unordered_set<int>& getMeldTiles();
    bool getCanShouminkan();
    int getCalledTile();
    int getAddedTile();
    void addTile(int tile);
};

#endif
