#include "Game.h"
#include "View.h"
#include <algorithm>
#include <array>
#include <numeric>
#include <source_location>
#include <stdexcept>

using namespace riichi;

namespace {
    void check(bool condition,
               std::source_location location = std::source_location::current()) {
        if (!condition) {
            throw std::runtime_error("Kanbara test failed at line " +
                                     std::to_string(location.line()));
        }
    }

    void physicalDeal() {
        check(kanbaraSatomiCard == 0);
        check(kanbaraSatomiCard != fukujiMihokoCard);
        check(cardName(kanbaraSatomiCard) == "Kanbara Satomi");
        for (GameMode mode : {GameMode::Ordinary, GameMode::Saki}) {
            for (int dealer : {0, 2}) {
                Wall expected(312);
                Game game(312, mode, dealer);
                const GameState& state = game.state();
                check(expected.physicalDeal());
                check(expected.dice().has_value());
                int sum = (*expected.dice())[0] + (*expected.dice())[1];
                check(expected.breakSide() == (sum - 1) % 4);
                check(expected.breakStack() == sum);
                std::array<std::vector<TileId>, 4> hands;
                for (int pass = 0; pass < 3; ++pass) {
                    for (int offset = 0; offset < 4; ++offset) {
                        for (int tile = 0; tile < 4; ++tile) {
                            hands[(dealer + offset) % 4].push_back(expected.draw());
                        }
                    }
                }
                for (int offset = 0; offset < 4; ++offset) {
                    hands[(dealer + offset) % 4].push_back(expected.draw());
                }
                for (int player = 0; player < 4; ++player) {
                    check(state.players[player].hand.concealed == hands[player]);
                }
                check(state.wall.live() == expected.live());
                check(state.wall.dead() == expected.dead());
                check(state.wall.activeSide() == expected.activeSide());
                check(viewFor(state, 0).activeWallOwner ==
                      (dealer + *expected.activeSide()) % 4);
            }
        }
        std::vector<TileId> order(136);
        std::iota(order.begin(), order.end(), 0);
        Wall fixture(order);
        check(!fixture.physicalDeal());
        check(!fixture.activeSide());
        check(fixture.draw() == 0);
        check(!fixture.activeSide());
    }

    void wallSideTracksDrawsOnly() {
        Wall wall(713);
        check(wall.activeSide() == std::nullopt);
        std::uint8_t nextSide = *wall.liveSide(0);
        wall.draw();
        check(wall.activeSide() == nextSide);
        wall.drawReplacement();
        check(wall.activeSide() == nextSide);
        size_t later = 0;
        while (later < wall.live().size() && wall.liveSide(later) == nextSide) {
            ++later;
        }
        check(later < wall.live().size());
        std::uint8_t selectedSide = *wall.liveSide(later);
        wall.drawAt(later);
        check(wall.activeSide() == selectedSide);
        check(wall.dead().size() == 14);
    }

    bool makeReady(GameState& state, int winner) {
        constexpr std::array<int, 13> types =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        for (size_t slot = 0; slot < types.size(); ++slot) {
            if (tileType(state.players[winner].hand.concealed[slot]) == types[slot]) {
                continue;
            }
            size_t later = slot + 1;
            while (later < types.size() &&
                   tileType(state.players[winner].hand.concealed[later]) != types[slot]) {
                ++later;
            }
            if (later < types.size()) {
                swapTiles(state, {TileZone::ConcealedHand, slot, winner},
                          {TileZone::ConcealedHand, later, winner});
                continue;
            }
            const std::vector<TileId>& live = state.wall.live();
            std::vector<TileId>::const_iterator found =
                std::find_if(live.begin(), live.end(), [&](TileId tile) {
                    return tileType(tile) == types[slot];
                });
            if (found == live.end()) {
                return false;
            }
            swapTiles(state, {TileZone::ConcealedHand, slot, winner},
                      {TileZone::LiveWall, static_cast<size_t>(found - live.begin())});
        }
        const std::vector<TileId>& live = state.wall.live();
        std::vector<TileId>::const_iterator found =
            std::find_if(live.begin(), live.end(), [](TileId tile) {
                return tileType(tile) == 31;
            });
        if (found == live.end()) {
            return false;
        }
        swapTiles(state, {TileZone::LiveWall, 0},
                  {TileZone::LiveWall, static_cast<size_t>(found - live.begin())});
        return true;
    }

