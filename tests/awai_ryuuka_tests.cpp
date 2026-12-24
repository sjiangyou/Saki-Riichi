#include "Game.h"
#include "Match.h"
#include "View.h"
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
            throw std::runtime_error("Awai/Ryuuka test failed at line " +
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

    Game withCard(CardId card, std::uint32_t seed = 17) {
        Game initial(seed, GameMode::Saki);
        GameState state = initial.state();
        state.activeCards[0] = card;
        return Game(state);
    }

    void awaiRevealAndSwap() {
        Game initial(19, GameMode::Saki);
        GameState state = initial.state();
        state.activeCards[0] = oohoshiAwaiCard;
        state.players[0].ippatsu = true;
        Game game(state);
        check(game.state().choice->options ==
              std::vector<std::string>{"awai:reveal"});
        rejects([&] { game.apply({Action::Pass, 0, {}}); });
        std::vector<TileId> offered = game.state().wall.inspectLiveStart(3);
        TileId hiddenIndicator = game.state().wall.indicator(4);
        game.apply({Action::Choose, 0, {}, {}, "awai:reveal"});
        check(game.state().awaiRevealed[0] == offered);
        for (int viewer = 0; viewer < 4; ++viewer) {
            GameView view = viewFor(game.state(), viewer);
            for (TileId tile : offered) {
                bool shown = std::any_of(view.setAside.begin(), view.setAside.end(),
                    [&](const SetAsideView& item) {
                        return item.tile.face &&
                               item.tile.face->type == tileType(tile);
                    });
                check(shown);
            }
        }
        game.apply({Action::Choose, 0, {}, {},
                    "awai:swap:" + std::to_string(offered[0]) + ":4"});
        check(game.state().wall.indicator(4) == offered[0]);
        check(game.state().awaiRevealed[0][0] == hiddenIndicator);
        check(game.state().visibility.tileRevealTo[hiddenIndicator] == 0x0f);
        check(game.state().visibility.tileRevealTo[offered[0]] == 0x0f);
        for (int viewer = 0; viewer < 4; ++viewer) {
            GameView view = viewFor(game.state(), viewer);
            check(std::any_of(view.knownWallTiles.begin(),
                              view.knownWallTiles.end(),
                              [&](const WallPeek& peek) {
                                  return peek.zone == WallZone::Indicator &&
                                         peek.index == 4 &&
                                         peek.tile.type == tileType(offered[0]);
                              }));
        }
        check(std::none_of(game.state().choice->options.begin(),
                           game.state().choice->options.end(),
                           [&](const std::string& option) {
                               return option == "awai:swap:" +
                                   std::to_string(hiddenIndicator) + ":0";
                           }));
        game.apply({Action::Choose, 0, {}, {},
                    "awai:take:" + std::to_string(hiddenIndicator)});
        check(game.state().phase == Phase::Draw);
        game.apply({Action::Draw, 0, {}});
        check(game.state().players[0].hand.drawn == hiddenIndicator);
        check(!game.state().replacementDraw);
        Game::validateIntegrity(game.state());
    }

    void awaiShortLiveWall(size_t available) {
        Game initial(29, GameMode::Saki);
        GameState state = initial.state();
        state.activeCards[0] = oohoshiAwaiCard;
        state.pendingReplacement = true;
        size_t count = state.wall.live().size() - available;
        std::vector<TileId> moved = state.wall.takeLiveStart(count);
        for (TileId tile : moved) {
            state.setAside.push_back({tile, 1, false});
        }
        Game game(state);
        game.apply({Action::Choose, 0, {}, {}, "awai:reveal"});
        check(game.state().awaiRevealed[0].size() == available);
        TileId selected = game.state().awaiRevealed[0].front();
        game.apply({Action::Choose, 0, {}, {},
                    "awai:take:" + std::to_string(selected)});
        size_t replacements = game.state().wall.zoneSize(WallZone::Replacement);
        game.apply({Action::Draw, 0, {}});
        check(game.state().players[0].hand.drawn == selected);
        check(game.state().replacementDraw);
        check(game.state().wall.zoneSize(WallZone::Replacement) == replacements - 1);
        if (available == 1) {
            check(game.state().wall.empty());
        }
        Game::validateIntegrity(game.state());
    }

    GameState awaiKanState() {
        std::array<std::array<int, 13>, 4> hands{};
        for (int index = 0; index < 13; ++index) {
            hands[0][index] = index;
            hands[2][index] = index + 13;
            hands[3][index] = index + 21;
            hands[1][index] = index < 3 ? 0 : index + 10;
        }
        std::array<int, 34> copies{};
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                int type = hands[player][index];
                check(copies[type] < 4);
                order.push_back(static_cast<TileId>(type * 4 + copies[type]++));
            }
        }
        order.push_back(static_cast<TileId>(33 * 4 + copies[33]++));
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
        state.activeCards[1] = oohoshiAwaiCard;
        return state;
    }

    void awaiConcealedDaiminkan() {
        Game game(awaiKanState());
        game.apply({Action::Draw, 0, {}});
        TileId offered = *std::find_if(
            game.state().players[0].hand.concealed.begin(),
            game.state().players[0].hand.concealed.end(),
            [](TileId tile) { return tileType(tile) == 0; });
        game.apply({Action::Discard, 0, offered});
        std::vector<Command> reactions = game.legalReactions(1);
        std::vector<Command>::const_iterator kan = std::find_if(
            reactions.begin(), reactions.end(), [](const Command& response) {
                return response.action == Action::Daiminkan;
            });
        check(kan != reactions.end());
        game.apply(*kan);
        game.apply({Action::Pass, 2, {}});
        game.apply({Action::Pass, 3, {}});
        const GameState& result = game.state();
        check(result.players[1].hand.melds.size() == 1);
        const Meld& meld = result.players[1].hand.melds.front();
        check(meld.kind == MeldKind::Quad && meld.concealed);
        check(meld.furitenExempt);
        check(meld.calledTile == offered && meld.sourcePlayer == 0);
        check(result.players[0].discardHistory.back().claimed);
        check(result.players[0].discardHistory.back().nagashiExempt);
        check(std::find(result.players[0].furitenTiles.begin(),
                        result.players[0].furitenTiles.end(), offered) ==
              result.players[0].furitenTiles.end());
        check(!viewFor(result, 2).seats[1].melds.front().sourcePlayer);
        check(result.activeIndicators == 2);
    }

    void awaiRiichiDaiminkan() {
        std::array<int, 13> awaiTypes =
            {0, 0, 0, 9, 10, 11, 18, 19, 20, 3, 4, 5, 31};
        std::array<int, 34> copies{};
        std::array<TileId, 13> awaiTiles{};
        std::array<bool, ordinaryTileCount> used{};
        for (size_t index = 0; index < awaiTypes.size(); ++index) {
            int type = awaiTypes[index];
            awaiTiles[index] = static_cast<TileId>(4 * type + copies[type]++);
            used[awaiTiles[index]] = true;
        }
        std::vector<TileId> remaining;
        for (TileId tile = 0; tile < ordinaryTileCount; ++tile) {
            if (!used[tile]) {
                remaining.push_back(tile);
            }
        }
        std::vector<TileId> order;
        order.reserve(ordinaryTileCount);
        size_t next = 1;
        for (int index = 0; index < 13; ++index) {
            order.push_back(index == 0 ? remaining[0] : remaining[next++]);
            order.push_back(awaiTiles[index]);
            order.push_back(remaining[next++]);
            order.push_back(remaining[next++]);
        }
        order.insert(order.end(), remaining.begin() + next, remaining.end());
        GameState state{Wall(order)};
        state.mode = GameMode::Saki;
        for (int index = 0; index < 13; ++index) {
            for (Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        state.activeCards[1] = oohoshiAwaiCard;
        state.players[1].riichi = true;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, remaining[0]});
        std::vector<Command> reactions = game.legalReactions(1);
        check(std::any_of(reactions.begin(), reactions.end(),
                          [](const Command& response) {
                              return response.action == Action::Daiminkan;
                          }));
        state.activeCards[1].reset();
        Game ordinary(state);
        ordinary.apply({Action::Draw, 0, {}});
        ordinary.apply({Action::Discard, 0, remaining[0]});
        reactions = ordinary.legalReactions(1);
        check(std::none_of(reactions.begin(), reactions.end(),
                           [](const Command& response) {
                               return response.action == Action::Daiminkan;
                           }));
    }

    void awaiShouminkanCloses() {
        GameState state = awaiKanState();
        std::vector<TileId>& sourceHand = state.players[0].hand.concealed;
        std::vector<TileId>::iterator offered = std::find_if(
            sourceHand.begin(), sourceHand.end(),
            [](TileId tile) { return tileType(tile) == 0; });
        check(offered != sourceHand.end());
        TileId called = *offered;
        sourceHand.erase(offered);
        sourceHand.push_back(state.wall.draw());
        state.players[0].discardHistory.push_back({called, false, true, true});
        state.players[0].discardedTypes.push_back(0);
        std::vector<TileId>& awaiHand = state.players[1].hand.concealed;
        std::vector<TileId> consumed;
        for (std::vector<TileId>::iterator tile = awaiHand.begin();
             tile != awaiHand.end() && consumed.size() < 2;) {
            if (tileType(*tile) == 0) {
                consumed.push_back(*tile);
                tile = awaiHand.erase(tile);
            } else {
                ++tile;
            }
        }
        check(consumed.size() == 2);
        consumed.push_back(called);
        state.players[1].hand.melds.push_back(
            {MeldKind::Triplet, consumed, false, 0, called});
        TileId added = *std::find_if(awaiHand.begin(), awaiHand.end(),
                                    [](TileId tile) { return tileType(tile) == 0; });
        state.players[1].hand.drawn = added;
        state.currentPlayer = 1;
        state.phase = Phase::Discard;
        state.openingInterrupted = true;
        Game game(state);
        std::vector<Command> kans = game.legalKans(1);
        std::vector<Command>::const_iterator declaration = std::find_if(
            kans.begin(), kans.end(), [](const Command& command) {
                return command.action == Action::Shouminkan;
            });
        check(declaration != kans.end());
        game.apply(*declaration);
        check(game.state().reaction->kind == ReactionKind::Shouminkan);
        for (int player : {0, 2, 3}) {
            game.apply({Action::Pass, player, {}});
        }
        const Meld& meld = game.state().players[1].hand.melds.front();
        check(meld.kind == MeldKind::Quad && meld.concealed);
        check(!meld.furitenExempt);
        check(game.state().activeIndicators == 2);
    }

    void ryuukaReserveAndDraw() {
        Game game = withCard(shimizudaniRyuukaCard);
        game.apply({Action::Draw, 0, {}});
        check(game.state().choice->options ==
              std::vector<std::string>{"ryuuka:declare"});
        rejects([&] { game.apply({Action::Pass, 0, {}}); });
        game.apply({Action::Choose, 0, {}, {},
                    "ryuuka:declare:riichi;pinfu"});
        check(game.state().ryuukaReserve[0].size() == 10);
        check(game.state().ryuukaDeclaredYaku[0] ==
              std::vector<std::string>({"riichi", "pinfu"}));
        for (int viewer = 0; viewer < 4; ++viewer) {
            GameView view = viewFor(game.state(), viewer);
            check(view.seats[0].ryuukaDeclaredYaku ==
                  game.state().ryuukaDeclaredYaku[0]);
            check(view.setAside.size() == 10);
            check(std::all_of(view.setAside.begin(), view.setAside.end(),
                              [](const SetAsideView& tile) {
                                  return tile.tile.face.has_value();
                              }));
        }
        game.apply({Action::Discard, 0,
                    game.state().players[0].hand.concealed.front()});
        GameState ready = game.state();
        ready.reaction.reset();
        ready.phase = Phase::Draw;
        ready.currentPlayer = 0;
        ready.players[0].hand.drawn.reset();
        Game draw(ready);
        TileId selected = draw.state().ryuukaReserve[0].back();
        draw.apply({Action::Choose, 0, {}, {},
                    "ryuuka:draw:" + std::to_string(selected)});
        draw.apply({Action::Draw, 0, {}});
        check(draw.state().players[0].hand.drawn == selected);
        check(draw.state().ryuukaReserve[0].size() == 9);
        check(draw.state().history.back().drawSource->zone == TileZone::SetAside);
        for (int viewer = 1; viewer < 4; ++viewer) {
            GameView view = viewFor(draw.state(), viewer);
            check(std::any_of(view.seats[0].hand.begin(), view.seats[0].hand.end(),
                              [&](const TileView& tile) {
                                  return tile.face &&
                                         tile.face->type == tileType(selected);
                              }));
        }

        ready.pendingReplacement = true;
        Game replacement(ready);
        selected = replacement.state().ryuukaReserve[0].front();
        replacement.apply({Action::Choose, 0, {}, {},
                           "ryuuka:draw:" + std::to_string(selected)});
        replacement.apply({Action::Draw, 0, {}});
        check(replacement.state().players[0].hand.drawn == selected);
        check(replacement.state().replacementDraw);
        Game::validateIntegrity(replacement.state());
    }

    Hand scoringHand() {
        Hand hand;
        std::array<int, 34> copies{};
        for (int type : {0, 1, 2, 9, 10, 11, 18, 19, 20, 3, 4, 5, 6, 6}) {
            hand.concealed.push_back(static_cast<TileId>(4 * type + copies[type]++));
        }
        return hand;
    }

    void ryuukaScoring() {
        Hand hand = scoringHand();
        WinContext context;
        context.winner = 0;
        context.source = 0;
        context.tsumo = true;
        context.winningTile = hand.concealed.back();
        context.riichi = true;
        context.ryuukaActive = true;
        context.ryuukaDeclaredYaku = {"riichi"};
        context.doraIndicators = {1};
        ScoringPolicy scorer;
        ScoreResult score = scorer.score(hand, context);
        check(score.eligible);
        check(score.abilityHan == 1);
        check(score.doraHan > 0);
        check(std::any_of(score.yaku.begin(), score.yaku.end(),
                          [](const Yaku& yaku) {
                              return yaku.name == "menzen tsumo";
                          }));
        check(std::none_of(score.yaku.begin(), score.yaku.end(),
                           [](const Yaku& yaku) {
                               return yaku.name == "sanshoku doujun";
                           }));
        context.ryuukaDeclaredYaku = {"riichi", "pinfu"};
        check(!scorer.score(hand, context).eligible);
        context.ryuukaDeclaredYaku = {"menzen tsumo"};
        context.tsumo = false;
        context.source = 1;
        check(!scorer.score(hand, context).eligible);
    }

    void ryuukaWinRequiresEmptyReserve() {
        std::vector<TileId> handTiles = scoringHand().concealed;
        TileId winning = handTiles.back();
        handTiles.pop_back();
        std::array<bool, ordinaryTileCount> selected{};
        for (TileId tile : handTiles) {
            selected[tile] = true;
        }
        check(!selected[winning]);
        selected[winning] = true;
        std::vector<TileId> remaining;
        for (TileId tile = 0; tile < ordinaryTileCount; ++tile) {
            if (!selected[tile]) {
                remaining.push_back(tile);
            }
        }
        std::vector<TileId> order;
        size_t next = 0;
        for (size_t index = 0; index < 13; ++index) {
            order.push_back(handTiles[index]);
            for (int opponent = 1; opponent < 4; ++opponent) {
                order.push_back(remaining[next++]);
            }
        }
        order.push_back(winning);
        order.insert(order.end(), remaining.begin() + next, remaining.end());
        GameState state{Wall(order)};
        state.mode = GameMode::Saki;
        for (int index = 0; index < 13; ++index) {
            for (Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        TileId drawn = state.wall.draw();
        check(drawn == winning);
        state.players[0].hand.concealed.push_back(drawn);
        state.players[0].hand.drawn = drawn;
        state.phase = Phase::Discard;
        state.openingInterrupted = true;
        state.activeCards[0] = shimizudaniRyuukaCard;
        state.ryuukaPrepared[0] = true;
        state.ryuukaDeclaredYaku[0] = {"menzen tsumo"};
        TileId reserved = state.wall.takeLiveStart(1).front();
        state.setAside.push_back({reserved, 0, true});
        state.ryuukaReserve[0].push_back(reserved);
        Game blocked(state);
        check(!blocked.canTsumo(0));
        state.setAside.clear();
        state.ryuukaReserve[0].clear();
        state.wall.appendLiveEnd({reserved});
        Game allowed(state);
        check(allowed.canTsumo(0));
    }

    void retiredNanami() {
        Game initial(17, GameMode::Saki);
        GameState state = initial.state();
        state.activeCards[0] = fujishiroNanamiCard;
        rejects([&] { Game game(state); });
        MatchRules rules;
        rules.mode = GameMode::Saki;
        for (int seed = 0; seed < 50; ++seed) {
            Match match(seed, rules);
            for (int player = 0; player < 4; ++player) {
                const std::vector<CardId>& cards = match.viewFor(player).yourCards;
                check(std::find(cards.begin(), cards.end(), fujishiroNanamiCard) ==
                      cards.end());
            }
        }
    }
}

int main() {
    try {
        awaiRevealAndSwap();
        awaiShortLiveWall(1);
        awaiShortLiveWall(2);
        awaiConcealedDaiminkan();
        awaiRiichiDaiminkan();
        awaiShouminkanCloses();
        ryuukaReserveAndDraw();
        ryuukaScoring();
        ryuukaWinRequiresEmptyReserve();
        retiredNanami();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
