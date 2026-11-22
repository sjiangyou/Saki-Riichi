#include <iostream>
#include <string>
#include <array>
#include <unordered_map>

#include "Player.h"
#include "Hand.h"
#include "Wall.h"


int convertTileToInt(std::string tile){
    std::unordered_map<std::string, int> tileMap = {
        {"1m", 0}, {"2m", 1}, {"3m", 2}, {"4m", 3}, {"5m", 4}, {"6m", 5}, {"7m", 6}, {"8m", 7}, {"9m", 8},
        {"1p", 9}, {"2p", 10}, {"3p", 11}, {"4p", 12}, {"5p", 13}, {"6p", 14}, {"7p", 15}, {"8p", 16}, {"9p", 17},
        {"1s", 18}, {"2s", 19}, {"3s", 20}, {"4s", 21}, {"5s", 22}, {"6s", 23}, {"7s", 24}, {"8s", 25}, {"9s", 26},
        {"E", 27}, {"S", 28}, {"W", 29}, {"N", 30},
        {"Wh", 31}, {"G", 32}, {"R", 33}
    };

    if(tileMap.find(tile) != tileMap.end()){
        return tileMap[tile];
    } else {
        std::cerr << "Invalid tile: " << tile << std::endl;
        return -1; // Return -1 for invalid tiles
    }
}

int main(){
    Wall wall;
    Player player1("Player 1", 0);
    // Player Player2("Player 2", 0);
    // Player player3("Player 3", 0);
    // Player player4("Player 4", 0);

    player1.getHandData().resetHand();
    player1.getHandData().drawHaipai(wall);

    while(!wall.isEmpty()){
        std::string discardTile;
        int drawnTile = wall.drawTile();
        player1.getHandData().draw(drawnTile);
        std::cout << "Hand: " << player1.getHandData().printHand() << std::endl;
        std::cout << "What tile would you like to discard? ";
        std::cin >> discardTile;
        player1.getHandData().addToHand(drawnTile); // Add the drawn tile to the hand before discarding
        player1.getHandData().discard(convertTileToInt(discardTile));
    }
}
