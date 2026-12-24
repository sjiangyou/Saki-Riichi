#include "Game.h"
#include "View.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <source_location>
#include <stdexcept>

using namespace riichi;

namespace {
    void check(bool value, std::source_location location = std::source_location::current()) {
        if (!value) {
            throw std::runtime_error("Saki/Toyone test failed at line " +
                                     std::to_string(location.line()));
        }
    }

    std::array<int, 13> range(int start) {
        std::array<int, 13> result{};
        std::iota(result.begin(), result.end(), start);
        return result;
    }

    GameState dealt(const std::array<std::array<int, 13>, 4>& hands, int nextType) {
        std::array<int, 34> copies{};
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                int type = hands[player][index];
                check(type >= 0 && type < 34 && copies[type] < 4);
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        check(copies[nextType] < 4);
        order.push_back(static_cast<TileId>(4 * nextType + copies[nextType]++));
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

    bool hasWin(const Game& game, int player) {
        std::vector<Command> options = game.legalReactions(player);
        return std::any_of(options.begin(), options.end(), [](const Command& command) {
            return command.action == Action::Win;
        });
    }

    void passOtherReactions(Game& game, int winner) {
        for (int player = 0; player < 4 && game.state().phase == Phase::Reaction; ++player) {
            if (player != winner && player != game.state().reaction->discarder &&
                !game.state().reaction->responses[player]) {
                game.apply({Action::Pass, player, {}});
            }
        }
    }

    void sakiWindWaitAndChankan() {
        const std::array<int, 13> sakiWait =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 28, 28, 29, 30};
        const std::array<int, 13> kanOwner =
            {27, 27, 27, 3, 4, 5, 12, 13, 14, 21, 22, 23, 32};
        GameState state = dealt({kanOwner, sakiWait, range(0), range(9)}, 27);
        state.activeCards[1] = miyanagaSakiCard;
        std::vector<TileId>& owner = state.players[0].hand.concealed;
        std::vector<TileId> pon;
        for (std::vector<TileId>::iterator it = owner.begin(); it != owner.end();) {
            if (tileType(*it) == 27) {
                pon.push_back(*it);
                it = owner.erase(it);
            } else {
                ++it;
            }
        }
        check(pon.size() == 3);
        state.players[0].hand.melds.push_back(
            {MeldKind::Triplet, pon, false, {}, {}});
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId east = *game.state().players[0].hand.drawn;
        check(tileType(east) == 27);
        game.apply({Action::Shouminkan, 0, east});
        check(hasWin(game, 1));
        game.apply({Action::Win, 1, east});
        passOtherReactions(game, 1);
        check(game.state().wins.size() == 1);
        check(game.state().wins[0].score.eligible);
        check(game.state().wins[0].score.yakuHan >= 1);
    }

    void sakiRepeatedWindYakuhai() {
        Hand hand;
        hand.concealed = {0, 4, 8, 36, 40, 44, 124, 125};
        hand.melds.push_back({MeldKind::Triplet, {108, 112, 116}, false, {}, {}});
        hand.melds.push_back({MeldKind::Triplet, {109, 113, 117}, false, {}, {}});
        WinContext context;
        context.winner = 2;
        context.source = 1;
        context.seatWind = 29;
        context.winningTile = 125;
        context.sakiWindsAsWest = true;
        ScoreResult score = ScoringPolicy().score(hand, context);
        check(std::count_if(score.yaku.begin(), score.yaku.end(),
                            [](const Yaku& yaku) {
                                return yaku.name == "yakuhai seat wind" && yaku.han == 1;
                            }) == 2);
    }

