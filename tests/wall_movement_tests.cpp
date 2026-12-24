#include "View.h"
#include "TileSwap.h"
#include <algorithm>
#include <iostream>
#include <numeric>
#include <stdexcept>

using namespace riichi;

void check(bool condition, int line) {
    if (!condition) {
        throw std::runtime_error("Wall movement test failed at line " + std::to_string(line));
    }
}
#define check(condition) check((condition), __LINE__)

template <class Function> void rejects(Function function) {
    bool rejected = false;
    try { function(); } catch (const std::exception&) { rejected = true; }
    check(rejected);
}

struct AlternativeDraw : TimingPolicy {
    bool rinshan;
    explicit AlternativeDraw(bool replacement) : rinshan(replacement) {}
    std::vector<std::string> options(const GameState& state, TimingPoint point,
                                     int player) const override {
        if (player == 0 && state.history.empty() &&
            point == (rinshan ? TimingPoint::BeforeReplacementDraw : TimingPoint::BeforeDraw)) {
            return {"reserve"};
        }
        return {};
    }
    void resolve(GameState& state, TimingPoint, int player,
                 const std::string&) const override {
        setAsideTile(state, {TileZone::LiveWall, 0}, player);
        selectDrawSource(state, player, {TileZone::SetAside, state.setAside.size() - 1}, rinshan);
    }
};
struct PondDraw : TimingPolicy {
    std::vector<std::string> options(const GameState& state, TimingPoint point,
                                     int player) const override {
        return point == TimingPoint::BeforeDraw && player == 0 &&
                       !state.players[0].pond.empty()
                   ? std::vector<std::string>{"pond"} : std::vector<std::string>{};
    }
    void resolve(GameState& state, TimingPoint, int player,
                 const std::string&) const override {
        selectDrawSource(state, player, {TileZone::Pond, 0, player});
    }
};

struct BatchDraw : TimingPolicy {
    std::vector<TileLocation> sources;
    std::optional<size_t> drawnIndex;
    bool allowDeadWall = false;

    std::vector<std::string> options(const GameState&, TimingPoint point,
                                     int player) const override {
        return point == TimingPoint::BeforeDiscard && player == 0
                   ? std::vector<std::string>{"batch"} : std::vector<std::string>{};
    }
    void resolve(GameState& state, TimingPoint, int player,
                 const std::string&) const override {
        drawTilesFromSources(state, player, sources, drawnIndex, allowDeadWall);
    }
};

struct LiveRunChoice : TimingPolicy {
    std::vector<std::string> options(const GameState&, TimingPoint point,
                                     int player) const override {
        return point == TimingPoint::BeforeDraw && player == 0
                   ? std::vector<std::string>{"choose-run"} : std::vector<std::string>{};
    }
    void resolve(GameState& state, TimingPoint, int player,
                 const std::string&) const override {
        selectLiveTileFromRun(state, player, 3, 1);
    }
};

