#include "Game.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <source_location>
#include <stdexcept>

using namespace riichi;

namespace {
    void check(bool condition, std::source_location location =
                   std::source_location::current()) {
        if (!condition) {
            throw std::runtime_error("Alternate sequence test failed at line " +
                                     std::to_string(location.line()));
        }
    }

    Counts countsOf(std::initializer_list<int> types) {
        Counts counts{};
        for (int type : types) {
            ++counts[type];
        }
        return counts;
    }

    Hand handOf(std::initializer_list<int> types) {
        Hand hand;
        Counts copies{};
        for (int type : types) {
            hand.concealed.push_back(static_cast<TileId>(4 * type + copies[type]++));
        }
        return hand;
    }

    bool hasWait(const std::vector<Decomposition>& shapes, WaitShape wait,
                 const std::array<int, 3>& sequence) {
        return std::any_of(shapes.begin(), shapes.end(), [&](const Decomposition& shape) {
            return shape.wait == wait &&
                   std::any_of(shape.groups.begin(), shape.groups.end(),
                               [&](const Group& group) {
                                   return group.kind == MeldKind::Sequence &&
                                          group.sequenceTypes == sequence;
                               });
        });
    }

    void waitPositions() {
        const std::initializer_list<int> rest =
            {9, 10, 11, 18, 19, 20, 6, 6, 6, 31, 31};
        for (const std::pair<int, WaitShape>& example :
             std::array<std::pair<int, WaitShape>, 3>{
                 {{1, WaitShape::Ryanmen}, {4, WaitShape::Kanchan},
                  {7, WaitShape::Ryanmen}}}) {
            Counts hand = countsOf(rest);
            ++hand[3];
            ++hand[5];
            ++hand[example.first];
            std::array<int, 3> sequence = example.first == 1
                                              ? std::array<int, 3>{1, 3, 5}
                                          : example.first == 4
                                              ? std::array<int, 3>{3, 4, 5}
                                              : std::array<int, 3>{3, 5, 7};
            check(hasWait(winningDecompositions(hand, {}, example.first,
                                                SequenceRule::Arithmetic),
                          example.second, sequence));
        }
        Counts edge = countsOf(rest);
        ++edge[0];
        ++edge[4];
        ++edge[8];
        check(hasWait(winningDecompositions(edge, {}, 8, SequenceRule::Arithmetic),
                      WaitShape::Penchan, {0, 4, 8}));
        check(!hasWait(winningDecompositions(edge, {}, 8), WaitShape::Penchan,
                       {0, 4, 8}));

        Counts wrap = countsOf(rest);
        ++wrap[0];
        ++wrap[1];
        ++wrap[8];
        check(hasWait(winningDecompositions(wrap, {}, 8, SequenceRule::Wrapping),
                      WaitShape::Ryanmen, {0, 1, 8}));
        check(winningDecompositions(wrap, {}, 8, SequenceRule::Wrapping, false).empty());
        Meld completedWrap{MeldKind::Sequence, {0, 28, 32}, false, 1, 0};
        Counts withFixed = countsOf(rest);
        check(!winningDecompositions(withFixed, {completedWrap}, 31,
                                     SequenceRule::Wrapping, false).empty());
        Counts gap = countsOf(rest);
        ++gap[0];
        ++gap[7];
        ++gap[8];
        check(hasWait(winningDecompositions(gap, {}, 8, SequenceRule::Wrapping),
                      WaitShape::Kanchan, {0, 7, 8}));
        Counts preWin = countsOf(rest);
        ++preWin[0];
        ++preWin[4];
        check(shanten(preWin, 0, SequenceRule::Arithmetic) == 0);
        std::vector<int> waits = waitingTiles(preWin, 0, SequenceRule::Arithmetic);
        check(std::find(waits.begin(), waits.end(), 8) != waits.end());
    }

