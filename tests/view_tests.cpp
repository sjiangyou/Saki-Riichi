#include "TileSwap.h"
#include "View.h"
#include <algorithm>
#include <iostream>
#include <numeric>
#include <source_location>
#include <stdexcept>

using namespace riichi;

void check(bool condition, std::source_location location = std::source_location::current()) {
    if (!condition) {
        throw std::runtime_error("View check failed at line " +
                                 std::to_string(location.line()));
    }
}

GameState meldState(const std::array<TileId, 4>& target, MeldKind kind) {
    std::vector<TileId> order(136);
    std::iota(order.begin(), order.end(), 0);
    for (size_t index = 0; index < target.size(); ++index) {
        std::vector<TileId>::iterator found =
            std::find(order.begin(), order.end(), target[index]);
        std::swap(order[index * 4], *found);
    }
    GameState state{Wall(order)};
    state.mode = GameMode::Saki;
    for (int index = 0; index < 13; ++index) {
        for (Player& player : state.players) {
            player.hand.concealed.push_back(state.wall.draw());
        }
    }
    std::vector<TileId> tiles(state.players[0].hand.concealed.begin(),
                              state.players[0].hand.concealed.begin() + 4);
    state.players[0].hand.concealed.erase(state.players[0].hand.concealed.begin(),
                                         state.players[0].hand.concealed.begin() + 4);
    state.players[0].hand.melds.push_back({kind, tiles, true, {}, {}});
    Game::validateIntegrity(state);
    return state;
}

struct PrivateChoice : TimingPolicy {
    std::vector<std::string> options(const GameState&, TimingPoint point,
                                     int player) const override {
        return point == TimingPoint::BeforeDraw && player == 0
                   ? std::vector<std::string>{"private"} : std::vector<std::string>{};
    }
    void resolve(GameState&, TimingPoint, int, const std::string&) const override {
    }
};

