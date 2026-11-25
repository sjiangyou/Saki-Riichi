#ifndef SCORING_H
#define SCORING_H

int calculateBasePoints(const std::array<std::string, 13>& hand, const std::string& winningTile, bool isOpen, bool isTsumo);
int calculateFu(const std::array<std::string, 13>& hand, const std::string& winningTile, bool isOpen, bool isTsumo);
