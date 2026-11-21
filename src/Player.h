#ifndef PLAYER_H
#define PLAYER_H

#include <string>

#include "Hand.h"

class Player{
    std::string name;
    int score;
    Hand handData;

public:
    Player(std::string playerName, int initialScore);
    void setName(std::string playerName);
    void setScore(int newScore);
    std::string getName();
    int getScore();
    Hand& getHandData();
};

#endif 
