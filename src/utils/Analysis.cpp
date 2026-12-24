#include "Analysis.h"
#include <algorithm>
#include <numeric>
#include <set>
#include <stdexcept>

namespace riichi {
    namespace {
        int interpretedType(TileId tile, bool windsAsWest) {
            int type = tileType(tile);
            return windsAsWest && type >= 27 && type <= 30 ? 29 : type;
        }
        Group fixedGroup(const Meld& meld, SequenceRule rule, bool windsAsWest) {
            if (meld.kind != MeldKind::Sequence && meld.kind != MeldKind::Triplet &&
                meld.kind != MeldKind::Quad && meld.kind != MeldKind::SequenceQuad) {
                throw std::invalid_argument("Unsupported ordinary meld kind");
            }
            const std::size_t size =
                meld.kind == MeldKind::Quad || meld.kind == MeldKind::SequenceQuad ? 4 : 3;
            if (meld.tiles.size() != size) {
                throw std::invalid_argument("Invalid fixed meld size");
            }
            std::vector<int> types;
            for (TileId tile : meld.tiles) {
                types.push_back(interpretedType(tile, windsAsWest));
            }
            std::sort(types.begin(), types.end());
            if (meld.kind == MeldKind::Sequence || meld.kind == MeldKind::SequenceQuad) {
                int length = static_cast<int>(size);
                if ((length == 3 && !isSequence({types[0], types[1], types[2]}, rule)) ||
                    (length == 4 && (types[0] >= 27 || types[0] % 9 > 5 ||
                                     types[0] / 9 != types[3] / 9 ||
                                     types[1] != types[0] + 1 ||
                                     types[2] != types[0] + 2 ||
                                     types[3] != types[0] + 3))) {
                    throw std::invalid_argument("Invalid fixed sequence");
                }
            } else if (types.front() != types.back()) {
                throw std::invalid_argument("Invalid fixed triplet or quad");
            }
            if (meld.concealed && meld.kind != MeldKind::Quad &&
                meld.kind != MeldKind::SequenceQuad) {
                throw std::invalid_argument("Only a quad can be a concealed fixed ordinary meld");
            }
            Group group{meld.kind, types[0], meld.concealed, true};
            if (meld.kind == MeldKind::Sequence) {
                group.sequenceTypes = {types[0], types[1], types[2]};
            }
            return group;
        }

        bool terminalOrHonor(int type) {
            return type >= 27 || type % 9 == 0 || type % 9 == 8;
        }

        int sequenceMiddle(const std::array<int, 3>& types, SequenceRule rule) {
            if (rule == SequenceRule::Wrapping && types[0] < 27 &&
                types[0] % 9 == 0 && types[2] % 9 == 8) {
                return types[1] % 9 == 7 ? types[2] : types[0];
            }
            return types[1];
        }

        WaitShape sequenceWait(const std::array<int, 3>& types, int winningType,
                               SequenceRule rule) {
            if (types[0] >= 27) {
                if ((types[0] == 27 && winningType == 27) ||
                    (types[0] == 28 && winningType == 30)) {
                    return WaitShape::Ryanmen;
                }
                return WaitShape::Special;
            }
            if (winningType == sequenceMiddle(types, rule)) {
                return WaitShape::Kanchan;
            }
            std::array<int, 2> held{};
            int index = 0;
            for (int type : types) {
                if (type != winningType) {
                    held[index++] = type;
                }
            }
            int outerCompletions = 0;
            for (const std::array<int, 3>& candidate : sequencePatterns(rule)) {
                if (std::find(candidate.begin(), candidate.end(), held[0]) != candidate.end() &&
                    std::find(candidate.begin(), candidate.end(), held[1]) != candidate.end() &&
                    (candidate[0] / 9 == held[0] / 9) &&
                    (sequenceMiddle(candidate, rule) == held[0] ||
                     sequenceMiddle(candidate, rule) == held[1])) {
                    ++outerCompletions;
                }
            }
            return outerCompletions >= 2 ? WaitShape::Ryanmen : WaitShape::Penchan;
        }

        void addPlacements(const Decomposition& shape, int winningType, SequenceRule rule,
                           std::vector<Decomposition>& results) {
            if (!shape.pairFixed && shape.pair == winningType) {
                Decomposition result = shape;
                result.wait = WaitShape::Tanki;
                results.push_back(result);
            }
            for (std::size_t i = 0; i < shape.groups.size(); ++i) {
                const Group& group = shape.groups[i];
                if (group.fixed) {
                    continue;
                }
                Decomposition result = shape;
                result.winningGroup = static_cast<int>(i);
                if (group.kind == MeldKind::Triplet && group.type == winningType) {
                    result.wait = WaitShape::Shanpon;
                } else if (group.kind == MeldKind::Sequence &&
                           std::find(group.sequenceTypes.begin(), group.sequenceTypes.end(),
                                     winningType) != group.sequenceTypes.end()) {
                    result.wait = sequenceWait(group.sequenceTypes, winningType, rule);
                } else {
                    continue;
                }
                results.push_back(result);
            }
        }
    } // namespace