    void sakiRobsAnExistingShouminchanTile() {
        const std::array<int, 13> shinoHand =
            {0, 1, 2, 3, 4, 5, 6, 12, 13, 14, 21, 22, 23};
        const std::array<int, 13> sakiWait =
            {9, 10, 11, 18, 19, 20, 27, 27, 27, 31, 31, 31, 1};
        const std::array<int, 13> filler =
            {7, 8, 15, 16, 17, 24, 25, 26, 28, 29, 30, 32, 33};
        GameState state = dealt({shinoHand, sakiWait, filler, filler}, 33);
        state.activeCards[0] = shiratsukiShinoCard;
        state.activeCards[1] = miyanagaSakiCard;
        std::vector<TileId>& concealed = state.players[0].hand.concealed;
        std::vector<TileId> chii(concealed.begin(), concealed.begin() + 3);
        concealed.erase(concealed.begin(), concealed.begin() + 3);
        state.players[0].hand.melds.push_back(
            {MeldKind::Sequence, chii, false, {}, {}});
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        std::vector<Command> kans = game.legalKans(0);
        std::vector<Command>::iterator upgrade = std::find_if(
            kans.begin(), kans.end(), [](const Command& command) {
                return command.action == Action::Shouminchan &&
                       tileType(*command.tile) == 3;
            });
        check(upgrade != kans.end());
        game.apply(*upgrade);
        std::vector<Command> reactions = game.legalReactions(1);
        std::vector<Command>::iterator ron = std::find_if(
            reactions.begin(), reactions.end(),
            [](const Command& command) {
                return command.action == Action::Win &&
                       command.tile && tileType(*command.tile) == 1;
            });
        check(ron != reactions.end());
        game.apply(*ron);
        passOtherReactions(game, 1);
        check(game.state().wins.size() == 1);
    }

    void sakiKanPriority() {
        GameState state{0};
        state.mode = GameMode::Saki;
        state.activeCards[1] = miyanagaSakiCard;
        ReactionPolicy reactions;
        check(reactions.priority(state, {Action::Daiminkan, 1, {}}) >
              reactions.priority(state, {Action::Pon, 2, {}}));
        state.activeCards[2] = matsumiYuuCard;
        check(reactions.priority(state, {Action::Daiminkan, 1, {}}) <
              reactions.priority(state, {Action::Win, 3, {}}));
        check(reactions.priority(state, {Action::Daiminkan, 1, {}}) <
              reactions.priority(state, {Action::Pon, 2, 132}));
        state.reaction = ReactionWindow(0, 108);
        check(reactions.eligible(state, {Action::Pon, 1, 108, {112, 116}}));
    }

    void sakiRinshanGuarantee() {
        const std::array<int, 13> hand =
            {0, 0, 0, 0, 1, 2, 3, 9, 10, 11, 18, 19, 20};
        const std::array<int, 13> filler =
            {4, 5, 6, 7, 8, 12, 13, 14, 15, 16, 21, 22, 23};
        GameState state = dealt({hand, filler, filler, filler}, 31);
        state.activeCards[0] = miyanagaSakiCard;
        std::vector<TileId>::const_iterator live = std::find_if(
            state.wall.live().begin(), state.wall.live().end(),
            [](TileId tile) { return tileType(tile) == 5; });
        check(live != state.wall.live().end());
        std::swap(state.wall.slot(WallZone::Replacement, 0),
                  state.wall.slot(WallZone::Live,
                      static_cast<size_t>(live - state.wall.live().begin())));
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        std::vector<Command> kans = game.legalKans(0);
        std::vector<Command>::iterator ankan = std::find_if(
            kans.begin(), kans.end(), [](const Command& command) {
                return command.action == Action::Ankan;
            });
        check(ankan != kans.end());
        game.apply(*ankan);
        for (int player : {1, 2, 3}) {
            game.apply({Action::Pass, player, {}});
        }
        while (game.state().phase == Phase::Choice) {
            game.apply({Action::Pass, game.state().choice->player, {}});
        }
        check(game.state().phase == Phase::Discard);
        check(tileType(*game.state().players[0].hand.drawn) == 5);
        check(game.canTsumo(0));
        game.apply({Action::Win, 0, *game.state().players[0].hand.drawn});
        check(game.state().wins[0].score.jokerIdentity == 31);
        check(std::any_of(game.state().wins[0].score.yaku.begin(),
                          game.state().wins[0].score.yaku.end(),
                          [](const Yaku& yaku) {
                              return yaku.name == "rinshan kaihou";
                          }));
    }

