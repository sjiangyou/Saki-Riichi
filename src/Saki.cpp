#include "Match.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <sstream>

namespace {
    int parseInt(const std::string& text) {
        size_t used = 0;
        int value = std::stoi(text, &used);
        if (used != text.size()) {
            throw std::invalid_argument("Invalid number: " + text);
        }
        return value;
    }

    bool parseSwitch(const std::string& text) {
        if (text == "on") {
            return true;
        }
        if (text == "off") {
            return false;
        }
        throw std::invalid_argument("Expected on or off: " + text);
    }

    riichi::MatchRules parseRules(int argc, char** argv) {
        riichi::MatchRules rules;
        for (int index = 2; index < argc; ++index) {
            std::string option = argv[index];
            size_t equal = option.find('=');
            if (equal == std::string::npos) {
                throw std::invalid_argument("Expected --name=value: " + option);
            }
            std::string name = option.substr(0, equal);
            std::string value = option.substr(equal + 1);
            if (name == "--starting-score") {
                rules.startingScore = parseInt(value);
            } else if (name == "--bankruptcy") {
                rules.bankruptcy = parseSwitch(value);
            } else if (name == "--extension") {
                rules.extension = parseSwitch(value);
            } else if (name == "--target") {
                rules.extensionTarget = parseInt(value);
            } else if (name == "--agariyame") {
                rules.agariyame = parseSwitch(value);
            } else if (name == "--saki") {
                rules.mode = parseSwitch(value) ? riichi::GameMode::Saki
                                                : riichi::GameMode::Ordinary;
            } else if (name == "--oka") {
                rules.oka = parseInt(value);
            } else if (name == "--uma") {
                if (value.empty() || value.back() == ',') {
                    throw std::invalid_argument("Uma requires four comma-separated points");
                }
                std::istringstream values(value);
                for (int rank = 0; rank < 4; ++rank) {
                    std::string amount;
                    if (!std::getline(values, amount, ',')) {
                        throw std::invalid_argument("Uma requires four comma-separated points");
                    }
                    rules.uma[rank] = parseInt(amount);
                }
                std::string extra;
                if (std::getline(values, extra, ',')) {
                    throw std::invalid_argument("Uma requires exactly four amounts");
                }
            } else {
                throw std::invalid_argument("Unknown match option: " + name);
            }
        }
        return rules;
    }
} // namespace