    GameState readyOnSide(int winner, int side) {
        for (std::uint32_t seed = 0; seed < 10000; ++seed) {
            GameState state = Game(seed, GameMode::Saki).state();
            if (state.wall.liveSide(0) != side || !makeReady(state, winner)) {
                continue;
            }
            state.currentPlayer = winner;
            state.phase = Phase::Draw;
            state.choice.reset();
            state.openingInterrupted = true;
            Game::validateIntegrity(state);
            return state;
        }
        throw std::runtime_error("No seeded Kanbara fixture");
    }

    void passChoices(Game& game) {
        while (game.state().phase == Phase::Choice) {
            game.apply({Action::Pass, game.state().choice->player, {}});
        }
    }

    WinOutcome win(GameState state, int winner) {
        Game game(state);
        passChoices(game);
        game.apply({Action::Draw, winner, {}});
        passChoices(game);
        game.apply({Action::Win, winner, *game.state().players[winner].hand.drawn});
        return game.state().wins.front();
    }

    void extraIndicators() {
        GameState state = readyOnSide(0, 0);
        const std::vector<TileId>& candidates = state.wall.live();
        std::vector<TileId>::const_iterator boost =
            std::find_if(candidates.begin(), candidates.end(), [](TileId tile) {
                return tileType(tile) == 8;
            });
        check(boost != candidates.end());
        swapTiles(state, {TileZone::Indicator, 1},
                  {TileZone::LiveWall, static_cast<size_t>(boost - candidates.begin())});
        WinOutcome baseline = win(state, 0);
        state.activeCards[0] = kanbaraSatomiCard;
        WinOutcome boosted = win(state, 0);
        check(boosted.score.doraHan > baseline.score.doraHan);
        Game game(state);
        passChoices(game);
        game.apply({Action::Draw, 0, {}});
        passChoices(game);
        check(viewFor(game.state(), 1).activeWallOwner == 0);
        TileId second = game.state().wall.indicator(1);
        TileId third = game.state().wall.indicator(2);
        game.apply({Action::Win, 0, *game.state().players[0].hand.drawn});
        check(game.state().kanbaraRevealedDora ==
              (std::vector<TileId>{second, third}));
        check(viewFor(game.state(), 1).doraIndicators.size() == 3);

        state.players[0].riichi = true;
        Game riichi(state);
        passChoices(riichi);
        riichi.apply({Action::Draw, 0, {}});
        passChoices(riichi);
        riichi.apply({Action::Win, 0, *riichi.state().players[0].hand.drawn});
        check(riichi.state().kanbaraRevealedUra.size() == 2);
        check(viewFor(riichi.state(), 1).uraIndicators.size() == 3);

        state.activeIndicators = 5;
        state.kansByPlayer[0] = 4;
        Game seven(state);
        passChoices(seven);
        seven.apply({Action::Draw, 0, {}});
        passChoices(seven);
        const std::vector<TileId>& live = seven.state().wall.live();
        TileId sixth = live[live.size() - 2];
        TileId seventh = live[live.size() - 4];
        TileId sixthUra = live[live.size() - 1];
        TileId seventhUra = live[live.size() - 3];
        seven.apply({Action::Win, 0, *seven.state().players[0].hand.drawn});
        check(seven.state().kanbaraRevealedDora ==
              (std::vector<TileId>{sixth, seventh}));
        check(seven.state().kanbaraRevealedUra ==
              (std::vector<TileId>{sixthUra, seventhUra}));
        check(viewFor(seven.state(), 1).doraIndicators.size() == 7);
        check(viewFor(seven.state(), 1).uraIndicators.size() == 7);
    }