    std::vector<std::array<int, 3>> sequencePatterns(SequenceRule rule) {
        std::vector<std::array<int, 3>> result;
        for (int suit = 0; suit < 3; ++suit) {
            int base = 9 * suit;
            for (int start = 0; start <= 6; ++start) {
                result.push_back({base + start, base + start + 1, base + start + 2});
            }
            if (rule == SequenceRule::Wrapping) {
                result.push_back({base, base + 7, base + 8});
                result.push_back({base, base + 1, base + 8});
            } else if (rule == SequenceRule::Arithmetic) {
                for (int step = 2; step <= 4; ++step) {
                    for (int start = 0; start + 2 * step < 9; ++start) {
                        result.push_back({base + start, base + start + step,
                                          base + start + 2 * step});
                    }
                }
            }
        }
        if (rule == SequenceRule::Honor) {
            result.push_back({27, 28, 29});
            result.push_back({28, 29, 30});
            result.push_back({31, 32, 33});
        }
        return result;
    }

    bool isSequence(const std::array<int, 3>& types, bool honorSequences) {
        return isSequence(types, honorSequences ? SequenceRule::Honor
                                                : SequenceRule::Ordinary);
    }

    bool isSequence(const std::array<int, 3>& types, SequenceRule rule) {
        std::vector<std::array<int, 3>> patterns = sequencePatterns(rule);
        return std::find(patterns.begin(), patterns.end(), types) != patterns.end();
    }

    bool isShiisuupuutaa(const Counts& counts) {
        int tiles = 0;
        for (int type = 0; type < 34; ++type) {
            if (counts[type] < 0 || counts[type] > 1) {
                return false;
            }
            tiles += counts[type];
            if (type < 27 && counts[type]) {
                for (int distance = 1; distance <= 2; ++distance) {
                    if (type + distance < 27 &&
                        (type + distance) / 9 == type / 9 &&
                        counts[type + distance]) {
                        return false;
                    }
                }
            }
        }
        return tiles == 14;
    }

    void validateOrdinaryHand(const Counts& concealed, const std::vector<Meld>& melds,
                              bool honorSequences) {
        validateOrdinaryHand(concealed, melds,
                             honorSequences ? SequenceRule::Honor : SequenceRule::Ordinary);
    }

    void validateOrdinaryHand(const Counts& concealed, const std::vector<Meld>& melds,
                              SequenceRule rule, bool windsAsWest,
                              int wildcardType) {
        if (melds.size() > 4) {
            throw std::invalid_argument("Too many fixed melds");
        }
        Counts total = concealed;
        for (int type = 0; type < 34; ++type) {
            int count = concealed[type];
            if (count < 0 ||
                (count > 4 && !(windsAsWest && type == 29) &&
                 !(type == wildcardType && count == 5))) {
                throw std::invalid_argument("Invalid concealed tile count");
            }
        }
        std::set<TileId> fixedTiles;
        for (const Meld& meld : melds) {
            if (meld.kind == MeldKind::Pair) {
                if (meld.concealed || meld.tiles.size() != 2 ||
                    interpretedType(meld.tiles[0], windsAsWest) !=
                        interpretedType(meld.tiles[1], windsAsWest)) {
                    throw std::invalid_argument("Invalid fixed pair");
                }
            } else {
                fixedGroup(meld, rule, windsAsWest);
            }
            for (TileId tile : meld.tiles) {
                if (!fixedTiles.insert(tile).second) {
                    throw std::invalid_argument("Duplicate physical tile in fixed melds");
                }
                int type = interpretedType(tile, windsAsWest);
                if (++total[type] > 4 && !(windsAsWest && type == 29) &&
                    !(type == wildcardType && total[type] == 5)) {
                    throw std::invalid_argument("More than four copies of a tile");
                }
            }
        }
    }

    std::vector<Decomposition>
    winningDecompositions(Counts concealed, const std::vector<Meld>& melds, int winningType,
                          bool honorSequences) {
        return winningDecompositions(concealed, melds, winningType,
                                     honorSequences ? SequenceRule::Honor
                                                    : SequenceRule::Ordinary);
    }