void testBatchWallMovement() {
    Game base(303, GameMode::Saki);
    GameState returned = base.state();
    TileId first = returned.players[0].hand.concealed[2];
    TileId second = returned.players[0].hand.concealed[5];
    TileId third = returned.players[0].hand.concealed[8];
    returned.players[0].hand.drawn = second;
    TileId pondReturn = returned.wall.takeLive(0);
    returned.players[0].pond.push_back({pondReturn, false, true});
    returned.players[0].discardHistory.push_back({pondReturn, false, true});
    returned.players[0].discardedTypes.push_back(tileType(pondReturn));
    TileId reserveReturn = returned.wall.takeLive(3);
    returned.setAside.push_back({reserveReturn, 0, true});
    rebuildFuritenTiles(returned);
    size_t wallSize = returned.wall.live().size();
    returnTilesToLiveEnd(returned, {{TileZone::ConcealedHand, 2, 0},
                                    {TileZone::ConcealedHand, 5, 0},
                                    {TileZone::ConcealedHand, 8, 0},
                                    {TileZone::Pond, 0, 0},
                                    {TileZone::SetAside, 0, 0}});
    check(returned.wall.live().size() == wallSize + 5);
    check(std::vector<TileId>(returned.wall.live().end() - 5, returned.wall.live().end()) ==
          std::vector<TileId>({first, second, third, pondReturn, reserveReturn}));
    check(!returned.players[0].hand.drawn);
    check(returned.players[0].pond.empty());
    check(returned.setAside.empty());
    check(returned.players[0].furitenTiles.empty());
    Game::validateIntegrity(returned);

    GameState reserved = base.state();
    TileId reserveFirst = reserved.players[0].hand.concealed[1];
    TileId reserveSecond = reserved.players[0].hand.concealed[4];
    setAsideTiles(reserved, {{TileZone::ConcealedHand, 1, 0},
                             {TileZone::ConcealedHand, 4, 0}}, 2, true);
    check(reserved.setAside.size() == 2);
    check(reserved.setAside[0].tile == reserveFirst);
    check(reserved.setAside[1].tile == reserveSecond);
    check(reserved.setAside[0].owner == 2 && reserved.setAside[1].owner == 2);
    Game::validateIntegrity(reserved);

    GameState swapped = base.state();
    TileId east = swapped.players[0].hand.concealed[0];
    TileId south = swapped.players[1].hand.concealed[0];
    TileId west = swapped.players[0].hand.concealed[1];
    TileId north = swapped.players[1].hand.concealed[1];
    swapped.players[0].hand.drawn = east;
    std::vector<TileSwapResult> exchanges = swapTilesBatch(
        swapped, {{{TileZone::ConcealedHand, 0, 0}, {TileZone::ConcealedHand, 0, 1}},
                  {{TileZone::ConcealedHand, 1, 0}, {TileZone::ConcealedHand, 1, 1}}});
    check(exchanges.size() == 2);
    check(swapped.players[0].hand.concealed[0] == south);
    check(swapped.players[0].hand.concealed[1] == north);
    check(swapped.players[1].hand.concealed[0] == east);
    check(swapped.players[1].hand.concealed[1] == west);
    check(swapped.players[0].hand.drawn == south);
    Game::validateIntegrity(swapped);

    GameState selectedState = base.state();
    TileId pondTile = selectedState.wall.takeLive(3);
    selectedState.players[0].pond.push_back({pondTile, false, true});
    selectedState.players[0].discardHistory.push_back({pondTile, false, true});
    selectedState.players[0].discardedTypes.push_back(tileType(pondTile));
    TileId setAsideTile = selectedState.wall.takeLive(5);
    selectedState.setAside.push_back({setAsideTile, 0, true});
    TileId batchLive = selectedState.wall.live()[1];
    rebuildFuritenTiles(selectedState);
    auto batch = std::make_shared<BatchDraw>();
    batch->sources = {{TileZone::LiveWall, 0}, {TileZone::Pond, 0, 0},
                      {TileZone::SetAside, 0, 0}};
    batch->drawnIndex = 1;
    Game sourced(std::move(selectedState), {}, std::make_shared<ReactionPolicy>(),
                 std::make_shared<HandRules>(), nullptr, {batch});
    sourced.apply({Action::Draw, 0, {}});
    check(sourced.state().phase == Phase::Choice);
    sourced.apply({Action::Choose, 0, {}, {}, "batch"});
    check(sourced.state().players[0].hand.drawn == pondTile);
    check(sourced.state().players[0].pond.empty());
    check(sourced.state().setAside.empty());
    check(std::find(sourced.state().players[0].hand.concealed.begin(),
                    sourced.state().players[0].hand.concealed.end(), batchLive) !=
          sourced.state().players[0].hand.concealed.end());
    check(std::find(sourced.state().players[0].hand.concealed.begin(),
                    sourced.state().players[0].hand.concealed.end(), setAsideTile) !=
          sourced.state().players[0].hand.concealed.end());
    check(sourced.state().players[0].furitenTiles.empty());
    check(std::any_of(sourced.state().history.begin(), sourced.state().history.end(),
                      [&](const Event& event) {
                          return event.tile == pondTile && event.drawSource &&
                                 event.drawSource->zone == TileZone::Pond;
                      }));
    Game::validateIntegrity(sourced.state());

    auto deadWall = std::make_shared<BatchDraw>();
    deadWall->sources = {{TileZone::Replacement, 0}};
    deadWall->drawnIndex = 0;
    Game replacement(304, {}, std::make_shared<ReactionPolicy>(),
                     std::make_shared<HandRules>(), nullptr, {deadWall}, GameMode::Saki);
    TileId replacementTile = replacement.state().wall.slot(WallZone::Replacement, 0);
    replacement.apply({Action::Draw, 0, {}});
    rejects([&] { replacement.apply({Action::Choose, 0, {}, {}, "batch"}); });
    check(replacement.state().phase == Phase::Choice);
    deadWall->allowDeadWall = true;
    replacement.apply({Action::Choose, 0, {}, {}, "batch"});
    check(replacement.state().players[0].hand.drawn == replacementTile);
    check(replacement.state().replacementDraw);
    check(replacement.state().wall.zoneSize(WallZone::Filler) == 1);
    Game::validateIntegrity(replacement.state());

    auto liveRun = std::make_shared<LiveRunChoice>();
    Game run(305, {}, std::make_shared<ReactionPolicy>(), std::make_shared<HandRules>(),
             nullptr, {liveRun}, GameMode::Saki);
    std::vector<TileId> runTiles = run.state().wall.inspectLiveStart(3);
    run.apply({Action::Choose, 0, {}, {}, "choose-run"});
    check(run.state().pendingDrawSource->location.zone == TileZone::LiveWall);
    check(run.state().pendingDrawSource->location.index == 0);
    run.apply({Action::Draw, 0, {}});
    check(run.state().players[0].hand.drawn == runTiles[1]);
    check(run.state().wall.live()[run.state().wall.live().size() - 2] == runTiles[0]);
    check(run.state().wall.live().back() == runTiles[2]);
    Game::validateIntegrity(run.state());

    Game ordinary(306);
    GameState ordinaryState = ordinary.state();
    rejects([&] {
        returnTilesToLiveEnd(ordinaryState, {{TileZone::ConcealedHand, 0, 0}});
    });
    rejects([&] {
        swapTilesBatch(ordinaryState,
                       {{{TileZone::ConcealedHand, 0, 0},
                         {TileZone::ConcealedHand, 0, 1}}});
    });
    rejects([&] {
        drawTilesFromSources(ordinaryState, 0, {{TileZone::LiveWall, 0}}, 0);
    });
}

