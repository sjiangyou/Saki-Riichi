#include "Match.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <source_location>
#include <stdexcept>

using namespace riichi;

namespace {
    void check(bool condition, std::source_location location =
                   std::source_location::current()) {
        if (!condition) {
            throw std::runtime_error("Yuuki/Toki test failed at line " +
                                     std::to_string(location.line()));
        }
    }

    template <class Function> void rejects(Function action) {
        bool rejected = false;
        try {
            action();
        } catch (const std::exception&) {
            rejected = true;
        }
        check(rejected);
    }

    Game withCard(CardId card, int player = 0, std::uint32_t seed = 100) {
        Game initial(seed, GameMode::Saki);
        GameState state = initial.state();
        state.activeCards[player] = card;
        return Game(state);
    }

    void tokiOutOfTurnAndPrivacy() {
        Game game = withCard(onjoujiTokiCard, 1);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        check(game.state().phase == Phase::Reaction);
        std::vector<TileId> run = game.state().wall.inspectLiveStart(6);
        game.apply({Action::TokiPeek, 1, {}});
        check(game.state().phase == Phase::Reaction);
        check(game.state().tokiPendingPlayer == 1);
        GameView owner = viewFor(game.state(), 1);
        GameView other = viewFor(game.state(), 2);
        int ownerKnown = 0;
        int otherKnown = 0;
        for (const WallPeek& peek : owner.knownWallTiles) {
            ownerKnown += peek.zone == WallZone::Live && peek.index < 6;
        }
        for (const WallPeek& peek : other.knownWallTiles) {
            otherKnown += peek.zone == WallZone::Live && peek.index < 6;
        }
        check(ownerKnown == 6 && otherKnown == 0);
        rejects([&] { game.apply({Action::Pass, 2, {}}); });
        rejects([&] { game.apply({Action::TokiArrange, 1, {}, {}, "001234"}); });
        game.apply({Action::TokiArrange, 1, {}, {}, "512340"});
        check(game.state().phase == Phase::Reaction);
        check(!game.state().tokiPendingPlayer);
        check(game.state().tokiLuckyTile[1] == run[5]);
        check(game.state().wall.live()[0] == run[1]);
        check(game.state().wall.live()[4] == run[0]);
        check(game.state().setAside.back().tile == run[5]);
        rejects([&] { game.apply({Action::TokiPeek, 1, {}}); });
        for (int player = 1; player < 4; ++player) {
            game.apply({Action::Pass, player, {}});
        }
        check(game.state().phase == Phase::Draw);
    }

    void tokiSwapPreventionAndDraw() {
        Game initial(101, GameMode::Saki);
        GameState state = initial.state();
        state.activeCards[0] = onjoujiTokiCard;
        state.activeCards[1] = motouchiNarukaCard;
        Game game(state);
        game.apply({Action::TokiPeek, 0, {}});
        game.apply({Action::TokiArrange, 0, {}, {}, "012345"});
        TileId originalLucky = *game.state().tokiLuckyTile[0];
        TileId offered = game.state().players[0].hand.concealed.front();
        game.apply({Action::TokiSwap, 0, offered});
        check(game.state().phase == Phase::Prevention);
        game.apply({Action::Prevent, 1, {}});
        check(game.state().phase == Phase::Draw);
        check(game.state().tokiLuckyTile[0] == originalLucky);
        check(game.state().cardBetPot == 1000);
        game.apply({Action::TokiSwap, 0, offered});
        game.apply({Action::Pass, 1, {}});
        check(game.state().phase == Phase::Draw);
        check(game.state().tokiLuckyTile[0] == offered);
        check(std::find(game.state().players[0].hand.concealed.begin(),
                        game.state().players[0].hand.concealed.end(), originalLucky) !=
              game.state().players[0].hand.concealed.end());
        rejects([&] { game.apply({Action::TokiSwap, 0, originalLucky}); });
        game.apply({Action::TokiDraw, 0, {}});
        check(game.state().phase == Phase::Discard);
        check(game.state().players[0].hand.drawn == offered);
        check(!game.state().tokiLuckyTile[0]);
        rejects([&] { game.apply({Action::TokiDraw, 0, {}}); });
    }