    void halvedWinPayment() {
        GameState state = readyOnSide(1, 1);
        WinOutcome ordinary = win(state, 1);
        state.activeCards[0] = kanbaraSatomiCard;
        WinOutcome modified = win(state, 1);
        check(ordinary.payments.size() == modified.payments.size());
        for (size_t index = 0; index < ordinary.payments.size(); ++index) {
            const Payment& old = ordinary.payments[index];
            const Payment& current = modified.payments[index];
            check(current.from == old.from && current.to == old.to);
            check(current.points == ((old.points + 199) / 200) * 100);
        }
    }

    void doubledOutgoingPayment() {
        GameState state = readyOnSide(0, 1);
        WinOutcome ordinary = win(state, 0);
        state.activeCards[0] = kanbaraSatomiCard;
        WinOutcome modified = win(state, 0);
        check(ordinary.payments.size() == modified.payments.size());
        for (size_t index = 0; index < ordinary.payments.size(); ++index) {
            const Payment& old = ordinary.payments[index];
            const Payment& current = modified.payments[index];
            check(current.from == old.from && current.to == old.to);
            check(current.points == old.points * (old.from == 1 ? 2 : 1));
        }

        state.players[1].riichi = true;
        WinOutcome protectedOwner = win(state, 0);
        check(protectedOwner.payments.size() == ordinary.payments.size());
        for (size_t index = 0; index < ordinary.payments.size(); ++index) {
            check(protectedOwner.payments[index].from == ordinary.payments[index].from);
            check(protectedOwner.payments[index].to == ordinary.payments[index].to);
            check(protectedOwner.payments[index].points == ordinary.payments[index].points);
        }
    }

    std::vector<Payment> drawPayments(GameState state, int tenpai) {
        for (int player = 0; player < 4; ++player) {
            const std::vector<TileId>& live = state.wall.live();
            std::vector<TileId>::const_iterator found =
                std::find_if(live.begin(), live.end(), [](TileId tile) {
                    int type = tileType(tile);
                    return type < 27 && type % 9 > 0 && type % 9 < 8;
                });
            check(found != live.end());
            TileId tile = state.wall.takeLive(found - live.begin());
            state.players[player].pond.push_back({tile, false});
            state.players[player].discardHistory.push_back({tile, false});
        }
        state.phase = Phase::DrawReveal;
        state.choice.reset();
        state.drawReveal = DrawRevealWindow{};
        state.drawReveal->structuralTenpai[tenpai] = true;
        Game game(state);
        for (int player = 0; player < 4; ++player) {
            game.apply({player == tenpai ? Action::ShowTenpai : Action::Pass,
                        player, {}});
        }
        return game.state().drawOutcome->payments;
    }

    void notenPayments() {
        GameState state = Game(0, GameMode::Saki).state();
        for (std::uint32_t seed = 1; state.wall.activeSide() != 1; ++seed) {
            check(seed < 10000);
            state = Game(seed, GameMode::Saki).state();
        }
        check(state.wall.activeSide() == 1);
        std::vector<Payment> ordinaryOutgoing = drawPayments(state, 0);
        std::vector<Payment> ordinaryIncoming = drawPayments(state, 1);
        state.activeCards[0] = kanbaraSatomiCard;
        std::vector<Payment> modifiedOutgoing = drawPayments(state, 0);
        std::vector<Payment> modifiedIncoming = drawPayments(state, 1);
        check(ordinaryOutgoing.size() == modifiedOutgoing.size());
        check(ordinaryIncoming.size() == modifiedIncoming.size());
        for (size_t index = 0; index < ordinaryOutgoing.size(); ++index) {
            const Payment& old = ordinaryOutgoing[index];
            const Payment& current = modifiedOutgoing[index];
            check(current.from == old.from && current.to == old.to);
            check(current.points == old.points * (old.from == 1 ? 2 : 1));
        }
        for (size_t index = 0; index < ordinaryIncoming.size(); ++index) {
            const Payment& old = ordinaryIncoming[index];
            const Payment& current = modifiedIncoming[index];
            check(current.from == old.from && current.to == old.to);
            check(current.points == old.points);
        }
    }
}

int main() {
    physicalDeal();
    wallSideTracksDrawsOnly();
    extraIndicators();
    halvedWinPayment();
    doubledOutgoingPayment();
    notenPayments();
}