    void sakiRonsRinshanTsumogiri() {
        const std::array<int, 13> kanHand =
            {0, 0, 0, 0, 1, 2, 3, 9, 10, 11, 18, 19, 20};
        const std::array<int, 13> sakiWait =
            {3, 4, 5, 12, 13, 14, 21, 22, 23, 27, 27, 27, 31};
        const std::array<int, 13> filler =
            {6, 7, 8, 15, 16, 17, 24, 25, 26, 28, 29, 30, 32};
        GameState state = dealt({kanHand, sakiWait, filler, filler}, 33);
        state.activeCards[1] = miyanagaSakiCard;
        state.players[1].riichi = true;
        std::vector<TileId>::const_iterator previous = std::find_if(
            state.wall.live().begin(), state.wall.live().end(),
            [](TileId tile) { return tileType(tile) == 6; });
        check(previous != state.wall.live().end());
        TileId discarded = state.wall.takeLive(
            static_cast<size_t>(previous - state.wall.live().begin()));
        state.players[1].pond.push_back({discarded, false, true});
        state.players[1].discardHistory.push_back({discarded, false, true});
        state.players[1].discardedTypes.push_back(6);
        state.players[1].furitenTiles.push_back(discarded);
        std::vector<TileId>::const_iterator live = std::find_if(
            state.wall.live().begin(), state.wall.live().end(),
            [](TileId tile) { return tileType(tile) == 6; });
        check(live != state.wall.live().end());
        std::swap(state.wall.slot(WallZone::Replacement, 0),
                  state.wall.slot(WallZone::Live,
                      static_cast<size_t>(live - state.wall.live().begin())));
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        std::vector<Command> kans = game.legalKans(0);
        std::vector<Command>::iterator ankan = std::find_if(
            kans.begin(), kans.end(), [](const Command& command) {
                return command.action == Action::Ankan;
            });
        check(ankan != kans.end());
        game.apply(*ankan);
        for (int player : {1, 2, 3}) {
            game.apply({Action::Pass, player, {}});
        }
        TileId rinshan = *game.state().players[0].hand.drawn;
        check(tileType(rinshan) == 6);
        game.apply({Action::Discard, 0, rinshan});
        check(hasWin(game, 1));
        game.apply({Action::Pass, 1, {}});
        check(game.state().players[1].riichiFuriten);
    }

    void toyoneChasingRiichi() {
        const std::array<int, 13> wait =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        const std::array<int, 13> filler =
            {1, 2, 3, 5, 6, 7, 8, 10, 11, 12, 14, 15, 16};
        GameState state = dealt({filler, wait, filler, filler}, 3);
        state.activeCards[1] = anetaiToyoneCard;
        state.currentPlayer = 1;
        state.players[2].riichi = true;
        state.openingInterrupted = true;
        Game game(state);
        game.apply({Action::Draw, 1, {}});
        TileId discard = *game.state().players[1].hand.drawn;
        std::vector<TileId> riichiDiscards = game.legalRiichiDiscards(1);
        check(std::find(riichiDiscards.begin(), riichiDiscards.end(), discard) !=
              riichiDiscards.end());
        game.apply({Action::Riichi, 1, discard});
        for (int player : {0, 2, 3}) {
            game.apply({Action::Pass, player, {}});
        }
        check(game.state().toyoneChasingRiichi[1]);
        check(game.state().players[1].riichi);
        game.apply({Action::Draw, 2, {}});
        TileId offered = *game.state().players[2].hand.drawn;
        check(tileType(offered) != 31);
        game.apply({Action::Discard, 2, offered});
        check(hasWin(game, 1));
        game.apply({Action::Win, 1, offered});
        passOtherReactions(game, 1);
        check(game.state().wins.size() == 1);
        check(game.state().wins[0].score.jokerIdentity == 31);
        check(std::any_of(game.state().wins[0].score.yaku.begin(),
                          game.state().wins[0].score.yaku.end(),
                          [](const Yaku& yaku) {
                              return yaku.name == "riichi" && yaku.han == 2;
                          }));
    }

