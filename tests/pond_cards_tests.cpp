#include "Game.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <stdexcept>

using namespace riichi;

namespace {
    void check(bool condition, int line) {
        if (!condition) {
            throw std::runtime_error("Pond card test failed at line " +
                                     std::to_string(line));
        }
    }
#define check(condition) check((condition), __LINE__)

    std::array<int, 13> range(int first) {
        std::array<int, 13> result{};
        std::iota(result.begin(), result.end(), first);
        return result;
    }

    GameState dealt(const std::array<std::array<int, 13>, 4>& hands, int firstDraw) {
        std::array<int, 34> copies{};
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                int type = hands[player][index];
                check(type >= 0 && type < 34 && copies[type] < 4);
                order.push_back(static_cast<TileId>(type * 4 + copies[type]++));
            }
        }
        check(copies[firstDraw] < 4);
        order.push_back(static_cast<TileId>(firstDraw * 4 + copies[firstDraw]++));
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

    void addPondTile(GameState& state, int player, int type) {
        const std::vector<TileId>& live = state.wall.live();
        std::vector<TileId>::const_iterator found =
            std::find_if(live.begin(), live.end(), [&](TileId tile) {
                return tileType(tile) == type;
            });
        check(found != live.end());
        TileId tile = state.wall.takeLive(static_cast<size_t>(found - live.begin()));
        state.players[player].pond.push_back({tile, false, true});
        state.players[player].discardHistory.push_back({tile, false, true});
        state.players[player].discardedTypes.push_back(type);
    }

    TileId tileOfType(const Hand& hand, int type) {
        std::vector<TileId>::const_iterator found =
            std::find_if(hand.concealed.begin(), hand.concealed.end(),
                         [&](TileId tile) { return tileType(tile) == type; });
        check(found != hand.concealed.end());
        return *found;
    }

    std::string optionFor(const Game& game, const std::string& prefix,
                          const std::string& suffix = "") {
        check(game.state().phase == Phase::Choice);
        for (const std::string& option : game.state().choice->options) {
            if (option.starts_with(prefix) && option.ends_with(suffix)) {
                return option;
            }
        }
        throw std::runtime_error("Expected pond card choice missing");
    }

    void passReactions(Game& game) {
        int discarder = game.state().reaction->discarder;
        for (int player = 0; player < 4 && game.state().phase == Phase::Reaction; ++player) {
            if (player != discarder && !game.state().reaction->responses[player]) {
                game.apply({Action::Pass, player, {}});
            }
        }
    }

    void testTakamiPondDraw() {
        GameState state = dealt({range(0), range(13), range(13), range(13)}, 26);
        state.activeCards[0] = shibuyaTakamiCard;
        addPondTile(state, 0, 27);
        TileId pondTile = state.players[0].pond[0].tile;
        size_t liveBefore = state.wall.live().size();
        size_t deadBefore = state.wall.dead().size();
        Game game(state);
        check(game.state().phase == Phase::Choice);
        game.apply({Action::Choose, 0, {}, {}, "takami:0"});
        check(game.state().wall.live().size() == liveBefore - 1);
        check(game.state().wall.dead().size() == deadBefore + 1);
        game.apply({Action::Draw, 0, {}});
        check(game.state().players[0].hand.drawn == pondTile);
        check(game.state().players[0].pond.empty());
        bool rejected = false;
        try {
            game.apply({Action::Discard, 0, pondTile});
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        check(rejected);
        game.apply({Action::Discard, 0, tileOfType(game.state().players[0].hand, 0)});
        check(!game.state().takamiPondDraw);
        Game::validateIntegrity(game.state());

        state.duel = DuelState{1, 0};
        state.activeCards[1] = meganDavinCard;
        state.duelDecided[1] = true;
        Game suppressed(state);
        check(suppressed.state().phase == Phase::Draw);
    }

    void testAkoCallSwapAndPrevention() {
        std::array<int, 13> caller = {4, 5, 7, 13, 14, 15, 16,
                                      17, 18, 19, 20, 21, 22};
        GameState state = dealt({range(0), caller, range(13), range(13)}, 3);
        state.activeCards[1] = atarashiAkoCard;
        addPondTile(state, 0, 7);
        TileId originalPond = state.players[0].pond[0].tile;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, *game.state().players[0].hand.drawn});
        std::vector<Command> reactions = game.legalReactions(1);
        std::vector<Command>::iterator chii =
            std::find_if(reactions.begin(), reactions.end(), [](const Command& command) {
                return command.action == Action::Chii &&
                       tileType(command.consumed[0]) == 4 &&
                       tileType(command.consumed[1]) == 5;
            });
        check(chii != reactions.end());
        game.apply(*chii);
        passReactions(game);
        check(game.state().phase == Phase::Choice);
        std::string option = optionFor(game, "ako:", ":0:0");
        size_t handIndex = std::stoul(option.substr(4, option.find(':', 4) - 4));
        TileId originalHand = game.state().players[1].hand.concealed[handIndex];
        game.apply({Action::Choose, 1, {}, {}, option});
        check(game.state().players[0].pond[0].tile == originalHand);
        check(std::find(game.state().players[1].hand.concealed.begin(),
                        game.state().players[1].hand.concealed.end(), originalPond) !=
              game.state().players[1].hand.concealed.end());
        Game::validateIntegrity(game.state());

        state.activeCards[2] = motouchiNarukaCard;
        Game prevented(state);
        prevented.apply({Action::Draw, 0, {}});
        prevented.apply({Action::Discard, 0, *prevented.state().players[0].hand.drawn});
        reactions = prevented.legalReactions(1);
        chii = std::find_if(reactions.begin(), reactions.end(), [](const Command& command) {
            return command.action == Action::Chii &&
                   tileType(command.consumed[0]) == 4 &&
                   tileType(command.consumed[1]) == 5;
        });
        check(chii != reactions.end());
        prevented.apply(*chii);
        passReactions(prevented);
        option = optionFor(prevented, "ako:", ":0:0");
        prevented.apply({Action::Choose, 1, {}, {}, option});
        check(prevented.state().phase == Phase::Prevention);
        prevented.apply({Action::Prevent, 2, {}});
        check(prevented.state().players[0].pond[0].tile == originalPond);
        check(prevented.state().cardBetPot == 1000);
        Game::validateIntegrity(prevented.state());
    }

    void testHajimeSixthDiscard() {
        GameState state = dealt({range(0), range(13), range(13), range(13)}, 26);
        state.activeCards[0] = kunihiroHajimeCard;
        for (int type = 13; type < 18; ++type) {
            addPondTile(state, 0, type);
        }
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, tileOfType(game.state().players[0].hand, 0)});
        check(game.state().phase == Phase::Choice);
        std::string option = optionFor(game, "hajime:", ":0:5");
        TileId originalOffered = game.state().reaction->tile;
        game.apply({Action::Choose, 0, {}, {}, option});
        check(game.state().reaction->tile != originalOffered);
        check(game.state().players[0].pond.back().tile == game.state().reaction->tile);
        Game::validateIntegrity(game.state());

        state = dealt({range(0), range(13), range(13), range(13)}, 26);
        state.activeCards[0] = kunihiroHajimeCard;
        for (int type = 13; type < 19; ++type) {
            addPondTile(state, 0, type);
        }
        Game beforeSeventh(state);
        beforeSeventh.apply({Action::Draw, 0, {}});
        check(beforeSeventh.state().phase == Phase::Choice);
        check(optionFor(beforeSeventh, "hajime:").starts_with("hajime:"));
    }

    void testHajimeOpponentRiichi() {
        std::array<int, 13> winner =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        GameState state = dealt({winner, range(0), range(13), range(0)}, 31);
        state.activeCards[1] = kunihiroHajimeCard;
        addPondTile(state, 1, 18);
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        std::vector<TileId> riichiDiscards = game.legalRiichiDiscards(0);
        check(!riichiDiscards.empty());
        game.apply({Action::Riichi, 0, riichiDiscards.front()});
        check(game.state().phase == Phase::Choice);
        check(game.state().choice->point == TimingPoint::OffTurnEvent);
        check(game.state().choice->player == 1);
        check(optionFor(game, "hajime:").starts_with("hajime:"));
        game.apply({Action::Pass, 1, {}});
        check(game.state().phase == Phase::Reaction);
    }
}

int main() {
    try {
        testTakamiPondDraw();
        testAkoCallSwapAndPrevention();
        testHajimeSixthDiscard();
        testHajimeOpponentRiichi();
        std::cout << "Pond card tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
