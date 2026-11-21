#include <iostream>
#include <string>
#include <array>

#include "Player.h"
#include "Hand.h"
#include "Wall.h"


int main(){
    Wall wall;
    Player player1("Player 1", 0);
    // Player Player2("Player 2", 0);
    // Player player3("Player 3", 0);
    // Player player4("Player 4", 0);

    player1.getHandData().resetHand();
    player1.getHandData().drawHaipai(wall);

    while(!wall.isEmpty()){
        int discardIndex;
        std::string drawnTile = wall.drawTile();
        player1.getHandData().draw(drawnTile);
        std::cout << "Hand: " << player1.getHandData().printHand() << " Drawn Tile: " << player1.getHandData().getDrawnTile() << std::endl;
        std::cout << "Enter the index of the tile to discard (0-12) or 13 for Tsumogiri: ";
        std::cin >> discardIndex;
        player1.getHandData().discard(discardIndex);
        player1.getHandData().arrangeHand();
    }
}