int main(int argc, char** argv) {
    try {
        std::uint32_t seed = 0;
        if (argc > 1) {
            std::string seedText = argv[1];
            size_t used = 0;
            unsigned long value = std::stoul(seedText, &used);
            if (used != seedText.size() || value > UINT32_MAX) {
                throw std::invalid_argument("Invalid seed");
            }
            seed = static_cast<std::uint32_t>(value);
        }
        riichi::Match match(seed, parseRules(argc, argv));
        std::cout << "Local hanchan. Enter q to quit.\n";
        std::cout << "Enter mh <seat 1-4> at any prompt to mulligan an unplayed Hitomi card.\n";
        auto readInput = [&](std::string& input) {
            while (std::getline(std::cin, input)) {
                if (input.rfind("mh ", 0) == 0) {
                    try {
                        int player = parseInt(input.substr(3)) - 1;
                        match.mulliganHitomi(player);
                        std::cout << "Hitomi replaced.\n";
                        if (match.cardPhase() == riichi::CardPhase::Select) {
                            const std::vector<riichi::CardId>& cards =
                                match.viewFor(player).yourCards;
                            for (size_t index = 0; index < cards.size(); ++index) {
                                std::cout << index << ": "
                                          << riichi::cardName(cards[index]) << "\n";
                            }
                        }
                        std::cout << "Continue your choice: ";
                    } catch (const std::exception& error) {
                        std::cout << error.what() << ". Try again: ";
                    }
                    continue;
                }
                return true;
            }
            return false;
        };
        size_t shownSettlements = 0;
        auto showNewSettlement = [&]() {
            if (shownSettlements >= match.settlements().size()) {
                return;
            }
            const riichi::RoundSettlement& result = match.settlements().back();
            std::cout << "Hand ended. Honba: " << result.honbaCount << ".\n";
            for (const riichi::Payment& payment : result.payments) {
                std::cout << "Player " << payment.from + 1 << " pays " << payment.points
                          << " to player " << payment.to + 1 << ".\n";
            }
            ++shownSettlements;
        };
        while (!match.finished()) {
            showNewSettlement();
            if (match.cardPhase() == riichi::CardPhase::Select) {
                for (int player = 0; player < 4 &&
                                     match.cardPhase() == riichi::CardPhase::Select; ++player) {
                    riichi::MatchView view = match.viewFor(player);
                    if (!view.awaitingYourCardResponse) {
                        continue;
                    }
                    std::cout << "Player " << player + 1 << " haipai: ";
                    for (riichi::TileId tile : match.game().state().players[player].hand.concealed) {
                        std::cout << tile << ":" << riichi::tileName(tile) << " ";
                    }
                    std::cout << "\nChoose a Saki card:\n";
                    for (size_t index = 0; index < view.yourCards.size(); ++index) {
                        std::cout << index << ": "
                                  << riichi::cardName(view.yourCards[index]) << "\n";
                    }
                    if (view.canMulliganYuuki) {
                        std::cout << "m: exchange unplayed Yuuki for a replacement card\n";
                    }
                    for (;;) {
                        std::string input;
                        if (!readInput(input) || input == "q") {
                            return 0;
                        }
                        view = match.viewFor(player);
                        if (input == "m" && view.canMulliganYuuki) {
                            match.mulliganYuuki(player);
                            view = match.viewFor(player);
                            std::cout << "Replacement received. Choose a Saki card:\n";
                            for (size_t index = 0; index < view.yourCards.size(); ++index) {
                                std::cout << index << ": "
                                          << riichi::cardName(view.yourCards[index]) << "\n";
                            }
                            continue;
                        }
                        try {
                            int index = parseInt(input);
                            if (index >= 0 &&
                                static_cast<size_t>(index) < view.yourCards.size()) {
                                match.chooseCard(player, view.yourCards[index]);
                                break;
                            }
                        } catch (const std::exception&) {
                        }
                        std::cout << "Choose a listed card number: ";
                    }
                }
                if (match.cardPhase() == riichi::CardPhase::None) {
                    std::cout << "Played Saki cards:\n";
                    riichi::MatchView view = match.viewFor(0);
                    for (int player = 0; player < 4; ++player) {
                        std::cout << "Player " << player + 1 << ": "
                                  << riichi::cardName(*view.playedCards[player]) << "\n";
                    }
                }
                continue;
            }
            if (match.cardPhase() == riichi::CardPhase::HitomiReveal) {
                for (int player = 0; player < 4; ++player) {
                    if (!match.viewFor(player).awaitingYourCardResponse) {
                        continue;
                    }
                    std::cout << "Player " << player + 1
                              << ", show Hitomi's tenpai hand for next hand? (y/n): ";
                    for (;;) {
                        std::string input;
                        if (!readInput(input) || input == "q") {
                            return 0;
                        }
                        if (input == "y" || input == "n") {
                            match.decideHitomiReveal(player, input == "y");
                            break;
                        }
                        std::cout << "Enter y or n: ";
                    }
                    break;
                }
                continue;
            }
            if (match.cardPhase() == riichi::CardPhase::Mulligan) {
                for (int player = 0; player < 4 &&
                                     match.cardPhase() == riichi::CardPhase::Mulligan; ++player) {
                    riichi::MatchView view = match.viewFor(player);
                    if (!view.awaitingYourCardResponse) {
                        continue;
                    }
                    std::cout << "Player " << player + 1 << ", mulligan "
                              << riichi::cardName(*view.yourMulliganCard)
                              << "? (y/n): ";
                    for (;;) {
                        std::string input;
                        if (!readInput(input) || input == "q") {
                            return 0;
                        }
                        if (input == "y" || input == "n") {
                            match.decideMulligan(player, input == "y");
                            break;
                        }
                        std::cout << "Enter y or n: ";
                    }
                }
                continue;
            }
            if (match.cardPhase() == riichi::CardPhase::Borrow) {
                for (int player = 0; player < 4; ++player) {
                    riichi::MatchView view = match.viewFor(player);
                    if (!view.awaitingYourCardResponse) {
                        continue;
                    }
                    std::cout << "Player " << player + 1 << ", choose a borrowed card:\n";
                    for (size_t index = 0; index < view.borrowedCandidates.size(); ++index) {
                        std::cout << index << ": "
                                  << riichi::cardName(view.borrowedCandidates[index]) << "\n";
                    }
                    for (;;) {
                        std::string input;
                        if (!readInput(input) || input == "q") {
                            return 0;
                        }
                        try {
                            int index = parseInt(input);
                            if (index >= 0 &&
                                static_cast<size_t>(index) < view.borrowedCandidates.size()) {
                                match.chooseBorrowedCard(player,
                                                         view.borrowedCandidates[index]);
                                std::cout << "Player " << player + 1 << " now uses "
                                          << riichi::cardName(
                                                 *match.viewFor(player).effectivePlayedCards[player])
                                          << ".\n";
                                break;
                            }
                        } catch (const std::exception&) {
                        }
                        std::cout << "Choose a listed card number: ";
                    }
                    break;
                }
                continue;
            }
            const riichi::GameState& abilityState = match.game().state();
            if (abilityState.tokiPendingPlayer) {
                int toki = *abilityState.tokiPendingPlayer;
                std::cout << "Player " << toki + 1 << ", next six live tiles:\n";
                for (size_t index = 0; index < 6; ++index) {
                    riichi::TileId tile = (*abilityState.tokiPreview)[index];
                    std::cout << index << ": " << tile << ":"
                              << riichi::tileName(tile) << "\n";
                }
                for (;;) {
                    std::cout << "Enter six indices without spaces: lucky tile first, then live-wall order: ";
                    std::string input;
                    if (!readInput(input) || input == "q") {
                        return 0;
                    }
                    try {
                        match.apply({riichi::Action::TokiArrange, toki, {}, {}, input});
                        break;
                    } catch (const std::exception& error) {
                        std::cout << error.what() << "\n";
                    }
                }
                continue;
            }
            bool handledAbility = false;
            for (int toki = 0; toki < 4 && !handledAbility; ++toki) {
                if (riichi::effectiveCard(abilityState, toki) != riichi::onjoujiTokiCard ||
                    riichi::cardSuppressed(abilityState, toki)) {
                    continue;
                }
                bool canPeek = !abilityState.tokiUsed[toki] &&
                    abilityState.wall.live().size() >= 6;
                bool onTurn = toki == abilityState.currentPlayer &&
                    (abilityState.phase == riichi::Phase::Draw ||
                     abilityState.phase == riichi::Phase::Discard ||
                     (abilityState.phase == riichi::Phase::Choice &&
                      abilityState.choice &&
                      (abilityState.choice->resumePhase == riichi::Phase::Draw ||
                       abilityState.choice->resumePhase == riichi::Phase::Discard)));
                bool canSwap = onTurn && abilityState.tokiLuckyTile[toki] &&
                    !abilityState.players[toki].riichi &&
                    abilityState.tokiLastSwapDiscardCount[toki] !=
                        static_cast<int>(abilityState.players[toki].discardHistory.size());
                bool canDraw = onTurn && abilityState.phase == riichi::Phase::Draw &&
                    abilityState.tokiLuckyTile[toki] && !abilityState.pendingDrawSource &&
                    abilityState.matanoDrawQueue[toki].empty();
                if (!canPeek && !canSwap && !canDraw) {
                    continue;
                }
                std::cout << "Player " << toki + 1 << " Toki ability (";
                if (canPeek) std::cout << "p=inspect ";
                if (canSwap) std::cout << "s=swap ";
                if (canDraw) std::cout << "d=draw lucky tile ";
                std::cout << "Enter=continue): ";
                std::string input;
                if (!readInput(input) || input == "q") {
                    return 0;
                }
                if (input == "p" && canPeek) {
                    match.apply({riichi::Action::TokiPeek, toki, {}});
                    handledAbility = true;
                } else if (input == "d" && canDraw) {
                    match.apply({riichi::Action::TokiDraw, toki, {}});
                    handledAbility = true;
                } else if (input == "s" && canSwap) {
                    std::cout << "Concealed tile IDs: ";
                    for (riichi::TileId tile : abilityState.players[toki].hand.concealed) {
                        std::cout << tile << ":" << riichi::tileName(tile) << " ";
                    }
                    std::cout << "\nChoose physical tile ID to swap: ";
                    if (!readInput(input) || input == "q") {
                        return 0;
                    }
                    try {
                        match.apply({riichi::Action::TokiSwap, toki,
                                     static_cast<riichi::TileId>(parseInt(input))});
                        handledAbility = true;
                    } catch (const std::exception& error) {
                        std::cout << error.what() << "\n";
                        handledAbility = true;
                    }
                }
            }
            if (handledAbility) {
                continue;
            }
            if (abilityState.phase == riichi::Phase::Discard &&
                abilityState.roundWind == 27 &&
                abilityState.currentPlayer >= 0 &&
                riichi::effectiveCard(abilityState, abilityState.currentPlayer) ==
                    riichi::kataokaYuukiCard &&
                !riichi::cardSuppressed(abilityState, abilityState.currentPlayer) &&
                !abilityState.yuukiExchanged[abilityState.currentPlayer] &&
                abilityState.players[abilityState.currentPlayer].discardHistory.empty() &&
                abilityState.wall.live().size() >= 4) {
                int yuuki = abilityState.currentPlayer;
                std::cout << "Player " << yuuki + 1
                          << ", exchange four concealed tiles before your first discard? (y/n): ";
                std::string input;
                if (!readInput(input) || input == "q") {
                    return 0;
                }
                if (input == "y") {
                    std::cout << "Enter four physical tile IDs separated by spaces: ";
                    if (!readInput(input) || input == "q") {
                        return 0;
                    }
                    std::istringstream stream(input);
                    std::vector<riichi::TileId> tiles;
                    int id;
                    while (stream >> id && id >= 0 && id < 136) {
                        tiles.push_back(static_cast<riichi::TileId>(id));
                    }
                    try {
                        match.apply({riichi::Action::YuukiExchange, yuuki, {}, tiles});
                    } catch (const std::exception& error) {
                        std::cout << error.what() << "\n";
                    }
                    continue;
                }
            }
            if (abilityState.phase == riichi::Phase::Draw &&
                abilityState.currentPlayer >= 0 &&
                riichi::effectiveCard(abilityState, abilityState.currentPlayer) ==
                    riichi::kainouYoshikoCard &&
                !riichi::cardSuppressed(abilityState, abilityState.currentPlayer) &&
                !abilityState.players[abilityState.currentPlayer].riichi &&
                !abilityState.pendingReplacement && !abilityState.pendingDrawSource &&
                abilityState.matanoDrawQueue[abilityState.currentPlayer].empty() &&
                abilityState.wall.live().size() >= 3) {
                int yoshiko = abilityState.currentPlayer;
                const std::vector<riichi::TileId>& tiles =
                    abilityState.players[yoshiko].hand.concealed;
                bool hasPair = false;
                for (size_t first = 0; first < tiles.size(); ++first) {
                    for (size_t second = first + 1; second < tiles.size(); ++second) {
                        hasPair |= riichi::tileType(tiles[first]) ==
                                   riichi::tileType(tiles[second]);
                    }
                }
                if (hasPair) {
                    std::cout << "Player " << yoshiko + 1
                              << ", discard a face-up pair and draw three tiles? (y/n): ";
                    std::string input;
                    if (!readInput(input) || input == "q") {
                        return 0;
                    }
                    if (input == "y") {
                        std::cout << "Concealed tile IDs: ";
                        for (riichi::TileId tile : tiles) {
                            std::cout << tile << ":" << riichi::tileName(tile) << " ";
                        }
                        std::cout << "\nEnter two physical IDs of the same tile type: ";
                        if (!readInput(input) || input == "q") {
                            return 0;
                        }
                        std::istringstream stream(input);
                        int first, second;
                        std::string extra;
                        if (stream >> first >> second && !(stream >> extra) &&
                            first >= 0 && first < 136 && second >= 0 && second < 136) {
                            try {
                                match.apply({riichi::Action::YoshikoPairDraw, yoshiko, {},
                                             {static_cast<riichi::TileId>(first),
                                              static_cast<riichi::TileId>(second)}});
                            } catch (const std::exception& error) {
                                std::cout << error.what() << "\n";
                            }
                        } else {
                            std::cout << "Invalid pair selection.\n";
                        }
                        continue;
                    }
                }
            }
            if (match.game().state().phase == riichi::Phase::Funakubo) {
                const riichi::GameState& state = match.game().state();
                const riichi::FunakuboWindow& exchange = *state.funakubo;
                int selecting = exchange.selections[exchange.first]
                                    ? exchange.second : exchange.first;
                std::cout << "Funakubo exchange: players " << exchange.first + 1
                          << " and " << exchange.second + 1 << ".\n";
                std::cout << "Any player may enter d and their seat number (1-4) "
                             "to pay 1500 and cancel.\n";
                std::cout << "Player " << selecting + 1
                          << ", choose three concealed physical tile IDs: ";
                for (riichi::TileId tile : state.players[selecting].hand.concealed) {
                    std::cout << static_cast<int>(tile) << ":"
                              << riichi::tileName(tile) << " ";
                }
                std::cout << "\nEnter three tile IDs, or d seat: ";
                for (;;) {
                    std::string input;
                    if (!readInput(input) || input == "q") {
                        return 0;
                    }
                    std::istringstream stream(input);
                    std::string first;
                    stream >> first;
                    try {
                        if (first == "d") {
                            int seat;
                            std::string extra;
                            if (!(stream >> seat) || stream >> extra || seat < 1 || seat > 4) {
                                throw std::invalid_argument("Enter d and a seat number");
                            }
                            match.apply({riichi::Action::Choose, seat - 1, {}, {},
                                         "funakubo:decline"});
                        } else {
                            int second, third;
                            std::string extra;
                            int tile = parseInt(first);
                            if (!(stream >> second >> third) || stream >> extra ||
                                tile < 0 || tile >= 136 || second < 0 || second >= 136 ||
                                third < 0 || third >= 136) {
                                throw std::invalid_argument("Enter three tile IDs");
                            }
                            match.apply({riichi::Action::Choose, selecting, {},
                                         {static_cast<riichi::TileId>(tile),
                                          static_cast<riichi::TileId>(second),
                                          static_cast<riichi::TileId>(third)},
                                         "funakubo:tiles"});
                        }
                        break;
                    } catch (const std::exception& error) {
                        std::cout << error.what() << ". Try again: ";
                    }
                }
                continue;
            }
            if (match.game().state().phase == riichi::Phase::Choice) {
                const riichi::ChoiceWindow& window = *match.game().state().choice;
                std::cout << "Player " << window.player + 1 << ", choose an effect (-1 to pass):\n";
                if (window.options.size() == 1 &&
                    window.options.front() == "jun:face-down") {
                    std::cout << "-1: keep Jun's extra turn\n";
                }
                for (size_t index = 0; index < window.options.size(); ++index) {
                    const std::string& option = window.options[index];
                    if (option.rfind("duel:", 0) == 0) {
                        std::cout << index << ": duel player "
                                  << parseInt(option.substr(5)) + 1 << "\n";
                    } else if (option.rfind("funakubo:", 0) == 0) {
                        std::cout << index << ": exchange three tiles between players "
                                  << option[9] - '0' + 1 << " and "
                                  << option[11] - '0' + 1 << "\n";
                    } else if (option == "jun:face-down") {
                        std::cout << index
                                  << ": give up Jun's extra turn to discard face down\n";
                    } else if (option == "koromo:1" || option == "koromo:2") {
                        std::cout << index << ": move " << option.back()
                                  << " live-wall-end tile(s) to the dead wall\n";
                    } else if (option == "shiromi:extra") {
                        std::cout << index << ": take Shiromi's extra turn\n";
                    } else if (option.rfind("arata:", 0) == 0) {
                        std::istringstream parts(option.substr(6));
                        int handIndex, owner, pondIndex;
                        char separator;
                        if (parts >> handIndex >> separator >> owner >> separator >> pondIndex) {
                            const riichi::GameState& state = match.game().state();
                            riichi::TileId offered =
                                state.players[window.player].hand.concealed.at(handIndex);
                            riichi::TileId target = state.players[owner].pond.at(pondIndex).tile;
                            std::cout << index << ": swap " << offered << ":"
                                      << riichi::tileName(offered) << " with player "
                                      << owner + 1 << " pond tile " << target << ":"
                                      << riichi::tileName(target) << "\n";
                        }
                    } else if (option.rfind("choe:", 0) == 0) {
                        const riichi::GameState& state = match.game().state();
                        int handIndex = parseInt(option.substr(5));
                        riichi::TileId offered =
                            state.players[window.player].hand.concealed.at(handIndex);
                        std::cout << index << ": swap " << offered << ":"
                                  << riichi::tileName(offered) << " for "
                                  << riichi::tileName(state.reaction->tile) << "\n";
                    } else if (option.rfind("hitomi:", 0) == 0) {
                        const riichi::GameState& state = match.game().state();
                        size_t handIndex = static_cast<size_t>(parseInt(option.substr(7)));
                        riichi::TileId offered =
                            state.players[window.player].hand.concealed.at(handIndex);
                        std::cout << index << ": swap " << offered << ":"
                                  << riichi::tileName(offered)
                                  << " for the offered discard\n";
                    } else if (option.rfind("sumire:", 0) == 0) {
                        std::cout << index << ": target player "
                                  << parseInt(option.substr(7)) + 1 << "\n";
                    } else if (option == "awai:reveal") {
                        std::cout << index << ": reveal Awai's next live-wall tiles\n";
                    } else if (option.rfind("awai:take:", 0) == 0) {
                        riichi::TileId tile = static_cast<riichi::TileId>(
                            parseInt(option.substr(10)));
                        std::cout << index << ": draw " << tile << ":"
                                  << riichi::tileName(tile) << "\n";
                    } else if (option.rfind("awai:swap:", 0) == 0) {
                        size_t separator = option.find(':', 10);
                        riichi::TileId tile = static_cast<riichi::TileId>(
                            parseInt(option.substr(10, separator - 10)));
                        std::cout << index << ": swap " << tile << ":"
                                  << riichi::tileName(tile) << " with dora indicator slot "
                                  << parseInt(option.substr(separator + 1)) + 1 << "\n";
                    } else if (option == "ryuuka:declare") {
                        std::cout << index << ": declare Ryuuka's yaku and reveal 10 tiles\n";
                    } else if (option.rfind("ryuuka:draw:", 0) == 0) {
                        riichi::TileId tile = static_cast<riichi::TileId>(
                            parseInt(option.substr(12)));
                        std::cout << index << ": draw reserved " << tile << ":"
                                  << riichi::tileName(tile) << "\n";
                    } else {
                        std::cout << index << ": " << option << "\n";
                    }
                }
                for (;;) {
                    std::string input;
                    if (!readInput(input) || input == "q") {
                        return 0;
                    }
                    try {
                        int index = parseInt(input);
                        if (index == -1) {
                            match.apply({riichi::Action::Pass, window.player, {}});
                            break;
                        }
                        if (index >= 0 &&
                            static_cast<size_t>(index) < window.options.size()) {
                            if (window.options[index] == "ryuuka:declare") {
                                std::cout << "Enter Ryuuka's named yaku, separated by semicolons "
                                             "(for example: riichi;pinfu): ";
                                std::string names;
                                if (!readInput(names) || names == "q") {
                                    return 0;
                                }
                                match.apply({riichi::Action::Choose, window.player, {}, {},
                                             "ryuuka:declare:" + names});
                                break;
                            }
                            match.apply({riichi::Action::Choose, window.player, {}, {},
                                         window.options[index]});
                            break;
                        }
                    } catch (const std::exception&) {
                    }
                    std::cout << "Choose a listed number or -1: ";
                }
                continue;
            }
            if (match.game().state().phase == riichi::Phase::Prevention) {
                const riichi::PreventionWindow& window = *match.game().state().prevention;
                const char* effect = window.kind == riichi::PreventionKind::Call
                                         ? "calls on your discard"
                                     : window.kind == riichi::PreventionKind::TileSwap
                                         ? "a tile swap" : "a facedown discard";
                std::cout << "Player " << window.responder + 1 << ", bet 1000 to prevent "
                          << effect << "? (y/n): ";
                for (;;) {
                    std::string input;
                    if (!readInput(input) || input == "q") {
                        return 0;
                    }
                    if (input == "y" || input == "n") {
                        match.apply({input == "y" ? riichi::Action::Prevent
                                                    : riichi::Action::Pass,
                                     window.responder, {}});
                        break;
                    }
                    std::cout << "Enter y or n: ";
                }
                continue;
            }
            if (match.game().state().phase == riichi::Phase::DrawReveal) {
                for (int p = 0; p < 4 &&
                                match.game().state().phase == riichi::Phase::DrawReveal;
                     ++p) {
                    if (match.game().state().drawReveal->responded[p]) {
                        continue;
                    }
                    for (;;) {
                        std::cout << "Player " << p + 1
                                  << ": show tenpai at exhaustive draw? (y/n): ";
                        std::string input;
                        if (!readInput(input) || input == "q") {
                            return 0;
                        }
                        if (input == "y" || input == "n") {
                            match.apply({input == "y" ? riichi::Action::ShowTenpai
                                                        : riichi::Action::Pass,
                                         p, {}});
                            break;
                        }
                    }
                }
                continue;
            }
            if (match.game().state().phase == riichi::Phase::Reaction) {
                bool reactionApplied = false;
                for (int p = 0; p < 4 && match.game().state().phase == riichi::Phase::Reaction;
                     ++p) {
                    std::vector<riichi::Command> options = match.game().legalReactions(p);
                    if (options.empty()) {
                        continue;
                    }
                    std::optional<riichi::TileFace> offered =
                        match.viewFor(p).game.reaction->tile;
                    std::cout << "Player " << p + 1 << " reaction to "
                              << (offered
                                      ? riichi::tileName(
                                            match.game().state().reaction->tile)
                                      : std::string("a facedown tile"))
                              << ":\n";
                    for (size_t i = 0; i < options.size(); ++i) {
                        std::cout << i << ": "
                                  << (options[i].action == riichi::Action::Pass        ? "pass"
                                      : options[i].action == riichi::Action::Pon       ? "pon"
                                      : options[i].action == riichi::Action::Win       ? "ron"
                                      : options[i].action == riichi::Action::Daiminkan ? "daiminkan"
                                      : options[i].action == riichi::Action::Po ? "po"
                                      : options[i].action == riichi::Action::Chan ? "daiminchan"
                                      : options[i].action == riichi::Action::ClosedChii
                                          ? "closed chii"
                                                                                       : "chii");
                        for (riichi::TileId id : options[i].consumed) {
                            std::cout << " " << id << ":" << riichi::tileName(id);
                        }
                        if (options[i].choice.rfind("sumire:", 0) == 0) {
                            std::cout << " earlier discard "
                                      << parseInt(options[i].choice.substr(7)) + 1
                                      << " (" << riichi::tileName(*options[i].tile) << ")";
                        }
                        std::cout << "\n";
                    }
                    for (;;) {
                        std::cout << "Choose reaction number: ";
                        std::string input;
                        if (!readInput(input) || input == "q") {
                            return 0;
                        }
                        std::istringstream stream(input);
                        int choice;
                        std::string extra;
                        if (!(stream >> choice) || stream >> extra || choice < 0 ||
                            static_cast<size_t>(choice) >= options.size()) {
                            continue;
                        }
                        match.apply(options[choice]);
                        reactionApplied = true;
                        break;
                    }
                    if (reactionApplied) {
                        break;
                    }
                }
                continue;
            }
            int player = match.game().state().currentPlayer;
            if (match.game().state().phase == riichi::Phase::Draw) {
                match.apply({riichi::Action::Draw, player, {}});
            }
            const riichi::Hand& hand = match.game().state().players[player].hand;
            bool hiddenHand = match.game().state().mairuFaceDown[player];
            constexpr std::array<const char*, 4> windNames = {"East", "South", "West", "North"};
            std::cout << "\n"
                      << windNames[match.game().state().roundWind - 27] << " round, hand "
                      << match.game().state().dealer + 1 << ", honba "
                      << match.game().state().honbaCount << ".\n";
            std::cout << "Player " << player + 1 << ": ";
            riichi::GameView playerView = match.viewFor(player).game;
            const riichi::SeatView& ownSeat = playerView.seats[player];
            for (int seat = 0; seat < 4; ++seat) {
                const riichi::SeatView& status = playerView.seats[seat];
                if (status.tenpaiDeclared || status.saeTarget) {
                    std::cout << "\nPlayer " << seat + 1;
                    if (status.tenpaiDeclared) {
                        std::cout << " declared tenpai";
                    }
                    if (status.saeTarget) {
                        std::cout << " targets player " << *status.saeTarget + 1
                                  << " with Sae";
                    }
                    std::cout << ".";
                }
            }
            std::cout << "\n";
            auto displayIndexFor = [&](riichi::TileId id) {
                size_t concealedIndex =
                    static_cast<size_t>(std::find(hand.concealed.begin(),
                                                  hand.concealed.end(), id) -
                                        hand.concealed.begin());
                return static_cast<size_t>(
                    std::find(ownSeat.displayToConcealedIndex.begin(),
                              ownSeat.displayToConcealedIndex.end(), concealedIndex) -
                    ownSeat.displayToConcealedIndex.begin());
            };
            for (size_t index = 0; index < ownSeat.hand.size(); ++index) {
                size_t concealedIndex = ownSeat.displayToConcealedIndex[index];
                if (hiddenHand) {
                    const riichi::TileView& tile = ownSeat.hand[index];
                    std::cout << index << ":";
                    if (tile.face) {
                        std::cout << riichi::tileName(hand.concealed[concealedIndex]);
                    } else {
                        std::cout << "?";
                    }
                } else {
                    riichi::TileId id = hand.concealed[concealedIndex];
                    std::cout << id << ":" << riichi::tileName(id);
                }
                std::cout << " ";
            }
            bool peekPending = match.game().state().mairuPeekedTile[player].has_value();
            const riichi::GameState& current = match.game().state();
            bool canDeclareLeftHand = !current.mayaLeftHandUsed[player] &&
                riichi::effectiveCard(current, player) == riichi::mayaYukikoCard &&
                !riichi::cardSuppressed(current, player);
            bool canDeclareIishanten = current.mode == riichi::GameMode::Saki &&
                riichi::effectiveCard(current, player) == riichi::yaeKobashiriCard &&
                !riichi::cardSuppressed(current, player) &&
                !current.yaeIishantenDeclared[player];
            bool canTsumo = !peekPending && match.game().canTsumo(player);
            bool canNineTerminals = !peekPending && match.game().canNineTerminals(player);
            std::vector<riichi::TileId> riichiDiscards = match.game().legalRiichiDiscards(player);
            std::vector<riichi::TileId> faceDownDiscards =
                match.game().legalFaceDownDiscards(player);
            std::vector<riichi::TileId> tenpaiDiscards =
                match.game().legalTenpaiDeclarationDiscards(player);
            auto tenpaiChoiceFor = [&](riichi::TileId tile) -> std::optional<std::string> {
                if (std::find(tenpaiDiscards.begin(), tenpaiDiscards.end(), tile) ==
                    tenpaiDiscards.end()) {
                    return std::string{};
                }
                std::cout << "Publicly declare tenpai with this discard? (y/n): ";
                std::string answer;
                if (!readInput(answer) || answer == "q") {
                    return std::nullopt;
                }
                return answer == "y" ? std::string("mako:tenpai") : std::string{};
            };
            if (peekPending) {
                riichiDiscards.erase(
                    std::remove_if(riichiDiscards.begin(), riichiDiscards.end(),
                                   [&](riichi::TileId tile) {
                                       return tile != *match.game().state().mairuPeekedTile[player];
                                   }), riichiDiscards.end());
                faceDownDiscards.erase(
                    std::remove_if(faceDownDiscards.begin(), faceDownDiscards.end(),
                                   [&](riichi::TileId tile) {
                                       return tile != *match.game().state().mairuPeekedTile[player];
                                   }), faceDownDiscards.end());
            }
            std::vector<riichi::Command> kans = match.game().legalKans(player);
            std::vector<riichi::TileId> kita = match.game().legalKita(player);
            std::vector<riichi::Command> shouminpons =
                match.game().legalShouminpons(player);
            std::cout << (hiddenHand ? "\nDiscard tile index" : "\nDiscard physical tile ID");
            if (canTsumo) {
                std::cout << " or w to declare tsumo";
            }
            if (canNineTerminals) {
                std::cout << " or n for nine terminals";
            }
            if (!riichiDiscards.empty()) {
                std::cout << " or r to declare riichi";
            }
            if (canDeclareIishanten) {
                std::cout << " or i to declare iishanten";
            }
            if (!faceDownDiscards.empty()) {
                std::cout << " or f to discard face down";
            }
            if (!kans.empty()) {
                std::cout << " or k to declare kan";
            }
            if (!kita.empty()) {
                std::cout << " or b to declare Kita";
            }
            if (!shouminpons.empty()) {
                std::cout << " or p to declare shouminpon";
            }
            if (canDeclareLeftHand) {
                std::cout << " or l to declare left-hand play";
            }
            std::cout << ": ";
            std::string input;
            while (readInput(input)) {
                if (input == "q") {
                    return 0;
                }
                if (canDeclareLeftHand && input == "l") {
                    match.apply({riichi::Action::DeclareLeftHand, player, {}});
                    break;
                }
                if (canTsumo && input == "w") {
                    match.apply({riichi::Action::Win, player, hand.drawn});
                    break;
                }
                if (!kita.empty() && input == "b") {
                    std::cout << "Choose North tile ID (";
                    for (riichi::TileId tile : kita) {
                        std::cout << static_cast<int>(tile) << " ";
                    }
                    std::cout << "): ";
                    if (!readInput(input)) {
                        return 0;
                    }
                    try {
                        int selected = parseInt(input);
                        if (selected >= 0 && selected < 136 &&
                            std::find(kita.begin(), kita.end(),
                                      static_cast<riichi::TileId>(selected)) != kita.end()) {
                            match.apply({riichi::Action::Kita, player,
                                         static_cast<riichi::TileId>(selected)});
                            break;
                        }
                    } catch (const std::exception&) {
                    }
                    std::cout << "Invalid Kita tile. Choose a discard, or b to try again: ";
                    continue;
                }
                if (canNineTerminals && input == "n") {
                    match.apply({riichi::Action::NineTerminals, player, {}});
                    break;
                }
                if (!faceDownDiscards.empty() && input == "f") {
                    std::cout << (hiddenHand ? "Face-down discard tile index ("
                                             : "Face-down discard tile ID (");
                    for (riichi::TileId id : faceDownDiscards) {
                        size_t index = displayIndexFor(id);
                        std::cout << (hiddenHand ? static_cast<int>(index) : static_cast<int>(id))
                                  << " ";
                    }
                    std::cout << "): ";
                    if (!readInput(input)) {
                        return 0;
                    }
                    try {
                        int selected = parseInt(input);
                        int id = hiddenHand && selected >= 0 &&
                                         static_cast<size_t>(selected) < hand.concealed.size()
                                     ? hand.concealed[ownSeat.displayToConcealedIndex[selected]]
                                     : selected;
                        if (id >= 0 && id < 136 &&
                            std::find(faceDownDiscards.begin(), faceDownDiscards.end(),
                                      static_cast<riichi::TileId>(id)) !=
                                faceDownDiscards.end()) {
                            std::optional<std::string> declaration =
                                tenpaiChoiceFor(static_cast<riichi::TileId>(id));
                            if (!declaration) {
                                return 0;
                            }
                            match.apply({riichi::Action::DiscardFaceDown, player,
                                         static_cast<riichi::TileId>(id), {}, *declaration});
                            break;
                        }
                    } catch (const std::exception&) {
                    }
                    std::cout << "Invalid face-down discard. Choose a discard, or f to try again: ";
                    continue;
                }
                if (!shouminpons.empty() && input == "p") {
                    for (size_t index = 0; index < shouminpons.size(); ++index) {
                        riichi::TileId tile = *shouminpons[index].tile;
                        std::cout << index;
                        if (!hiddenHand) {
                            std::cout << ": " << tile << ":" << riichi::tileName(tile);
                        }
                        std::cout << "\n";
                    }
                    std::cout << "Choose shouminpon number: ";
                    if (!readInput(input)) {
                        return 0;
                    }
                    try {
                        int index = parseInt(input);
                        if (index >= 0 &&
                            static_cast<size_t>(index) < shouminpons.size()) {
                            match.apply(shouminpons[index]);
                            break;
                        }
                    } catch (const std::exception&) {
                    }
                    std::cout << "Invalid shouminpon. Choose a discard, or p to try again: ";
                    continue;
                }
                if (!kans.empty() && input == "k") {
                    for (size_t index = 0; index < kans.size(); ++index) {
                        const riichi::Command& command = kans[index];
                        std::cout << index << ": "
                                  << (command.action == riichi::Action::Ankan ? "ankan "
                                      : command.action == riichi::Action::Anchan ? "anchan "
                                      : command.action == riichi::Action::Shouminchan
                                          ? "shouminchan " : "shouminkan ")
                                  << (hiddenHand ? std::string("hidden tile")
                                                 : std::to_string(*command.tile) + ":" +
                                                       riichi::tileName(*command.tile))
                                  << "\n";
                    }
                    std::cout << "Choose kan number: ";
                    if (!readInput(input)) {
                        return 0;
                    }
                    std::istringstream choice(input);
                    int index;
                    std::string extra;
                    if (!(choice >> index) || choice >> extra || index < 0 ||
                        static_cast<size_t>(index) >= kans.size()) {
                        std::cout << "Invalid kan number. Choose a discard, or k to try again: ";
                        continue;
                    }
                    match.apply(kans[index]);
                    break;
                }
                if (!riichiDiscards.empty() && input == "r") {
                    std::cout << (hiddenHand ? "Riichi discard tile index ("
                                             : "Riichi discard tile ID (");
                    for (riichi::TileId id : riichiDiscards) {
                        size_t index = displayIndexFor(id);
                        std::cout << (hiddenHand ? static_cast<int>(index) : static_cast<int>(id))
                                  << " ";
                    }
                    std::cout << "): ";
                    if (!readInput(input)) {
                        return 0;
                    }
                    if (input == "q") {
                        return 0;
                    }
                    std::istringstream choice(input);
                    int selected;
                    std::string extra;
                    if (!(choice >> selected) || choice >> extra || selected < 0 ||
                        (hiddenHand ? static_cast<size_t>(selected) >= hand.concealed.size()
                                    : selected >= 136)) {
                        std::cout << "Invalid tile ID. Choose a discard, or r to try again: ";
                        continue;
                    }
                    int id = hiddenHand
                                 ? hand.concealed[ownSeat.displayToConcealedIndex[selected]]
                                 : selected;
                    try {
                        std::string declaration;
                        if (riichi::effectiveCard(current, player) ==
                                riichi::usuzawaSaeCard &&
                            !riichi::cardSuppressed(current, player)) {
                            std::cout << "Choose opponent to restrict (1-4): ";
                            std::string targetInput;
                            if (!readInput(targetInput) || targetInput == "q") {
                                return 0;
                            }
                            int target = parseInt(targetInput) - 1;
                            if (target < 0 || target >= 4 || target == player) {
                                throw std::invalid_argument("Invalid Sae target");
                            }
                            declaration = "sae:" + std::to_string(target);
                        }
                        match.apply({riichi::Action::Riichi, player,
                                     static_cast<riichi::TileId>(id), {}, declaration});
                        break;
                    } catch (const std::exception& e) {
                        std::cout << e.what() << ". Choose a discard, or r to try again: ";
                        continue;
                    }
                }
                if (canDeclareIishanten && input == "i") {
                    std::cout << (hiddenHand ? "Iishanten discard tile index: "
                                             : "Iishanten discard tile ID: ");
                    if (!readInput(input)) {
                        return 0;
                    }
                    if (input == "q") {
                        return 0;
                    }
                    std::istringstream choice(input);
                    int selected;
                    std::string extra;
                    if (!(choice >> selected) || choice >> extra || selected < 0 ||
                        (hiddenHand ? static_cast<size_t>(selected) >= hand.concealed.size()
                                    : selected >= 136)) {
                        std::cout << "Invalid tile ID. Choose a discard, or i to try again: ";
                        continue;
                    }
                    int id = hiddenHand
                                 ? hand.concealed[ownSeat.displayToConcealedIndex[selected]]
                                 : selected;
                    try {
                        match.apply({riichi::Action::DeclareIishanten, player,
                                     static_cast<riichi::TileId>(id)});
                        break;
                    } catch (const std::exception& e) {
                        std::cout << e.what() << ". Choose a discard, or i to try again: ";
                        continue;
                    }
                }
                std::istringstream stream(input);
                int selected;
                std::string extra;
                if (!(stream >> selected) || stream >> extra || selected < 0 ||
                    (hiddenHand ? static_cast<size_t>(selected) >= hand.concealed.size()
                                : selected >= 136)) {
                    std::cout << "Enter a tile ID from your hand: ";
                    continue;
                }
                int id = hiddenHand
                             ? hand.concealed[ownSeat.displayToConcealedIndex[selected]]
                             : selected;
                try {
                    std::optional<std::string> declaration =
                        tenpaiChoiceFor(static_cast<riichi::TileId>(id));
                    if (!declaration) {
                        return 0;
                    }
                    match.apply({riichi::Action::Discard, player,
                                 static_cast<riichi::TileId>(id), {}, *declaration});
                    break;
                } catch (const std::exception& e) {
                    std::cout << e.what() << ". Try again: ";
                }
            }
            if (!std::cin) {
                return 0;
            }
        }
        showNewSettlement();
        std::cout << "Final pot awards: riichi " << match.finalRiichiPotAward() << ", card bet "
                  << match.finalCardBetPotAward() << ".\n";
        for (const riichi::MatchStanding& standing : match.standings()) {
            std::cout << standing.rank << ": Player " << standing.player + 1 << ", raw "
                      << standing.rawScore << ", placement " << standing.placementScore << ".\n";
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
