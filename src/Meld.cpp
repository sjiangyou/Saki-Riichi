#include <unordered_set>

#include "Meld.h"

Meld::Meld(std::unordered_set<int> tiles, bool shouminkan, int called)  {
    meldTiles = tiles;
    canShouminkan = shouminkan;
    calledTile = called;
    addedTile = -1;
}

std::unordered_set<int>& Meld::getMeldTiles(){
    return meldTiles;
}

bool Meld::getCanShouminkan(){
    return canShouminkan;
}

int Meld::getCalledTile(){
    return calledTile;
}

int Meld::getAddedTile(){
    return addedTile;
}

void Meld::addTile(int tile){
    meldTiles.insert(tile);
    addedTile = tile;
}
