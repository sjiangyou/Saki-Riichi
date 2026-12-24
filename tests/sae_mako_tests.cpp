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
            throw std::runtime_error("Sae/Mako test failed at line " +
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
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        check(copies[firstDraw] < 4);
        order.push_back(static_cast<TileId>(4 * firstDraw + copies[firstDraw]++));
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
    bool hasAction(const std::vector<Command>& options, Action action) {
        return std::any_of(options.begin(), options.end(), [&](const Command& command) {
            return command.action == action;
        });
    }
    void passReactions(Game& game) {
        for (int player = 0; player < 4 && game.state().phase == Phase::Reaction; ++player) {
            if (player != game.state().reaction->discarder &&
                !game.state().reaction->responses[player]) {
                game.apply({Action::Pass, player, {}});
            }
        }
    }

    void saeDeclarationAndSuppression() {
        const std::array<int, 13> saeHand =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        GameState state = dealt({saeHand, range(0), range(0), range(0)}, 3);
        state.activeCards[0] = usuzawaSaeCard;
        state.activeCards[2] = someyaMakoCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId drawn = *game.state().players[0].hand.drawn;
        rejects([&] { game.apply({Action::Riichi, 0, drawn}); });
        game.apply({Action::Riichi, 0, drawn, {}, "sae:1"});
        check(game.state().saeTarget[0] == 1 &&
              game.state().reaction->pendingRiichi);
        check(viewFor(game.state(), 3).seats[0].saeTarget == 1);
        check(!hasAction(game.legalReactions(1), Action::Chii));
        check(!cardSuppressed(game.state(), 2));
        passReactions(game);
        check(game.state().players[0].riichi && cardSuppressed(game.state(), 2));
    }

    void saeRonRestrictionAndRiichiExemption() {
        const std::array<int, 13> saeHand =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 28, 28, 28, 31};
        const std::array<int, 13> targetHand =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        GameState state = dealt({saeHand, targetHand, range(13), range(13)}, 31);
        state.activeCards[0] = usuzawaSaeCard;
        Game blocked(state);
        blocked.apply({Action::Draw, 0, {}});
        blocked.apply({Action::Riichi, 0,
                       blocked.state().players[0].hand.drawn, {}, "sae:1"});
        check(!hasAction(blocked.legalReactions(1), Action::Win));
        blocked.apply({Action::Pass, 1, {}});
        check(!blocked.state().players[1].temporaryFuriten);

        state.players[1].riichi = true;
        Game exempt(state);
        exempt.apply({Action::Draw, 0, {}});
        exempt.apply({Action::Riichi, 0,
                      exempt.state().players[0].hand.drawn, {}, "sae:1"});
        check(hasAction(exempt.legalReactions(1), Action::Win));
    }

    void makoTenpaiDeclaration() {
        const std::array<int, 13> waiting =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        GameState state = dealt({waiting, range(0), range(0), range(0)}, 3);
        state.activeCards[2] = someyaMakoCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId drawn = *game.state().players[0].hand.drawn;
        std::vector<TileId> declarations = game.legalTenpaiDeclarationDiscards(0);
        check(std::find(declarations.begin(), declarations.end(), drawn) !=
              declarations.end());
        rejects([&] { game.apply({Action::Discard, 0, drawn, {}, "mako:wrong"}); });
        game.apply({Action::Discard, 0, drawn, {}, "mako:tenpai"});
        check(game.state().makoTenpaiDeclared[0]);
        check(viewFor(game.state(), 1).seats[0].tenpaiDeclared);

        GameState ronState = dealt({range(0), waiting, range(13), range(13)}, 31);
        ronState.activeCards[2] = someyaMakoCard;
        Game noDeclaration(ronState);
        noDeclaration.apply({Action::Draw, 0, {}});
        noDeclaration.apply({Action::Discard, 0,
                             noDeclaration.state().players[0].hand.drawn});
        check(!hasAction(noDeclaration.legalReactions(1), Action::Win));
        noDeclaration.apply({Action::Pass, 1, {}});
        check(!noDeclaration.state().players[1].temporaryFuriten);

        ronState.makoTenpaiDeclared[1] = true;
        Game declared(ronState);
        declared.apply({Action::Draw, 0, {}});
        declared.apply({Action::Discard, 0, declared.state().players[0].hand.drawn});
        check(hasAction(declared.legalReactions(1), Action::Win));
    }

    void makoMeldExtraTurn() {
        GameState state = dealt({range(0), range(13), range(13), range(13)}, 18);
        state.activeCards[1] = someyaMakoCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        std::vector<Command> options = game.legalReactions(1);
        std::vector<Command>::const_iterator chii =
            std::find_if(options.begin(), options.end(), [](const Command& command) {
                return command.action == Action::Chii &&
                       tileType(command.consumed[0]) == 19 &&
                       tileType(command.consumed[1]) == 20;
            });
        check(chii != options.end());
        game.apply(*chii);
        passReactions(game);
        check(game.state().pendingExtraTurnPlayer == 1);
        TileId discard = game.state().players[1].hand.concealed.front();
        game.apply({Action::Discard, 1, discard});
        passReactions(game);
        check(game.state().turnIsExtra && game.state().currentPlayer == 1);
    }

    void makoOpenYaku() {
        Hand hand;
        hand.melds.push_back({MeldKind::Sequence, {0, 4, 8}, false, 3, 8});
        hand.concealed = {12, 16, 20, 24, 28, 32, 36, 40, 44, 108, 109};
        hand.drawn = 109;
        WinContext context;
        context.winner = 0;
        context.source = 0;
        context.tsumo = true;
        context.winningTile = 109;
        ScoreResult ordinary = ScoringPolicy{}.score(hand, context);
        context.makoOpenYaku = true;
        ScoreResult mako = ScoringPolicy{}.score(hand, context);
        auto hanFor = [](const ScoreResult& score, const std::string& name) {
            std::vector<Yaku>::const_iterator found =
                std::find_if(score.yaku.begin(), score.yaku.end(),
                             [&](const Yaku& yaku) { return yaku.name == name; });
            return found == score.yaku.end() ? 0 : found->han;
        };
        check(hanFor(ordinary, "ittsuu") == 1 && hanFor(mako, "ittsuu") == 2);
    }
}

int main() {
    try {
        saeDeclarationAndSuppression();
        saeRonRestrictionAndRiichiExemption();
        makoTenpaiDeclaration();
        makoMeldExtraTurn();
        makoOpenYaku();
        std::cout << "Sae and Mako tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