    std::vector<Decomposition>
    winningDecompositions(Counts concealed, const std::vector<Meld>& melds, int winningType,
                          SequenceRule rule, bool concealedSpecial, bool windsAsWest,
                          bool allowShiisuupuutaa, int wildcardType) {
        validateOrdinaryHand(concealed, melds, rule, windsAsWest, wildcardType);
        if (winningType < 0 || winningType >= 34 || concealed[winningType] == 0) {
            throw std::invalid_argument("Winning tile must be present in concealed counts");
        }
        int fixedPairs = static_cast<int>(std::count_if(
            melds.begin(), melds.end(), [](const Meld& meld) { return meld.kind == MeldKind::Pair; }));
        if (std::accumulate(concealed.begin(), concealed.end(), 0) !=
            14 - 3 * static_cast<int>(melds.size()) + fixedPairs) {
            throw std::invalid_argument("Completion analysis requires a complete-size hand");
        }
        std::vector<Decomposition> results;
        if (allowShiisuupuutaa && melds.empty() && isShiisuupuutaa(concealed)) {
            results.push_back({HandShape::Shiisuupuutaa, {}, -1, false,
                               WaitShape::Special, -1});
        }
        if (fixedPairs == static_cast<int>(melds.size())) {
            int pairs = fixedPairs;
            std::array<bool, 34> pairTypes{};
            bool distinctPairs = true;
            for (const Meld& meld : melds) {
                int type = interpretedType(meld.tiles[0], windsAsWest);
                distinctPairs &= !pairTypes[type];
                pairTypes[type] = true;
            }
            for (int type = 0; type < 34; ++type) {
                if (concealed[type] == 2) {
                    distinctPairs &= !pairTypes[type];
                    pairTypes[type] = true;
                    ++pairs;
                } else if (concealed[type] != 0) {
                    distinctPairs = false;
                }
            }
            if (pairs == 7 && distinctPairs && concealed[winningType] == 2) {
                results.push_back({HandShape::SevenPairs, {}, -1, false,
                                   WaitShape::Tanki, -1});
            }
        }
        if (melds.empty()) {
            bool orphans = true;
            for (int type = 0; type < 34; ++type) {
                if (terminalOrHonor(type)) {
                    orphans &= concealed[type] >= 1;
                } else {
                    orphans &= concealed[type] == 0;
                }
            }
            if (orphans) {
                results.push_back({HandShape::ThirteenOrphans, {}, -1, false,
                                   WaitShape::Special, -1});
            }
        }
        if (fixedPairs > 1) {
            return results;
        }
        Decomposition shape;
        for (const Meld& meld : melds) {
            if (meld.kind == MeldKind::Pair) {
                shape.pair = interpretedType(meld.tiles[0], windsAsWest);
                shape.pairFixed = true;
            } else {
                shape.groups.push_back(fixedGroup(meld, rule, windsAsWest));
            }
        }
        auto search = [&](auto&& self) -> void {
            int type = 0;
            while (type < 34 && concealed[type] == 0) {
                ++type;
            }
            if (type == 34) {
                if (shape.groups.size() == 4) {
                    addPlacements(shape, winningType,
                                  concealedSpecial ? rule : SequenceRule::Ordinary, results);
                }
                return;
            }
            if (shape.groups.size() == 4) {
                return;
            }
            if (concealed[type] >= 3) {
                concealed[type] -= 3;
                shape.groups.push_back({MeldKind::Triplet, type, true, false});
                self(self);
                shape.groups.pop_back();
                concealed[type] += 3;
            }
            if (type < 27 && type % 9 <= 6 && concealed[type + 1] && concealed[type + 2]) {
                --concealed[type];
                --concealed[type + 1];
                --concealed[type + 2];
                shape.groups.push_back({MeldKind::Sequence, type, true, false,
                                        {type, type + 1, type + 2}});
                self(self);
                shape.groups.pop_back();
                ++concealed[type];
                ++concealed[type + 1];
                ++concealed[type + 2];
            }
            if (concealedSpecial && rule != SequenceRule::Ordinary) {
                for (const std::array<int, 3>& sequence : sequencePatterns(rule)) {
                    if (sequence[0] != type ||
                        (sequence[0] < 27 && sequence[1] == type + 1 &&
                         sequence[2] == type + 2) ||
                        !concealed[sequence[1]] || !concealed[sequence[2]]) {
                        continue;
                    }
                    --concealed[sequence[0]];
                    --concealed[sequence[1]];
                    --concealed[sequence[2]];
                    shape.groups.push_back({MeldKind::Sequence, type, true, false, sequence});
                    self(self);
                    shape.groups.pop_back();
                    ++concealed[sequence[0]];
                    ++concealed[sequence[1]];
                    ++concealed[sequence[2]];
                }
            }
        };
        if (shape.pairFixed) {
            search(search);
        } else {
            for (int pair = 0; pair < 34; ++pair) {
                if (concealed[pair] >= 2) {
                    shape.pair = pair;
                    concealed[pair] -= 2;
                    search(search);
                    concealed[pair] += 2;
                }
            }
        }
        return results;
    }
} // namespace riichi
