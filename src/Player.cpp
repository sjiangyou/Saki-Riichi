#include <string>

#include "Player.h"
#include "Hand.h"

Player::Player(std::string playerName, int initialScore){
    name = playerName;
    score = initialScore;
    handData = Hand();
    handData.resetHand();
}

void Player::setName(std::string playerName){
    name = playerName;
}

void Player::setScore(int newScore){
    score = newScore;
}

std::string Player::getName(){
    return name;
}

int Player::getScore(){
    return score;
}

Hand& Player::getHandData(){
    return handData;
}
