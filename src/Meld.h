#ifndef MELD_H
#define MELD_H

class Meld{
    std::vector<int> meldTiles;
    bool canShouminkan;
    int calledTile;
    int addedTile;

public:
    Meld(std::vector<int> tiles, bool shouminkan, int called);
    std::vector<int>& getMeldTiles();
    bool getCanShouminkan();
    int getCalledTile();
    int getAddedTile();
};

#endif