    void sequenceYakuAndPond() {
        Hand sera = handOf({0, 3, 6, 0, 3, 6, 9, 12, 15, 18, 21, 24, 31, 31});
        WinContext context;
        context.winner = 0;
        context.source = 1;
        context.dealer = 0;
        context.seatWind = 27;
        context.roundWind = 27;
        context.winningTile = sera.concealed.back();
        context.sequenceRule = SequenceRule::Arithmetic;
        ScoringPolicy scorer;
        ScoreResult score = scorer.score(sera, context);
        check(score.eligible);
        check(std::any_of(score.yaku.begin(), score.yaku.end(), [](const Yaku& yaku) {
            return yaku.name == "iipeikou";
        }));
        check(std::any_of(score.yaku.begin(), score.yaku.end(), [](const Yaku& yaku) {
            return yaku.name == "sanshoku doujun";
        }));
        check(std::none_of(score.yaku.begin(), score.yaku.end(), [](const Yaku& yaku) {
            return yaku.name == "ittsuu";
        }));
        GameState seraState{Wall(8)};
        seraState.mode = GameMode::Saki;
        seraState.activeCards[0] = eguchiSeraCard;
        seraState.players[0].hand = sera;
        context.sequenceRule = SequenceRule::Ordinary;
        check(scorer.score(seraState, context).eligible);
        seraState.mode = GameMode::Ordinary;
        bool ordinaryRejected = false;
        try {
            ordinaryRejected = !scorer.score(seraState, context).eligible;
        } catch (const std::invalid_argument&) {
            ordinaryRejected = true;
        }
        check(ordinaryRejected);
        context.sequenceRule = SequenceRule::Arithmetic;

        Hand ryanmen = handOf(
            {1, 3, 5, 9, 10, 11, 12, 13, 14, 24, 25, 26, 19, 19});
        context.winningTile = ryanmen.concealed.front();
        ScoreResult pinfu = scorer.score(ryanmen, context);
        check(std::any_of(pinfu.yaku.begin(), pinfu.yaku.end(), [](const Yaku& yaku) {
            return yaku.name == "pinfu";
        }));
        Hand kanchan = handOf(
            {3, 4, 5, 9, 10, 11, 12, 13, 14, 24, 25, 26, 19, 19});
        context.winningTile = kanchan.concealed[1];
        ScoreResult middle = scorer.score(kanchan, context);
        check(std::none_of(middle.yaku.begin(), middle.yaku.end(), [](const Yaku& yaku) {
            return yaku.name == "pinfu";
        }));

        GameState state{Wall(7)};
        state.mode = GameMode::Saki;
        state.activeCards[0] = maseYuukoCard;
        state.players[0].hand = handOf(
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 13, 13, 13, 31, 31});
        context.sequenceRule = SequenceRule::Ordinary;
        context.winningTile = state.players[0].hand.concealed.back();
        ScoreResult base = scorer.score(state, context);
        check(base.eligible);
        for (int copy = 0; copy < 3; ++copy) {
            state.players[0].pond.push_back(
                {static_cast<TileId>(4 * 30 + copy), false, copy != 1});
        }
        check(scorer.score(state, context).abilityHan == base.abilityHan + 1);
        state.players[0].pond.push_back({static_cast<TileId>(4 * 30 + 3), false});
        check(scorer.score(state, context).abilityHan == base.abilityHan + 1);
        state.duel = DuelState{1, 0};
        check(scorer.score(state, context).abilityHan == base.abilityHan);
    }

    std::array<int, 13> range(int first) {
        std::array<int, 13> result{};
        std::iota(result.begin(), result.end(), first);
        return result;
    }

    GameState dealt(const std::array<std::array<int, 13>, 4>& hands, int drawType) {
        Counts copies{};
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                int type = hands[player][index];
                check(copies[type] < 4);
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        order.push_back(static_cast<TileId>(4 * drawType + copies[drawType]++));
        for (int type = 0; type < 34; ++type) {
            while (copies[type] < 4) {
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        GameState state{Wall(order)};
        state.mode = GameMode::Saki;
        for (int index = 0; index < 13; ++index) {
            for (Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        return state;
    }

    void callRules() {
        std::array<int, 13> discardHand = range(2);
        discardHand[0] = 8;
        std::array<int, 13> maseHand =
            {0, 1, 8, 8, 15, 16, 17, 18, 19, 20, 21, 22, 23};
        GameState state = dealt({discardHand, maseHand, range(13), range(13)}, 24);
        state.activeCards[1] = maseYuukoCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId tile = *std::find_if(game.state().players[0].hand.concealed.begin(),
                                    game.state().players[0].hand.concealed.end(),
                                    [](TileId id) { return tileType(id) == 8; });
        game.apply({Action::Discard, 0, tile});
        std::vector<Command> options = game.legalReactions(1);
        check(std::none_of(options.begin(), options.end(), [](const Command& command) {
            return command.action == Action::Pon;
        }));
        std::vector<Command>::const_iterator chii =
            std::find_if(options.begin(), options.end(), [](const Command& command) {
                return command.action == Action::Chii &&
                       tileType(command.consumed[0]) != tileType(command.consumed[1]);
            });
        check(chii != options.end());
        game.apply(*chii);
        game.apply({Action::Pass, 2, {}});
        game.apply({Action::Pass, 3, {}});
        check(game.state().players[1].hand.melds.size() == 1);
        check(game.legalKans(1).empty());

        std::array<int, 13> seraHand =
            {0, 4, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25};
        GameState seraState = dealt({discardHand, seraHand, range(13), range(13)}, 24);
        seraState.activeCards[1] = eguchiSeraCard;
        Game sera(seraState);
        sera.apply({Action::Draw, 0, {}});
        tile = *std::find_if(sera.state().players[0].hand.concealed.begin(),
                             sera.state().players[0].hand.concealed.end(),
                             [](TileId id) { return tileType(id) == 8; });
        sera.apply({Action::Discard, 0, tile});
        options = sera.legalReactions(1);
        check(std::any_of(options.begin(), options.end(), [](const Command& command) {
            if (command.action != Action::Chii) {
                return false;
            }
            std::array<int, 2> types = {tileType(command.consumed[0]),
                                        tileType(command.consumed[1])};
            std::sort(types.begin(), types.end());
            return types == std::array<int, 2>{0, 4};
        }));

        std::array<int, 13> kanHand =
            {27, 27, 27, 0, 1, 2, 9, 10, 11, 18, 19, 20, 31};
        GameState kanState = dealt({kanHand, range(0), range(13), range(13)}, 27);
        kanState.activeCards[0] = maseYuukoCard;
        Game maseKan(kanState);
        maseKan.apply({Action::Draw, 0, {}});
        check(maseKan.legalKans(0).empty());
        bool rejected = false;
        try {
            maseKan.apply({Action::Ankan, 0, maseKan.state().players[0].hand.drawn});
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        check(rejected);
    }
}

int main() {
    try {
        waitPositions();
        sequenceYakuAndPond();
        callRules();
        std::cout << "Alternate sequence card tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
