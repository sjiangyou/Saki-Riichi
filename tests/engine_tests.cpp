#include "Game.h"
#include "utils/Scoring.h"
#include <iostream>
using namespace riichi;
void check(bool value) {
    if (!value) {
        throw std::runtime_error("Test failed");
    }
}
template <class F> void rejects(F f) {
    bool rejected = false;
    try {
        f();
    } catch (const std::exception&) {
        rejected = true;
    }
    check(rejected);
}
struct NoDiscard : ActionPolicy {
    void validate(const GameState&, const Command& c) const override {
        if (c.action == Action::Discard) {
            throw std::logic_error("Ability veto");
        }
    }
};
struct ChiiFirst : ReactionPolicy {
    int priority(const GameState&, const Command& c) const override {
        return c.action == Action::Chii ? 3 : 1;
    }
};
int main() {
    try {
        Game a(123), b(123);
        check(a.state().wall.allTiles() == b.state().wall.allTiles());
        for (int i = 0; i < 4; ++i) {
            check(a.state().players[i].hand.concealed.size() == 13);
            check(a.state().players[i].hand.concealed == b.state().players[i].hand.concealed);
        }
        std::vector<TileId> initial = a.state().wall.allTiles();
        rejects([&] {
            a.apply({Action::Draw, 1, {}});
        });
        check(a.state().wall.allTiles() == initial);
        check(a.state().history.empty());
        a.apply({Action::Draw, 0, {}});
        std::vector<TileId> hand = a.state().players[0].hand.concealed;
        rejects([&] {
            a.apply({Action::Discard, 0, static_cast<TileId>(200)});
        });
        check(a.state().players[0].hand.concealed == hand);
        check(a.state().history.size() == 1);
        a.apply({Action::Discard, 0, a.state().players[0].hand.drawn});
        check(a.state().players[0].pond.back().tsumogiri);
        while (a.state().phase != Phase::Ended) {
            if (a.state().phase == Phase::Reaction) {
                int discarder = a.state().reaction->discarder;
                if (a.state().wall.empty()) {
                    for (int p = 0; p < 4; ++p) {
                        if (p != discarder) {
                            std::vector<Command> options = a.legalReactions(p);
                            check(options.size() == 1 && options[0].action == Action::Pass);
                        }
                    }
                }
                for (int p = 0; p < 4; ++p) {
                    if (p != discarder) {
                        a.apply({Action::Pass, p, {}});
                    }
                }
                continue;
            }
            int p = a.state().currentPlayer;
            a.apply({Action::Draw, p, {}});
            a.apply({Action::Discard, p, a.state().players[p].hand.drawn});
        }
        Game::validateIntegrity(a.state());
        check(a.state().history.size() == 350);
        Wall wall(123);
        for (int i = 0; i < 4; ++i) {
            wall.drawReplacement();
        }
        check(wall.live().size() == 118);
        rejects([&] {
            wall.drawReplacement();
        });
        check(wall.allTiles().size() == 132);
        Game veto(0, {std::make_shared<NoDiscard>()},
                  std::make_shared<ReactionPolicy>(), std::make_shared<HandRules>(),
                  nullptr, {}, GameMode::Saki);
        veto.apply({Action::Draw, 0, {}});
        rejects([&] {
            veto.apply({Action::Discard, 0, veto.state().players[0].hand.drawn});
        });
        check(veto.state().history.size() == 1);
        Counts counts{};
        for (int t : {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31}) {
            ++counts[t];
        }
        check(shanten(counts) == 0);
        check(waitingTiles(counts) == std::vector<int>{31});
        ++counts[31];
        check(shanten(counts) == -1);
        Counts pairs{};
        for (int t = 0; t < 7; ++t) {
            pairs[t * 2] = 2;
        }
        check(shanten(pairs) == -1);
        Counts orphans{};
        for (int t : {0, 8, 9, 17, 18, 26, 27, 28, 29, 30, 31, 32, 33}) {
            ++orphans[t];
        }
        check(shanten(orphans) == 0);
        ScoringPolicy scoring;
        rejects([&] {
            scoring.score(a.state(), {0, 1, false, false});
        });
        rejects([&] {
            b.apply({Action::Win, 0, {}});
        });
        bool competition = false;
        for (unsigned seed = 0; seed < 2000 && !competition; ++seed) {
            Game probe(seed);
            probe.apply({Action::Draw, 0, {}});
            for (TileId discard : probe.state().players[0].hand.concealed) {
                Game g = probe;
                g.apply({Action::Discard, 0, discard});
                std::optional<Command> chii, pon;
                for (int p = 1; p < 4; ++p) {
                    for (const Command& option : g.legalReactions(p)) {
                        if (option.action == Action::Chii) {
                            chii = option;
                        }
                        if (option.action == Action::Pon && p != 1) {
                            pon = option;
                        }
                    }
                }
                if (!chii || !pon) {
                    continue;
                }
                competition = true;
                Game custom(seed, {}, std::make_shared<ChiiFirst>(),
                            std::make_shared<HandRules>(), nullptr, {}, GameMode::Saki);
                custom.apply({Action::Draw, 0, {}});
                custom.apply({Action::Discard, 0, discard});
                custom.apply(*pon);
                custom.apply(*chii);
                for (int p = 1; p < 4; ++p) {
                    if (p != chii->player && p != pon->player) {
                        custom.apply({Action::Pass, p, {}});
                    }
                }
                check(custom.state().currentPlayer == chii->player);
                Game::validateIntegrity(custom.state());
                std::size_t history = g.state().history.size();
                rejects([&] {
                    g.apply({Action::Draw, 1, {}});
                });
                rejects([&] {
                    g.apply({Action::Pass, 0, {}});
                });
                Command invalid = *pon;
                invalid.consumed[1] = invalid.consumed[0];
                rejects([&] {
                    g.apply(invalid);
                });
                invalid = *chii;
                invalid.player = 2;
                rejects([&] {
                    g.apply(invalid);
                });
                check(g.state().history.size() == history);
                Game reverse = g;
                g.apply(*chii);
                rejects([&] {
                    g.apply(*chii);
                });
                g.apply(*pon);
                for (int p = 1; p < 4; ++p) {
                    if (p != chii->player && p != pon->player) {
                        g.apply({Action::Pass, p, {}});
                    }
                }
                reverse.apply(*pon);
                reverse.apply(*chii);
                for (int p = 1; p < 4; ++p) {
                    if (p != chii->player && p != pon->player) {
                        reverse.apply({Action::Pass, p, {}});
                    }
                }
                check(g.state().currentPlayer == pon->player &&
                      reverse.state().currentPlayer == pon->player);
                check(g.state().phase == Phase::Discard && g.state().players[0].pond.empty());
                const Meld& meld = g.state().players[pon->player].hand.melds.back();
                check(meld.kind == MeldKind::Triplet && meld.sourcePlayer == 0 &&
                      meld.calledTile == discard && !meld.concealed);
                check(g.state().wall.allTiles() == probe.state().wall.allTiles());
                rejects([&] {
                    g.apply({Action::Draw, pon->player, {}});
                });
                bool discarded = false;
                for (TileId id : g.state().players[pon->player].hand.concealed) {
                    if (tileType(id) != tileType(discard)) {
                        g.apply({Action::Discard, pon->player, id});
                        discarded = true;
                        break;
                    }
                }
                check(discarded && g.state().phase == Phase::Reaction);
                Game::validateIntegrity(g.state());
                // Chii wins when the other two opponents pass.
                Game sequence = probe;
                sequence.apply({Action::Discard, 0, discard});
                sequence.apply(*chii);
                sequence.apply({Action::Pass, 2, {}});
                sequence.apply({Action::Pass, 3, {}});
                check(sequence.state().currentPlayer == 1 &&
                      sequence.state().phase == Phase::Discard);
                check(sequence.state().players[1].hand.melds.back().kind == MeldKind::Sequence);
                Game::validateIntegrity(sequence.state());
                break;
            }
        }
        check(competition);
        std::cout << "All engine checks passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
