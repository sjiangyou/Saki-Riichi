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
            throw std::runtime_error("Matano/Yuu card test failed at line " +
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

    TileId addPond(GameState& state, int owner, int type) {
        const std::vector<TileId>& live = state.wall.live();
        auto found = std::find_if(live.begin(), live.end(),
                                  [&](TileId tile) { return tileType(tile) == type; });
        check(found != live.end());
        TileId tile = state.wall.takeLive(static_cast<size_t>(found - live.begin()));
        state.players[owner].pond.push_back({tile, false, true});
        state.players[owner].discardHistory.push_back({tile, false, true});
        state.players[owner].discardedTypes.push_back(type);
        rebuildFuritenTiles(state);
        return tile;
    }

    Command find(const std::vector<Command>& commands, Action action) {
        auto found = std::find_if(commands.begin(), commands.end(),
                                  [&](const Command& command) {
                                      return command.action == action;
                                  });
        check(found != commands.end());
        return *found;
    }

    void yuuOlderPon(bool faceDown) {
        std::array<int, 13> yuu = {33, 33, 0, 1, 2, 3, 4, 5, 9, 10, 11, 18, 19};
        GameState state = dealt({range(13), yuu, range(0), range(13)}, 6);
        TileId older = addPond(state, 0, 33);
        state.activeCards[1] = matsumiYuuCard;
        state.activeCards[2] = mayaYukikoCard;
        if (faceDown) {
            state.activeCards[0] = sawamuraTomokiCard;
        }
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId latest = *game.state().players[0].hand.drawn;
        game.apply({faceDown ? Action::DiscardFaceDown : Action::Discard,
                    0, latest});
        Command pon = find(game.legalReactions(1), Action::PastPon);
        check(pon.tile == older);
        game.apply(pon);
        if (!faceDown) {
            game.apply(find(game.legalReactions(2), Action::Chii));
        } else {
            game.apply({Action::Pass, 2, {}});
        }
        game.apply({Action::Pass, 3, {}});
        check(game.state().players[0].pond.back().tile == latest);
        check(game.state().players[0].pond.size() == 1);
        check(game.state().players[1].hand.melds.back().calledTile == older);
    }

    void yuuOutranksRon(bool riichi) {
        std::array<int, 13> yuu = {33, 33, 0, 1, 2, 3, 4, 5, 9, 10, 11, 18, 19};
        std::array<int, 13> ron =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 6};
        GameState state = dealt({range(13), yuu, ron, range(13)}, 6);
        addPond(state, 0, 33);
        state.activeCards[1] = matsumiYuuCard;
        state.players[2].riichi = riichi;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId latest = *game.state().players[0].hand.drawn;
        game.apply({Action::Discard, 0, latest});
        game.apply(find(game.legalReactions(1), Action::PastPon));
        game.apply(find(game.legalReactions(2), Action::Win));
        game.apply({Action::Pass, 3, {}});
        check(riichi ? game.state().players[2].riichiFuriten
                     : game.state().players[2].temporaryFuriten);
        check(game.state().phase != Phase::Ended);
    }

    void matanoChoiceAndDraw() {
        std::array<int, 13> matano = {6, 6, 0, 1, 2, 3, 4, 5, 9, 10, 11, 18, 19};
        GameState state = dealt({range(13), matano, range(0), range(13)}, 6);
        TileId selected = addPond(state, 2, 30);
        state.activeCards[1] = matanoSeikoCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId offered = *game.state().players[0].hand.drawn;
        game.apply({Action::Discard, 0, offered});
        game.apply(find(game.legalReactions(1), Action::Pon));
        game.apply({Action::Pass, 2, {}});
        game.apply({Action::Pass, 3, {}});
        check(game.state().phase == Phase::Choice);
        const ChoiceWindow& choice = *game.state().choice;
        check(choice.player == 1);
        std::string option = "matano:2:0";
        check(std::find(choice.options.begin(), choice.options.end(), option) !=
              choice.options.end());
        game.apply({Action::Choose, 1, {}, {}, option});
        check(game.state().matanoDrawQueue[1] == std::vector<TileId>{selected});
        check(game.state().setAside.back().tile == selected);

        GameState queued = game.state();
        queued.phase = Phase::Draw;
        queued.currentPlayer = 1;
        queued.choice.reset();
        queued.offTurnEvent.reset();
        queued.pendingOffTurnEvents.clear();
        Game next(queued);
        next.apply({Action::Draw, 1, {}});
        check(next.state().players[1].hand.drawn == selected);
        check(next.state().matanoDrawQueue[1].empty());
        check(next.state().history.back().drawSource->zone == TileZone::SetAside);

        queued.pendingReplacement = true;
        size_t replacements = queued.wall.zoneSize(WallZone::Replacement);
        Game replacement(queued);
        replacement.apply({Action::Draw, 1, {}});
        check(replacement.state().players[1].hand.drawn == selected);
        check(replacement.state().replacementDraw);
        check(replacement.state().wall.zoneSize(WallZone::Replacement) ==
              replacements - 1);
    }

    Hand handFromTypes(const std::vector<int>& types) {
        Hand hand;
        std::array<int, 34> copies{};
        for (int type : types) {
            hand.concealed.push_back(static_cast<TileId>(4 * type + copies[type]++));
        }
        return hand;
    }

    bool hasYaku(const ScoreResult& score, const std::string& name) {
        return std::any_of(score.yaku.begin(), score.yaku.end(),
                           [&](const Yaku& yaku) { return yaku.name == name; });
    }

    void scoring() {
        ScoringPolicy policy;
        WinContext context;
        context.winner = 0;
        context.source = 1;
        context.dealer = 0;
        context.seatWind = 27;
        context.roundWind = 27;
        GameState matano{1};
        matano.mode = GameMode::Saki;
        matano.activeCards[0] = matanoSeikoCard;
        matano.players[0].hand = handFromTypes(
            {1, 1, 1, 12, 12, 12, 23, 23, 23, 0, 1, 2, 13, 13});
        context.winningTile = matano.players[0].hand.concealed.back();
        ScoreResult closed = policy.score(matano, context);
        check(hasYaku(closed, "sankoutsu"));
        check(!hasYaku(closed, "sanankou"));
        check(closed.abilityHan == 0);

        Hand& hand = matano.players[0].hand;
        std::vector<TileId> triplet(hand.concealed.begin(), hand.concealed.begin() + 3);
        hand.concealed.erase(hand.concealed.begin(), hand.concealed.begin() + 3);
        hand.melds.push_back({MeldKind::Triplet, triplet, false, 1, triplet.front()});
        triplet.assign(hand.concealed.begin(), hand.concealed.begin() + 3);
        hand.concealed.erase(hand.concealed.begin(), hand.concealed.begin() + 3);
        hand.melds.push_back({MeldKind::Triplet, triplet, false, 1, triplet.front()});
        ScoreResult open = policy.score(matano, context);
        check(hasYaku(open, "sankoutsu"));
        check(open.abilityHan == 1);
        triplet.assign(hand.concealed.begin(), hand.concealed.begin() + 3);
        hand.concealed.erase(hand.concealed.begin(), hand.concealed.begin() + 3);
        triplet.push_back(static_cast<TileId>(4 * 23 + 3));
        hand.melds.push_back({MeldKind::Quad, triplet, false, 1, triplet.front()});
        ScoreResult withKan = policy.score(matano, context);
        check(hasYaku(withKan, "sankoutsu"));
        check(withKan.abilityHan == 2);

        GameState yuu{1};
        yuu.mode = GameMode::Saki;
        yuu.activeCards[0] = matsumiYuuCard;
        yuu.players[0].hand = handFromTypes(
            {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 13});
        yuu.players[0].hand.drawn = yuu.players[0].hand.concealed.back();
        context.tsumo = true;
        context.source = 0;
        context.winningTile = yuu.players[0].hand.drawn;
        ScoreResult red = policy.score(yuu, context);
        check(red.eligible);
        check(red.abilityHan == 3);

        yuu.players[0].hand = handFromTypes(
            {0, 1, 2, 3, 4, 5, 15, 16, 17, 18, 19, 20, 13, 13});
        Hand& noYaku = yuu.players[0].hand;
        for (int group = 0; group < 3; ++group) {
            std::vector<TileId> sequence(noYaku.concealed.begin(),
                                         noYaku.concealed.begin() + 3);
            noYaku.concealed.erase(noYaku.concealed.begin(),
                                   noYaku.concealed.begin() + 3);
            noYaku.melds.push_back({MeldKind::Sequence, sequence, false,
                                    1, sequence.front()});
        }
        noYaku.drawn = noYaku.concealed.back();
        context.winningTile = noYaku.drawn;
        ScoreResult ineligible = policy.score(yuu, context);
        check(!ineligible.eligible);
    }
}

int main() {
    try {
        yuuOlderPon(false);
        yuuOlderPon(true);
        yuuOutranksRon(false);
        yuuOutranksRon(true);
        matanoChoiceAndDraw();
        scoring();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
