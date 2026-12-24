#include "Game.h"
#include <iostream>
#include <stdexcept>
#include <string>
using namespace riichi;

namespace {
    void check(bool condition, const std::string& message) {
        if (!condition) {
            throw std::runtime_error(message);
        }
    }
    template <class F> void rejects(F operation) {
        bool rejected = false;
        try {
            operation();
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        check(rejected, "Invalid analysis input accepted");
    }
    Counts counts(std::initializer_list<int> types) {
        Counts result{};
        for (int type : types) {
            ++result[type];
        }
        return result;
    }
    Hand handFromCounts(const Counts& counts) {
        Hand hand;
        for (int type = 0; type < 34; ++type) {
            for (int copy = 0; copy < counts[type]; ++copy) {
                hand.concealed.push_back(static_cast<TileId>(type * 4 + copy));
            }
        }
        return hand;
    }
    bool hasWait(const std::vector<Decomposition>& shapes, WaitShape wait) {
        return std::any_of(shapes.begin(), shapes.end(), [=](const Decomposition& shape) {
            return shape.wait == wait;
        });
    }
    struct AlternateRules : HandRules {
        mutable int interpretationCalls = 0;
        int allowedWin = 31;
        Counts interpret(const Hand& hand) const override {
            ++interpretationCalls;
            return hand.counts();
        }
        std::vector<Decomposition> completions(const Hand& hand, int type) const override {
            std::vector<Decomposition> result = HandRules::completions(hand, type);
            // A minimal alternate eligibility condition demonstrates dispatch from waits.
            return type == allowedWin ? result : std::vector<Decomposition>{};
        }
    };
    struct SwappedSuits : HandRules {
        static int mappedType(int type) {
            return type < 9 ? type + 9 : type < 18 ? type - 9 : type;
        }
        Counts interpret(const Hand& hand) const override {
            Counts interpreted{};
            for (TileId tile : hand.concealed) {
                ++interpreted[mappedType(tileType(tile))];
            }
            return interpreted;
        }
        std::vector<Decomposition> completions(const Hand& hand, int type) const override {
            return winningDecompositions(interpret(hand), hand.melds, mappedType(type));
        }
    };
} // namespace

int main() {
    try {
        HandRules rules;
        Counts ordinary = counts({0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31, 31});
        std::vector<Decomposition> shapes = winningDecompositions(ordinary, {}, 31);
        check(shapes.size() == 1 && shapes[0].shape == HandShape::Standard &&
                  shapes[0].wait == WaitShape::Tanki,
              "Ordinary pair wait");
        check(hasWait(winningDecompositions(ordinary, {}, 2), WaitShape::Penchan), "Edge wait");
        check(hasWait(winningDecompositions(ordinary, {}, 1), WaitShape::Kanchan), "Closed wait");
        check(hasWait(winningDecompositions(ordinary, {}, 0), WaitShape::Ryanmen),
              "Two-sided wait");
        check(hasWait(winningDecompositions(ordinary, {}, 27), WaitShape::Shanpon), "Triplet wait");
        check(shanten(ordinary) == -1, "Ordinary shanten agreement");
        --ordinary[31];
        Hand waitingHand = handFromCounts(ordinary);
        check(rules.waits(waitingHand) == std::vector<int>{31}, "Physical wait result");
        AlternateRules alternate;
        check(alternate.waits(waitingHand) == std::vector<int>{31} &&
                  alternate.interpretationCalls > 0,
              "Waits use virtual completions and interpretation");
        check(alternate.distance(waitingHand) == 0, "Distance uses shared interpretation");
        alternate.allowedWin = 33;
        check(alternate.waits(waitingHand).empty(), "Waits honor alternate completion policy");

        SwappedSuits swapped;
        Counts mappedExample = counts({0, 1, 2, 3, 4, 5, 18, 19, 20, 27, 27, 27, 6, 6});
        Hand mappedHand = handFromCounts(mappedExample);
        check(swapped.interpret(mappedHand)[15] == 2 && swapped.distance(mappedHand) == -1 &&
                  !swapped.completions(mappedHand, 6).empty(),
              "Remapped tile interpretation shared by completion and distance");
        --mappedExample[6];
        check(swapped.waits(handFromCounts(mappedExample)) ==
                  rules.waits(handFromCounts(mappedExample)),
              "Waits return physical types under a suit remapping");

        Counts ambiguous = counts({0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6});
        shapes = winningDecompositions(ambiguous, {}, 6);
        bool pairs = false, standard = false;
        for (const Decomposition& shape : shapes) {
            pairs |= shape.shape == HandShape::SevenPairs;
            standard |= shape.shape == HandShape::Standard;
        }
        check(pairs && standard && shanten(ambiguous) == -1, "Ambiguous seven-pairs decomposition");
        Counts orphans = counts({0, 8, 9, 17, 18, 26, 27, 28, 29, 30, 31, 32, 33, 33});
        shapes = winningDecompositions(orphans, {}, 33);
        check(shapes.size() == 1 && shapes[0].shape == HandShape::ThirteenOrphans &&
                  shanten(orphans) == -1,
              "Thirteen orphans completion");
        Counts notSevenPairs = counts({0, 0, 0, 0, 9, 9, 18, 18, 27, 27, 28, 28, 29, 29});
        check(winningDecompositions(notSevenPairs, {}, 29).empty(), "Quad is not two pairs");

        Meld quad{MeldKind::Quad, {108, 109, 110, 111}, true, {}, {}};
        Counts reduced = counts({0, 1, 2, 9, 10, 11, 18, 19, 20, 31, 31});
        shapes = winningDecompositions(reduced, {quad}, 31);
        check(shapes.size() == 1 && shapes[0].groups[0].fixed && shapes[0].groups[0].concealed &&
                  shanten(reduced, 1) == -1,
              "Concealed quad occupies one group");
        --reduced[31];
        Hand quadHand = handFromCounts(reduced);
        quadHand.melds = {quad};
        check(rules.waits(quadHand) == std::vector<int>{31}, "Waits skip all four fixed copies");

        rejects([&] {
            winningDecompositions(reduced, {quad}, 34);
        });
        rejects([&] {
            winningDecompositions(reduced, {quad}, -1);
        });
        rejects([&] {
            winningDecompositions(reduced, {quad}, 33);
        });
        rejects([&] {
            winningDecompositions(reduced, {quad}, 31);
        });
        Counts invalid = reduced;
        invalid[27] = 1;
        rejects([&] {
            winningDecompositions(invalid, {quad}, 31);
        });
        invalid = reduced;
        invalid[0] = -1;
        rejects([&] {
            winningDecompositions(invalid, {quad}, 31);
        });
        invalid[0] = 5;
        rejects([&] {
            winningDecompositions(invalid, {quad}, 31);
        });
        Meld malformed = quad;
        malformed.tiles.pop_back();
        rejects([&] {
            winningDecompositions(reduced, {malformed}, 31);
        });
        malformed = quad;
        malformed.kind = MeldKind::SequenceQuad;
        rejects([&] {
            winningDecompositions(reduced, {malformed}, 31);
        });
        malformed = {MeldKind::Sequence, {28, 32, 36}, false, {}, {}};
        rejects([&] {
            winningDecompositions(reduced, {malformed}, 31);
        });
        malformed = {MeldKind::Triplet, {108, 108, 110}, false, {}, {}};
        rejects([&] {
            winningDecompositions(reduced, {malformed}, 31);
        });

        // Independent generated complete shapes exercise agreement across suit/rank boundaries.
        for (int first = 0; first < 7; ++first) {
            for (int second = 0; second < 7; ++second) {
                Counts generated{};
                for (int offset = 0; offset < 3; ++offset) {
                    ++generated[first + offset];
                    ++generated[9 + second + offset];
                    ++generated[18 + first + offset];
                }
                generated[27] = 3;
                generated[31] = 2;
                check(!winningDecompositions(generated, {}, 31).empty() && shanten(generated) == -1,
                      "Generated structural/shanten agreement");
                --generated[31];
                check(shanten(generated) == 0 &&
                          rules.waits(handFromCounts(generated)) == std::vector<int>{31},
                      "Generated waits/shanten agreement");
            }
        }
        std::cout << "All analysis checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
