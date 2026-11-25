#include "Meld.h"

Meld::Meld(std::vector<int> tiles, bool shouminkan, int called)  {
    meldTiles = tiles;
    canShouminkan = shouminkan;
    calledTile = called;
    addedTile = -1;
}
