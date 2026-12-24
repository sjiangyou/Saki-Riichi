#include "Game.h"
#include "View.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <stdexcept>

using namespace riichi;

void check(bool condition, int line) {
    if (!condition) {
        throw std::runtime_error("Extra turn test failed at line " + std::to_string(line));
    }
}
#define check(condition) check((condition), __LINE__)

template <class Function> void rejects(Function function) {
    bool rejected = false;
    try { function(); } catch (const std::exception&) { rejected = true; }
    check(rejected);
}

void passReactions(Game& game) {
    int discarder = game.state().reaction->discarder;
    for (int player = 0; player < 4; ++player) {
        if (player != discarder && !game.state().reaction->responses[player]) {
            game.apply({Action::Pass, player, {}});
        }
    }
}

void discardDrawnAndPass(Game& game) {
    int player = game.state().currentPlayer;
    game.apply({Action::Draw, player, {}});
    game.apply({Action::Discard, player, game.state().players[player].hand.drawn});
    passReactions(game);
}

struct DiscardGrant : TimingPolicy {
    std::vector<std::string> options(const GameState& state, TimingPoint point,
                                     int player) const override {
        if (point == TimingPoint::AfterReaction && state.turnAdvanceDiscarder == player &&
            player == 0 && !state.extraTurnCooldown[player]) {
            return {"extra"};
        }
        return {};
    }
    void resolve(GameState& state, TimingPoint, int player,
                 const std::string&) const override {
        requestExtraTurn(state, player);
    }
};

struct BeforeDiscardGrant : TimingPolicy {
    std::vector<std::string> options(const GameState& state, TimingPoint point,
                                     int player) const override {
        if (point == TimingPoint::BeforeDiscard && player == 0 &&
            state.players[0].discardHistory.empty()) {
            return {"extra"};
        }
        return {};
    }
    void resolve(GameState& state, TimingPoint, int player,
                 const std::string&) const override {
        requestExtraTurn(state, player);
    }
};

struct CallGrant : TimingPolicy {
    std::vector<std::string> options(const GameState& state, TimingPoint point,
                                     int player) const override {
        if (point == TimingPoint::AfterReaction && state.choice->resumePhase == Phase::Discard &&
            player == 1 && state.currentPlayer == 1 &&
            !state.players[1].hand.melds.empty()) {
            return {"extra"};
        }
        return {};
    }
    void resolve(GameState& state, TimingPoint, int player,
                 const std::string&) const override {
        requestExtraTurn(state, player);
    }
};

struct LastWallGrant : TimingPolicy {
    std::vector<std::string> options(const GameState& state, TimingPoint point,
                                     int player) const override {
        if (point == TimingPoint::AfterReaction && state.turnAdvanceDiscarder == player &&
            state.wall.empty() && !state.extraTurnCooldown[player] &&
            !state.players[player].pond.empty()) {
            return {"extra from pond"};
        }
        return {};
    }
    void resolve(GameState& state, TimingPoint, int player,
                 const std::string&) const override {
        requestExtraTurn(state, player, TileLocation{TileZone::Pond, 0, player});
    }
};

std::pair<int, TileId> ponSeed() {
    for (int seed = 1; seed < 1000; ++seed) {
        Game game(seed);
        game.apply({Action::Draw, 0, {}});
        for (TileId tile : game.state().players[0].hand.concealed) {
            int type = tileType(tile);
            int count = static_cast<int>(std::count_if(
                game.state().players[1].hand.concealed.begin(),
                game.state().players[1].hand.concealed.end(),
                [&](TileId other) { return tileType(other) == type; }));
            if (count >= 2) {
                return {seed, tile};
            }
        }
    }
    throw std::logic_error("No pon fixture found");
}

