#include "Game.h"
#include "TileSwap.h"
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
            throw std::runtime_error("Nanpo/Nelly test failed at line " +
                                     std::to_string(location.line()));
        }
    }

    std::array<int, 13> range(int first) {
        std::array<int, 13> result{};
        std::iota(result.begin(), result.end(), first);
        return result;
    }

    GameState dealt(const std::array<std::array<int, 13>, 4>& hands, int drawType) {
        std::array<int, 34> copies{};
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                int type = hands[player][index];
                check(copies[type] < 4);
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        check(copies[drawType] < 4);
        order.push_back(static_cast<TileId>(4 * drawType + copies[drawType]++));
        for (int type = 33; type >= 0; --type) {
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

    void choose(Game& game, const std::string& option) {
        const ChoiceWindow& choice = *game.state().choice;
        check(std::find(choice.options.begin(), choice.options.end(), option) !=
              choice.options.end());
        game.apply({Action::Choose, choice.player, {}, {}, option});
    }

    void nanpoFirstDiscard() {
        GameState state = dealt({range(0), range(13), range(13), range(13)}, 0);
        state.roundWind = 28;
        state.activeCards[0] = nanpoKazueCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId original = *game.state().players[0].hand.drawn;
        check(game.state().phase == Phase::Choice);
        choose(game, "nanpo:draw");
        check(game.state().nanpoReturn.has_value());
        std::array<TileId, 2> extra = game.state().nanpoReturn->extraTiles;
        const std::vector<TileId>& tiles = game.state().players[0].hand.concealed;
        size_t first = static_cast<size_t>(std::find(tiles.begin(), tiles.end(), extra[0]) -
                                           tiles.begin());
        size_t second = static_cast<size_t>(std::find(tiles.begin(), tiles.end(), extra[1]) -
                                            tiles.begin());
        choose(game, "nanpo:" + std::to_string(first) + ":" +
                     std::to_string(second));
        check(game.state().phase == Phase::Discard);
        check(game.state().players[0].hand.drawn == original);
        check(game.state().players[0].hand.concealed.size() == 14);
        check(game.state().wall.zoneSize(WallZone::Filler) == 2);
    }

    void nanpoSecondRowRiichi() {
        GameState state = dealt({range(0), range(13), range(13), range(13)}, 13);
        state.roundWind = 28;
        state.currentPlayer = 1;
        state.activeCards[0] = nanpoKazueCard;
        state.players[0].riichi = true;
        for (int index = 0; index < 11; ++index) {
            TileId tile = state.wall.takeLive(1);
            state.players[1].pond.push_back({tile, false, true});
            state.players[1].discardHistory.push_back({tile, false, true});
            state.players[1].discardedTypes.push_back(tileType(tile));
        }
        Game game(state);
        game.apply({Action::Draw, 1, {}});
        TileId discard = *game.state().players[1].hand.drawn;
        game.apply({Action::Discard, 1, discard});
        check(game.state().firstSecondRowTile == discard);
        check(game.state().phase == Phase::Choice);
        check(game.state().choice->player == 0);
        choose(game, "nanpo:draw");
        check(game.state().choice->options.size() == 1);
        choose(game, game.state().choice->options.front());
        check(!game.state().nanpoReturn);
        check(!game.state().players[0].hand.drawn);
    }

    void nanpoSkipsWithoutTwoSources() {
        GameState state = dealt({range(0), range(13), range(13), range(13)}, 13);
        state.roundWind = 28;
        state.currentPlayer = 1;
        state.activeCards[0] = nanpoKazueCard;
        for (int index = 0; index < 11; ++index) {
            TileId tile = state.wall.takeLive(1);
            state.players[1].pond.push_back({tile, false, true});
            state.players[1].discardHistory.push_back({tile, false, true});
            state.players[1].discardedTypes.push_back(tileType(tile));
        }
        rebuildFuritenTiles(state);
        while (state.wall.live().size() > 2) {
            TileId tile = state.wall.takeLive(2);
            state.setAside.push_back({tile, 0, false});
        }
        Game game(state);
        game.apply({Action::Draw, 1, {}});
        TileId discard = *game.state().players[1].hand.drawn;
        game.apply({Action::Discard, 1, discard});
        check(game.state().wall.live().size() == 1);
        check(game.state().phase == Phase::Reaction);
        check(!game.state().nanpoReturn);
    }

    void nellyAbortiveDraw() {
        std::array<int, 13> terminals =
            {0, 8, 9, 17, 18, 26, 27, 28, 29, 30, 31, 32, 33};
        GameState state = dealt({terminals, range(13), range(13), range(13)}, 0);
        state.activeCards[1] = nellyVirsaladzeCard;
        state.riichiPot = 2000;
        state.cardBetPot = 1500;
        int before = state.players[1].score;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::NineTerminals, 0, {}});
        check(game.state().endReason == EndReason::NineTerminals);
        check(game.state().players[1].score == before + 6500);
        check(game.state().riichiPot == 0 && game.state().cardBetPot == 0);
        check(game.state().roundSettlement->nellyPotRecipient == 1);
        check(game.state().roundSettlement->nellyRiichiPotAward == 2000);
        check(game.state().roundSettlement->nellyCardBetPotAward == 1500);
        check(game.state().drawOutcome->payments.size() == 3);
        check(game.state().roundSettlement->payments.size() == 3);
    }

    void nellyDealIn() {
        std::array<int, 13> waiting =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 3};
        GameState state = dealt({range(13), waiting, range(13), range(13)}, 3);
        state.activeCards[0] = nellyVirsaladzeCard;
        state.riichiPot = 2000;
        state.cardBetPot = 1500;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId offered = *game.state().players[0].hand.drawn;
        game.apply({Action::Discard, 0, offered});
        std::vector<Command> responses = game.legalReactions(1);
        auto ron = std::find_if(responses.begin(), responses.end(),
                                [](const Command& command) {
                                    return command.action == Action::Win;
                                });
        check(ron != responses.end());
        game.apply(*ron);
        game.apply({Action::Pass, 2, {}});
        game.apply({Action::Pass, 3, {}});
        check(game.state().endReason == EndReason::Win);
        check(game.state().wins[0].riichiPotAward == 0);
        check(game.state().wins[0].cardBetPotAward == 0);
        check(game.state().roundSettlement->nellyPotRecipient == 0);
        check(game.state().roundSettlement->nellyRiichiPotAward == 2000);
        check(game.state().roundSettlement->nellyCardBetPotAward == 1500);
        check(game.state().nellyPayments.size() == 3);
    }

    void nellyRiichiTurn(int earlierDiscards, int expectedBonus) {
        std::array<int, 13> waiting =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 3};
        GameState state = dealt({waiting, range(13), range(13), range(13)}, 3);
        state.activeCards[0] = nellyVirsaladzeCard;
        state.nellyPreviousDealIn[0] = true;
        for (int index = 0; index < earlierDiscards; ++index) {
            TileId tile = state.wall.takeLive(1);
            state.players[0].pond.push_back({tile, false, true});
            state.players[0].discardHistory.push_back({tile, false, true});
            state.players[0].discardedTypes.push_back(tileType(tile));
        }
        rebuildFuritenTiles(state);
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId drawn = *game.state().players[0].hand.drawn;
        game.apply({Action::Riichi, 0, drawn});
        check(game.state().nellyRiichiBonus[0] == expectedBonus);
        for (int player = 1; player < 4; ++player) {
            game.apply({Action::Pass, player, {}});
        }
        check(game.state().players[0].riichi);
        WinContext context;
        context.winner = 0;
        context.source = 1;
        context.dealer = 0;
        context.seatWind = 27;
        context.roundWind = 27;
        context.riichi = true;
        context.winningTile = static_cast<TileId>(4 * 3 + 2);
        ScoringPolicy policy;
        ScoreResult score = policy.score(game.state(), context);
        check(score.eligible && score.abilityHan == expectedBonus);
    }
}

int main() {
    try {
        nanpoFirstDiscard();
        nanpoSecondRowRiichi();
        nanpoSkipsWithoutTwoSources();
        nellyAbortiveDraw();
        nellyDealIn();
        nellyRiichiTurn(0, 2);
        nellyRiichiTurn(6, 1);
        nellyRiichiTurn(8, 0);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