    void toyoneKuikae() {
        const std::array<int, 13> toyoneHand =
            {0, 0, 0, 1, 2, 3, 9, 10, 11, 18, 19, 20, 31};
        const std::array<int, 13> filler =
            {1, 2, 3, 5, 6, 7, 8, 10, 11, 12, 14, 15, 16};
        GameState state = dealt({filler, toyoneHand, filler, filler}, 0);
        state.activeCards[1] = anetaiToyoneCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, *game.state().players[0].hand.drawn});
        std::vector<Command> options = game.legalReactions(1);
        std::vector<Command>::iterator pon = std::find_if(
            options.begin(), options.end(), [](const Command& command) {
                return command.action == Action::Pon;
            });
        check(pon != options.end());
        game.apply(*pon);
        passOtherReactions(game, 1);
        check(game.state().forbiddenDiscards.empty());
        const std::vector<TileId>& remaining = game.state().players[1].hand.concealed;
        std::vector<TileId>::const_iterator same = std::find_if(
            remaining.begin(), remaining.end(),
            [](TileId tile) { return tileType(tile) == 0; });
        check(same != remaining.end());
        game.apply({Action::Discard, 1, *same});
    }

    void toyoneSameNumberWaitAndPotBonus() {
        const std::array<int, 13> toyoneHand =
            {0, 0, 0, 9, 9, 9, 18, 18, 18, 31, 31, 31, 4};
        const std::array<int, 13> filler =
            {1, 2, 3, 5, 6, 7, 8, 10, 11, 12, 14, 15, 16};
        GameState state = dealt({filler, toyoneHand, filler, filler}, 13);
        state.activeCards[1] = anetaiToyoneCard;
        state.players[0].riichi = true;
        state.riichiPot = 2000;
        state.cardBetPot = 1000;
        std::vector<TileId>& concealed = state.players[1].hand.concealed;
        for (int group = 0; group < 4; ++group) {
            std::vector<TileId> tiles(concealed.begin(), concealed.begin() + 3);
            concealed.erase(concealed.begin(), concealed.begin() + 3);
            state.players[1].hand.melds.push_back(
                {MeldKind::Triplet, tiles, false, {}, {}});
        }
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId fivePin = *game.state().players[0].hand.drawn;
        check(tileType(fivePin) == 13);
        game.apply({Action::Discard, 0, fivePin});
        check(hasWin(game, 1));
        game.apply({Action::Win, 1, fivePin});
        passOtherReactions(game, 1);
        check(game.state().wins.size() == 1);
        const ScoreResult& score = game.state().wins[0].score;
        check(score.jokerIdentity == 4);
        check(score.abilityHan == 3);
        check(std::any_of(score.yaku.begin(), score.yaku.end(), [](const Yaku& yaku) {
            return yaku.name == "shiiaru raotai" && yaku.han == 2;
        }));
        check(viewFor(game.state(), 2).uraIndicators.size() == 1);
    }
}

int main() {
    try {
        sakiWindWaitAndChankan();
        sakiRepeatedWindYakuhai();
        sakiRobsAnExistingShouminchanTile();
        sakiKanPriority();
        sakiRinshanGuarantee();
        sakiRonsRinshanTsumogiri();
        toyoneChasingRiichi();
        toyoneKuikae();
        toyoneSameNumberWaitAndPotBonus();
        std::cout << "Saki and Toyone tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