GameState ronFixture() {
    const std::array<int, 13> winner =
        {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
    std::array<int, 34> copies{};
    std::vector<TileId> order;
    for (int index = 0; index < 13; ++index) {
        for (int player = 0; player < 4; ++player) {
            int type = player == 1 ? winner[index]
                       : player == 2 ? 13 + index : index;
            check(copies[type] < 4);
            order.push_back(static_cast<TileId>(type * 4 + copies[type]++));
        }
    }
    order.push_back(static_cast<TileId>(31 * 4 + copies[31]++));
    for (int type = 0; type < 34; ++type) {
        while (copies[type] < 4) {
            order.push_back(static_cast<TileId>(type * 4 + copies[type]++));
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

int main() {
    try {
        auto makeGame = [](int seed, std::shared_ptr<const TimingPolicy> policy) {
            return Game(seed, {}, std::make_shared<ReactionPolicy>(),
                        std::make_shared<HandRules>(), nullptr, {policy}, GameMode::Saki);
        };
        Game game = makeGame(123, std::make_shared<DiscardGrant>());
        discardDrawnAndPass(game);
        check(game.state().phase == Phase::Choice);
        check(game.state().choice->point == TimingPoint::AfterReaction);
        game.apply({Action::Choose, 0, {}, {}, "extra"});
        check(game.state().phase == Phase::Draw);
        check(game.state().currentPlayer == 0);
        check(game.state().turnIsExtra && game.state().extraTurnCooldown[0]);
        check(game.state().extraTurnsTaken[0] == 1);
        check(viewFor(game.state(), 2).turnIsExtra);
        discardDrawnAndPass(game);
        check(game.state().currentPlayer == 1);
        check(!game.state().turnIsExtra && game.state().extraTurnCooldown[0]);
        for (int player = 1; player < 4; ++player) {
            check(game.state().currentPlayer == player);
            discardDrawnAndPass(game);
        }
        check(game.state().currentPlayer == 0);
        check(!game.state().extraTurnCooldown[0]);
        discardDrawnAndPass(game);
        game.apply({Action::Choose, 0, {}, {}, "extra"});
        check(game.state().extraTurnsTaken[0] == 2);
        Game::validateIntegrity(game.state());

        std::shared_ptr<const TimingPolicy> duplicateGrant =
            std::make_shared<DiscardGrant>();
        Game duplicate(123, {}, std::make_shared<ReactionPolicy>(),
                       std::make_shared<HandRules>(), nullptr,
                       {duplicateGrant, duplicateGrant}, GameMode::Saki);
        discardDrawnAndPass(duplicate);
        duplicate.apply({Action::Choose, 0, {}, {}, "extra"});
        check(duplicate.state().phase == Phase::Choice);
        duplicate.apply({Action::Choose, 0, {}, {}, "extra"});
        check(duplicate.state().extraTurnsTaken[0] == 1);

        auto [seed, ponTile] = ponSeed();
        Game called = makeGame(seed, std::make_shared<BeforeDiscardGrant>());
        called.apply({Action::Draw, 0, {}});
        called.apply({Action::Choose, 0, {}, {}, "extra"});
        called.apply({Action::Discard, 0, ponTile});
        std::vector<Command> options = called.legalReactions(1);
        auto pon = std::find_if(options.begin(), options.end(),
                                [](const Command& command) { return command.action == Action::Pon; });
        check(pon != options.end());
        called.apply(*pon);
        called.apply({Action::Pass, 2, {}});
        called.apply({Action::Pass, 3, {}});
        check(called.state().currentPlayer == 1);
        check(!called.state().pendingExtraTurnPlayer);
        check(!called.state().turnIsExtra);

        Game callBase(seed, GameMode::Saki);
        GameState callState = callBase.state();
        callState.extraTurnCooldown[1] = true;
        Game caller(std::move(callState), {}, std::make_shared<ReactionPolicy>(),
                    std::make_shared<HandRules>(), nullptr,
                    {std::make_shared<CallGrant>()});
        caller.apply({Action::Draw, 0, {}});
        caller.apply({Action::Discard, 0, ponTile});
        options = caller.legalReactions(1);
        pon = std::find_if(options.begin(), options.end(),
                           [](const Command& command) { return command.action == Action::Pon; });
        check(pon != options.end());
        caller.apply(*pon);
        caller.apply({Action::Pass, 2, {}});
        caller.apply({Action::Pass, 3, {}});
        check(caller.state().phase == Phase::Choice);
        check(!caller.state().extraTurnCooldown[1]);
        caller.apply({Action::Choose, 1, {}, {}, "extra"});
        check(caller.state().phase == Phase::Discard);
        auto discardIt = std::find_if(
            caller.state().players[1].hand.concealed.begin(),
            caller.state().players[1].hand.concealed.end(), [&](TileId candidate) {
                return std::find(caller.state().forbiddenDiscards.begin(),
                                 caller.state().forbiddenDiscards.end(),
                                 tileType(candidate)) == caller.state().forbiddenDiscards.end();
            });
        check(discardIt != caller.state().players[1].hand.concealed.end());
        TileId discard = *discardIt;
        caller.apply({Action::Discard, 1, discard});
        passReactions(caller);
        check(caller.state().currentPlayer == 1);
        check(caller.state().turnIsExtra);

        Game ron(ronFixture(), {}, std::make_shared<ReactionPolicy>(),
                 std::make_shared<HandRules>(), nullptr,
                 {std::make_shared<BeforeDiscardGrant>()});
        ron.apply({Action::Draw, 0, {}});
        TileId winningTile = *ron.state().players[0].hand.drawn;
        ron.apply({Action::Choose, 0, {}, {}, "extra"});
        ron.apply({Action::Discard, 0, winningTile});
        std::vector<Command> ronOptions = ron.legalReactions(1);
        check(std::any_of(ronOptions.begin(), ronOptions.end(),
                          [](const Command& command) { return command.action == Action::Win; }));
        ron.apply({Action::Win, 1, winningTile});
        ron.apply({Action::Pass, 2, {}});
        ron.apply({Action::Pass, 3, {}});
        check(ron.state().phase == Phase::Ended);
        check(ron.state().extraTurnsTaken[0] == 0);

        Game last = makeGame(789, std::make_shared<LastWallGrant>());
        int steps = 0;
        while (!last.state().wall.empty()) {
            check(++steps < 100);
            discardDrawnAndPass(last);
        }
        check(last.state().phase == Phase::Choice);
        int lastDiscarder = *last.state().turnAdvanceDiscarder;
        GameState invalid = last.state();
        rejects([&] { requestExtraTurn(invalid, lastDiscarder); });
        check(!invalid.pendingExtraTurnPlayer);
        TileId pondTile = last.state().players[lastDiscarder].pond.front().tile;
        last.apply({Action::Choose, lastDiscarder, {}, {}, "extra from pond"});
        check(last.state().phase == Phase::Draw && last.state().turnIsExtra);
        check(last.state().currentPlayer == lastDiscarder);
        last.apply({Action::Draw, lastDiscarder, {}});
        check(last.state().players[lastDiscarder].hand.drawn == pondTile);
        last.apply({Action::Discard, lastDiscarder, pondTile});
        passReactions(last);
        check(last.state().phase == Phase::DrawReveal || last.state().phase == Phase::Ended);
        check(last.state().extraTurnsTaken[lastDiscarder] == 1);
        Game::validateIntegrity(last.state());

        std::cout << "Extra turn tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
