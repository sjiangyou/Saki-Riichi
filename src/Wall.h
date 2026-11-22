#ifndef WALL_H
#define WALL_H

#include <array>

// Tiles are represented as ints from 0-33.
// 0-8: Manzu 1-9
// 9-17: Pinzu 1-9
// 18-26: Souzu 1-9
// 27-30: Winds (东, 南, 西, 北)
// 31-33: Dragons (白, 发, 中)
class Wall{
    std::array<int, 136> WALL_START = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33};
    std::array<int, 136> wall;
    int currentTileIndex;


public:
    Wall();
    // std::array<std::string, 136> getWall();
    void shuffle();
    int drawTile();
    bool isEmpty();
};

#endif