    void tokiReplacementDraw() {
        Game initial = withCard(onjoujiTokiCard, 0, 102);
        initial.apply({Action::TokiPeek, 0, {}});
        initial.apply({Action::TokiArrange, 0, {}, {}, "012345"});
        TileId lucky = *initial.state().tokiLuckyTile[0];
        GameState state = initial.state();
        state.pendingReplacement = true;
        Game game(state);
        size_t replacements = game.state().wall.zoneSize(WallZone::Replacement);
        game.apply({Action::TokiDraw, 0, {}});
        check(game.state().players[0].hand.drawn == lucky);
        check(game.state().replacementDraw);
        check(game.state().wall.zoneSize(WallZone::Replacement) == replacements - 1);
    }

    void yuukiEastExchange() {
        Game game = withCard(kataokaYuukiCard, 0, 103);
        game.apply({Action::Draw, 0, {}});
        std::vector<TileId> wallStart = game.state().wall.inspectLiveStart(4);
        std::vector<TileId> chosen(game.state().players[0].hand.concealed.begin(),
                                   game.state().players[0].hand.concealed.begin() + 4);
        size_t oldWallSize = game.state().wall.live().size();
        game.apply({Action::YuukiExchange, 0, {}, chosen});
        check(game.state().yuukiExchanged[0]);
        check(game.state().players[0].hand.concealed.size() == 14);
        check(game.state().players[0].hand.drawn == wallStart.back());
        check(game.state().wall.live().size() == oldWallSize);
        check(std::equal(chosen.begin(), chosen.end(),
                         game.state().wall.live().end() - 4));
        for (TileId tile : wallStart) {
            check(std::find(game.state().players[0].hand.concealed.begin(),
                            game.state().players[0].hand.concealed.end(), tile) !=
                  game.state().players[0].hand.concealed.end());
        }
        rejects([&] { game.apply({Action::YuukiExchange, 0, {}, chosen}); });
        GameState south = withCard(kataokaYuukiCard, 0, 104).state();
        south.roundWind = 28;
        Game inSouth(south);
        inSouth.apply({Action::Draw, 0, {}});
        chosen.assign(inSouth.state().players[0].hand.concealed.begin(),
                      inSouth.state().players[0].hand.concealed.begin() + 4);
        rejects([&] { inSouth.apply({Action::YuukiExchange, 0, {}, chosen}); });
    }

    void yuukiSouthCardSelection() {
        MatchRules rules;
        rules.mode = GameMode::Saki;
        bool tested = false;
        for (std::uint32_t seed = 0; seed < 200 && !tested; ++seed) {
            Game initial(seed, GameMode::Saki);
            GameState state = initial.state();
            state.roundWind = 28;
            Match match(Game(state), seed, rules);
            for (int player = 0; player < 4 && !tested; ++player) {
                MatchView view = match.viewFor(player);
                if (!view.canMulliganYuuki) {
                    continue;
                }
                size_t deckBefore = match.cardDeckSize();
                match.mulliganYuuki(player);
                MatchView after = match.viewFor(player);
                check(after.yourCards.size() == 6 && !after.canMulliganYuuki);
                check(std::find(after.yourCards.begin(), after.yourCards.end(),
                                kataokaYuukiCard) == after.yourCards.end());
                check(match.cardDeckSize() + 1 == deckBefore);
                check(match.cardDiscardSize() == 1);
                match.chooseCard(player, after.yourCards.back());
                tested = true;
            }
        }
        check(tested);
    }
}

int main() {
    try {
        tokiOutOfTurnAndPrivacy();
        tokiSwapPreventionAndDraw();
        tokiReplacementDraw();
        yuukiEastExchange();
        yuukiSouthCardSelection();
        std::cout << "Yuuki and Toki tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
