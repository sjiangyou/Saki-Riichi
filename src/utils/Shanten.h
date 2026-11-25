#ifndef SHANTEN_H
#define SHANTEN_H

#include <string>
#include <array>
#include <vector>

bool tenpai(std::array<std::string, 13> hand, std::string drawnTile, std::vector<std::string> melds);
int shanten(std::array<std::string, 13> hand, std::string drawnTile, std::vector<std::string> melds);
bool furiten(std::array<std::string, 13> hand, std::string drawnTile, std::vector<std::string> discardPond);

#endif