int main() {
    try {
        Game game(123, GameMode::Saki);
        GameView self = viewFor(game.state(), 0);
        GameView other = viewFor(game.state(), 1);
        check(self.seats[0].hand.size() == 13 && other.seats[0].hand.size() == 13);
        check(std::all_of(self.seats[0].hand.begin(), self.seats[0].hand.end(),
                          [](const TileView& tile) { return tile.face.has_value(); }));
        check(std::all_of(other.seats[0].hand.begin(), other.seats[0].hand.end(),
                          [](const TileView& tile) { return !tile.face.has_value(); }));
        check(other.doraIndicators.size() == 1 && other.uraIndicators.empty());
        check(other.knownWallTiles.empty());
        check(other.liveWallCount == game.state().wall.live().size());

        GameState selective = game.state();
        TileId known = selective.players[0].hand.concealed.front();
        revealTileTo(selective, known, 2);
        check(viewFor(selective, 2).seats[0].hand[0].face->type == tileType(known));
        check(!viewFor(selective, 1).seats[0].hand[0].face);
        hideTileFrom(selective, known, 0);
        check(!viewFor(selective, 0).seats[0].hand[0].face);
        revealHandTo(selective, 0, 1);
        GameView revealedHand = viewFor(selective, 1);
        check(std::all_of(revealedHand.seats[0].hand.begin(),
                          revealedHand.seats[0].hand.end(),
                          [](const TileView& tile) { return tile.face.has_value(); }));
        TileId nextWall = selective.wall.live().front();
        revealTileTo(selective, nextWall, 2);
        check(viewFor(selective, 2).knownWallTiles.size() == 1);
        check(viewFor(selective, 2).knownWallTiles.front().tile.type == tileType(nextWall));
        check(viewFor(selective, 1).knownWallTiles.empty());
        clearTileVisibilityFor(selective, nextWall, 2);
        check(viewFor(selective, 2).knownWallTiles.empty());

        GameState mixed = game.state();
        TileId publicHandTile = mixed.players[0].hand.concealed.front();
        for (int viewer = 0; viewer < 4; ++viewer) {
            revealTileTo(mixed, publicHandTile, viewer);
        }
        for (int viewer = 1; viewer < 4; ++viewer) {
            GameView view = viewFor(mixed, viewer);
            check(view.seats[0].hand[0].face->type == tileType(publicHandTile));
            check(!view.seats[0].hand[1].face);
        }
        swapTiles(mixed, {TileZone::ConcealedHand, 0, 0},
                  {TileZone::ConcealedHand, 0, 1});
        check(viewFor(mixed, 2).seats[1].hand[0].face->type == tileType(publicHandTile));
        check(!viewFor(mixed, 2).seats[0].hand[0].face);

        GameState ankan = meldState({0, 1, 2, 3}, MeldKind::Quad);
        GameView ankanView = viewFor(ankan, 1);
        check(ankanView.seats[0].melds[0].concealed);
        check(ankanView.seats[0].melds[0].tiles.size() == 4);
        for (const TileFace& tile : ankanView.seats[0].melds[0].tiles) {
            check(tile.type == 0);
            check(!tile.red.has_value());
        }
        GameState upgraded = ankan;
        Meld& upgradedMeld = upgraded.players[0].hand.melds[0];
        upgradedMeld.concealed = false;
        upgradedMeld.sourcePlayer = 3;
        upgradedMeld.calledTile = upgradedMeld.tiles[2];
        upgradedMeld.addedKan = true;
        GameView upgradedGameView = viewFor(upgraded, 1);
        const MeldView& upgradedView = upgradedGameView.seats[0].melds[0];
        check(upgradedView.sourceOffset == 3);
        check(upgradedView.calledIndex == 2);
        check(upgradedView.addedKan);
        GameState anchan = meldState({0, 4, 8, 12}, MeldKind::SequenceQuad);
        GameView anchanView = viewFor(anchan, 1);
        check(anchanView.seats[0].melds[0].concealed);
        for (int index = 0; index < 4; ++index) {
            check(anchanView.seats[0].melds[0].tiles[index].type == index);
        }

        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        GameState facedown = game.state();
        facedown.players[0].pond.back().faceUp = false;
        check(viewFor(facedown, 0).seats[0].pond.back().face.has_value());
        check(viewFor(facedown, 0).seats[0].pond.back().faceDown);
        check(!viewFor(facedown, 1).seats[0].pond.back().face);
        check(viewFor(facedown, 1).seats[0].pond.back().faceDown);
        game.apply({Action::Pass, 1, {}});
        check(viewFor(game.state(), 2).reaction->awaitingYourResponse);
        game.apply({Action::Pass, 2, {}});
        game.apply({Action::Pass, 3, {}});
        GameState swappedPond = game.state();
        swappedPond.players[0].pond.back().faceUp = false;
        bool blockedSwap = false;
        try {
            swapTiles(swappedPond, {TileZone::Pond, 0, 0},
                      {TileZone::ConcealedHand, 0, 1});
        } catch (const std::invalid_argument&) {
            blockedSwap = true;
        }
        check(blockedSwap);
        swappedPond.players[0].pond.back().faceUp = true;
        swapTiles(swappedPond, {TileZone::Pond, 0, 0},
                  {TileZone::ConcealedHand, 0, 1});
        swappedPond.players[0].pond.back().faceUp = false;
        check(!viewFor(swappedPond, 0).seats[0].pond[0].face);

        GameState ended = game.state();
        ended.phase = Phase::Ended;
        ended.endReason = EndReason::Win;
        WinOutcome win{};
        win.winner = 0;
        ended.wins.push_back(win);
        GameView endedView = viewFor(ended, 1);
        check(std::all_of(endedView.seats[0].hand.begin(),
                          endedView.seats[0].hand.end(),
                          [](const TileView& tile) { return tile.face.has_value(); }));
        check(!endedView.seats[2].hand.front().face);
        hideHandFrom(ended, 0, 1);
        check(!viewFor(ended, 1).seats[0].hand.front().face);
        check(viewFor(ended, 2).seats[0].hand.front().face.has_value());
        ended.players[0].riichi = true;
        check(viewFor(ended, 2).uraIndicators.size() == 1);

        Game privateGame(123, {}, std::make_shared<ReactionPolicy>(),
                         std::make_shared<HandRules>(), nullptr,
                         {std::make_shared<PrivateChoice>()}, GameMode::Saki);
        check(viewFor(privateGame.state(), 0).choice->options ==
              std::vector<std::string>{"private"});
        check(!viewFor(privateGame.state(), 1).choice);

        std::cout << "View tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
