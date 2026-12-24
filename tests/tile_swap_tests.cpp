#include "Game.h"
#include "TileSwap.h"
#include <algorithm>
#include <iostream>
#include <source_location>
#include <stdexcept>

using namespace riichi;

void check(bool condition, std::source_location location = std::source_location::current()) {
    if (!condition) {
        throw std::runtime_error("Tile swap check failed at line " +
                                 std::to_string(location.line()));
    }
}

template <class Function> void rejects(Function function) {
    bool rejected = false;
    try {
        function();
    } catch (const std::exception&) {
        rejected = true;
    }
    check(rejected);
}

struct DrawnSwap : TimingPolicy {
    std::vector<std::string> options(const GameState& state, TimingPoint point,
                                     int player) const override {
        if (point == TimingPoint::BeforeDiscard && player == 0 &&
            !state.players[0].abilityState.contains("swapped")) {
            return {"exchange"};
        }
        return {};
    }

    void resolve(GameState& state, TimingPoint, int player,
                 const std::string&) const override {
        Hand& hand = state.players[player].hand;
        std::vector<TileId>::const_iterator found =
            std::find(hand.concealed.begin(), hand.concealed.end(), *hand.drawn);
        size_t index = static_cast<size_t>(std::distance(hand.concealed.cbegin(), found));
        swapTiles(state, {TileZone::ConcealedHand, index, player},
                  {TileZone::LiveWall, 0});
        state.players[player].abilityState["swapped"] = 1;
    }
};

int main() {
    try {
        Game game(123, {}, std::make_shared<ReactionPolicy>(),
                  std::make_shared<HandRules>(), nullptr,
                  {std::make_shared<DrawnSwap>()}, GameMode::Saki);
        game.apply({Action::Draw, 0, {}});
        check(game.state().phase == Phase::Choice);
        TileId originalDrawn = *game.state().players[0].hand.drawn;
        TileId originalWallFront = game.state().wall.live().front();
        game.apply({Action::Choose, 0, {}, {}, "exchange"});
        check(game.state().phase == Phase::Discard);
        check(game.state().players[0].hand.drawn == originalWallFront);
        check(game.state().wall.live().front() == originalDrawn);
        game.apply({Action::Discard, 0, originalWallFront});
        check(game.state().players[0].pond.back().tsumogiri);
        for (int player = 1; player < 4; ++player) {
            game.apply({Action::Pass, player, {}});
        }
        check(game.state().phase == Phase::Draw);
        game.apply({Action::Draw, 1, {}});
        check(game.state().players[1].hand.drawn == originalDrawn);
        Game::validateIntegrity(game.state());

        Game plain(456, GameMode::Saki);
        plain.apply({Action::Draw, 0, {}});
        GameState handState = plain.state();
        TileId first = *handState.players[0].hand.drawn;
        TileId second = handState.players[1].hand.concealed.front();
        size_t drawnIndex = handState.players[0].hand.concealed.size() - 1;
        swapTiles(handState, {TileZone::ConcealedHand, drawnIndex, 0},
                  {TileZone::ConcealedHand, 0, 1});
        check(handState.players[0].hand.drawn == second);
        check(handState.players[1].hand.concealed.front() == first);

        for (TileZone zone : {TileZone::LiveWall, TileZone::Replacement,
                              TileZone::Indicator, TileZone::UraIndicator}) {
            GameState state = plain.state();
            TileId oldHand = state.players[0].hand.concealed.front();
            TileSwapResult result = swapTiles(state, {TileZone::ConcealedHand, 0, 0},
                                              {zone, 0});
            check(result.first == oldHand);
            check(state.players[0].hand.concealed.front() == result.second);
            Game::validateIntegrity(state);
        }
        GameState fillerState = plain.state();
        fillerState.players[0].hand.concealed.push_back(fillerState.wall.drawReplacement());
        TileSwapResult fillerSwap = swapTiles(fillerState,
                                             {TileZone::ConcealedHand, 0, 0},
                                             {TileZone::Filler, 0});
        check(fillerState.players[0].hand.concealed.front() == fillerSwap.second);

        plain.apply({Action::Discard, 0, plain.state().players[0].hand.drawn});
        GameState unresolved = plain.state();
        TileId offered = unresolved.reaction->tile;
        rejects([&] {
            swapTiles(unresolved, {TileZone::Pond, 0, 0},
                      {TileZone::ConcealedHand, 0, 1});
        });
        check(unresolved.players[0].pond.front().tile == offered);
        for (int player = 1; player < 4; ++player) {
            plain.apply({Action::Pass, player, {}});
        }
        GameState pondState = plain.state();
        TileId replacement = pondState.players[1].hand.concealed.front();
        swapTiles(pondState, {TileZone::Pond, 0, 0},
                  {TileZone::ConcealedHand, 0, 1});
        check(pondState.players[0].pond.front().tile == replacement);
        check(pondState.players[0].discardHistory.front().tile == offered);
        check(pondState.players[0].furitenTiles == std::vector<TileId>{replacement});
        GameState repeatedClaim = pondState;
        recordClaim(repeatedClaim, offered, 0);
        repeatedClaim.players[1].hand.concealed.erase(
            repeatedClaim.players[1].hand.concealed.begin());
        repeatedClaim.players[1].pond.push_back({offered, false, true});
        repeatedClaim.players[1].discardHistory.push_back({offered, false, true});
        rebuildFuritenTiles(repeatedClaim);
        check(std::find(repeatedClaim.players[0].furitenTiles.begin(),
                        repeatedClaim.players[0].furitenTiles.end(), offered) !=
              repeatedClaim.players[0].furitenTiles.end());
        check(std::find(repeatedClaim.players[1].furitenTiles.begin(),
                        repeatedClaim.players[1].furitenTiles.end(), offered) !=
              repeatedClaim.players[1].furitenTiles.end());
        Game::validateIntegrity(repeatedClaim);
        GameState calledAgain = repeatedClaim;
        calledAgain.players[1].pond.pop_back();
        calledAgain.players[1].discardHistory.back().claimed = true;
        calledAgain.players[2].hand.concealed.push_back(offered);
        recordClaim(calledAgain, offered, 1);
        check(std::find(calledAgain.players[0].furitenTiles.begin(),
                        calledAgain.players[0].furitenTiles.end(), offered) !=
              calledAgain.players[0].furitenTiles.end());
        check(std::find(calledAgain.players[1].furitenTiles.begin(),
                        calledAgain.players[1].furitenTiles.end(), offered) !=
              calledAgain.players[1].furitenTiles.end());
        Game::validateIntegrity(calledAgain);
        rejects([&] {
            swapTiles(pondState, {TileZone::Pond, 0, 0}, {TileZone::Pond, 0, 0});
        });
        rejects([&] {
            swapTiles(pondState, {TileZone::LiveWall, 999},
                      {TileZone::ConcealedHand, 0, 0});
        });
        check(pondState.players[0].pond.front().tile == replacement);
        Game continued(pondState);
        continued.apply({Action::Draw, 1, {}});
        continued.apply({Action::Discard, 1, continued.state().players[1].hand.drawn});
        Game::validateIntegrity(continued.state());

        std::cout << "Tile swap tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
