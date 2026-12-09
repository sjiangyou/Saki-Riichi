#ifndef SHANTEN_H
#define SHANTEN_H

#include <array>
#include <vector>

int shanten(std::array<int, 34> hand, std::array<int, 34> melded, int numMelds);
bool tenpai(std::array<int, 34> hand, std::array<int, 34> melded, int numMelds);
bool furiten(std::array<int, 34> hand, std::array<int, 34> melded, int numMelds, std::vector<int> discardPond);

#endif