int main() {
    try {
        testBatchWallMovement();
        std::vector<TileId> ids(136);
        std::iota(ids.begin(), ids.end(), 0);
        Wall wall(ids);
        check(wall.live().front() == 0);
        check(wall.slot(WallZone::Replacement, 0) == 122);
        check(wall.indicator(0) == 126);
        check(wall.uraIndicator(0) == 127);
        wall.appendLiveEndToDeadEnd();
        check(wall.slot(WallZone::Filler, 0) == 121);
        check(wall.dead().back() == 121);
        check(wall.drawReplacement() == 122);
        check(wall.slot(WallZone::Replacement, 0) == 123);
        check(wall.indicator(0) == 126);
        check(wall.slot(WallZone::Filler, 1) == 120);
        check(wall.dead().back() == 120);
        wall.moveDeadEndToLiveEnd();
        check(wall.live().back() == 120);
        wall.reorderLiveStart({2, 0, 1});
        check(wall.inspectLiveStart(3) == std::vector<TileId>({2, 0, 1}));
        rejects([&] { wall.reorderLiveStart({0, 0}); });
        check(wall.inspectLiveStart(3) == std::vector<TileId>({2, 0, 1}));
        wall.moveLiveEndToLiveStart();
        check(wall.live().front() == 120);
        check(wall.allTiles().size() == 135);

        auto policy = std::make_shared<AlternativeDraw>(false);
        Game game(42, {}, std::make_shared<ReactionPolicy>(),
                  std::make_shared<HandRules>(), nullptr, {policy}, GameMode::Saki);
        TileId nextTile = game.state().wall.live().front();
        check(game.state().phase == Phase::Choice);
        GameState badChoice = game.state();
        rejects([&] { selectDrawSource(badChoice, 1,
                                       {TileZone::LiveWall, 0}); });
        game.apply({Action::Choose, 0, {}, {}, "reserve"});
        check(game.state().setAside.size() == 1);
        check(viewFor(game.state(), 0).setAside[0].tile.face->type == tileType(nextTile));
        check(!viewFor(game.state(), 1).setAside[0].tile.face);
        check(game.state().phase == Phase::Draw);
        game.apply({Action::Draw, 0, {}});
        check(game.state().players[0].hand.drawn == nextTile);
        check(game.state().history.back().drawSource->zone == TileZone::SetAside);
        check(!game.state().history.back().countsAsRinshan);
        check(game.state().setAside.empty());
        check(!game.state().replacementDraw);
        Game::validateIntegrity(game.state());
        game.apply({Action::Discard, 0, nextTile});
        for (int player = 1; player < 4; ++player) {
            game.apply({Action::Pass, player, {}});
        }
        check(game.state().phase == Phase::Draw);
        game.apply({Action::Draw, 1, {}});
        check(game.state().phase == Phase::Discard);

        Game pondBase(20, GameMode::Saki);
        GameState pondState = pondBase.state();
        TileId pondTile = pondState.wall.takeLive(0);
        pondState.players[0].pond.push_back({pondTile, false, true});
        pondState.players[0].discardHistory.push_back({pondTile, false, true});
        rebuildFuritenTiles(pondState);
        Game pondGame(std::move(pondState), {}, std::make_shared<ReactionPolicy>(),
                      std::make_shared<HandRules>(), nullptr,
                      {std::make_shared<PondDraw>()});
        check(pondGame.state().players[0].furitenTiles.size() == 1);
        pondGame.apply({Action::Choose, 0, {}, {}, "pond"});
        pondGame.apply({Action::Draw, 0, {}});
        check(pondGame.state().players[0].hand.drawn == pondTile);
        check(pondGame.state().history.back().drawSource->zone == TileZone::Pond);
        check(pondGame.state().players[0].pond.empty());
        check(pondGame.state().players[0].furitenTiles.empty());
        Game::validateIntegrity(pondGame.state());

        Game base(19);
        GameState state = base.state();
        state.mode = GameMode::Saki;
        TileId selected = state.wall.live().front();
        state.phase = Phase::Draw;
        state.pendingReplacement = true;
        Game replacement(std::move(state), {}, std::make_shared<ReactionPolicy>(),
                         std::make_shared<HandRules>(), nullptr,
                         {std::make_shared<AlternativeDraw>(true)});
        check(replacement.state().choice->point == TimingPoint::BeforeReplacementDraw);
        size_t oldLive = replacement.state().wall.live().size();
        size_t oldReplacement = replacement.state().wall.zoneSize(WallZone::Replacement);
        replacement.apply({Action::Choose, 0, {}, {}, "reserve"});
        replacement.apply({Action::Draw, 0, {}});
        check(replacement.state().players[0].hand.drawn == selected);
        check(replacement.state().history.back().drawSource->zone == TileZone::SetAside);
        check(replacement.state().history.back().countsAsRinshan);
        check(replacement.state().replacementDraw);
        check(replacement.state().wall.live().size() == oldLive - 2);
        check(replacement.state().wall.zoneSize(WallZone::Replacement) == oldReplacement);
        check(replacement.state().wall.zoneSize(WallZone::Filler) == 1);
        Game::validateIntegrity(replacement.state());

        std::cout << "Wall movement tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
