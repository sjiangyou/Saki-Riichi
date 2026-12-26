#include "Match.h"
#include <algorithm>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace riichi {
    namespace {
        void validateRules(const MatchRules& rules) {
            if (rules.startingScore <= 0 || rules.extensionTarget < 0 || rules.oka < 0 ||
                rules.startingScore > std::numeric_limits<int>::max() - rules.extensionTarget) {
                throw std::invalid_argument("Invalid match rules");
            }
        }

        std::array<int, 4> rankedPlayers(const std::array<int, 4>& scores) {
            std::array<int, 4> ranking = {0, 1, 2, 3};
            std::stable_sort(ranking.begin(), ranking.end(), [&](int left, int right) {
                return scores[left] > scores[right];
            });
            return ranking;
        }

        std::array<int, 4> scoresOf(const GameState& state) {
            std::array<int, 4> scores{};
            for (int player = 0; player < 4; ++player) {
                scores[player] = state.players[player].score;
            }
            return scores;
        }
    } // namespace

    MatchAdvance decideMatchAdvance(const MatchRules& rules, const GameState& settled) {
        validateRules(rules);
        if (settled.phase != Phase::Ended || !settled.roundSettlement ||
            settled.endReason == EndReason::None || settled.dealer < 0 || settled.dealer >= 4 ||
            settled.roundWind < 27 || settled.roundWind > 30 ||
            settled.roundSettlement->reason != settled.endReason ||
            settled.roundSettlement->dealer != settled.dealer ||
            settled.roundSettlement->roundWind != settled.roundWind ||
            settled.roundSettlement->honbaCount != settled.honbaCount) {
            throw std::invalid_argument("Match advance requires a settled ordinary hand");
        }
        std::array<int, 4> scores = scoresOf(settled);
        if (settled.roundSettlement->finalScores != scores) {
            throw std::invalid_argument("Settlement scores disagree with players");
        }

        bool dealerWin = false;
        if (settled.endReason == EndReason::Win && settled.wins.empty()) {
            throw std::invalid_argument("Winning hand has no winners");
        }
        if (!settled.wins.empty()) {
            int firstGroup = settled.wins.front().winningGroup;
            for (const WinOutcome& win : settled.wins) {
                if (win.winningGroup < 0) {
                    throw std::invalid_argument("Negative winning group");
                }
                firstGroup = std::min(firstGroup, win.winningGroup);
            }
            for (const WinOutcome& win : settled.wins) {
                dealerWin |= win.winningGroup == firstGroup && win.winner == settled.dealer;
            }
        }
        if (settled.endReason != EndReason::Win &&
            (!settled.drawOutcome || settled.drawOutcome->reason != settled.endReason)) {
            throw std::invalid_argument("Draw hand lacks its draw outcome");
        }

        bool repeat = false;
        if (!settled.wins.empty()) {
            repeat = dealerWin;
        } else if (settled.endReason == EndReason::ExhaustiveDraw) {
            repeat = settled.drawOutcome->tenpai[settled.dealer];
        } else {
            repeat = true;
        }

        MatchAdvance result;
        result.nextDealer = repeat ? settled.dealer : (settled.dealer + 1) % 4;
        result.nextRoundWind = settled.roundWind + (!repeat && result.nextDealer == 0);
        result.nextHonba = !settled.wins.empty() && !dealerWin
            ? 0 : settled.honbaCount + 1;

        if (rules.bankruptcy && std::any_of(scores.begin(), scores.end(), [](int score) {
                return score < 0;
            })) {
            result.finished = true;
            return result;
        }

        bool southFourOrLater =
            (settled.roundWind == 28 && settled.dealer == 3) || settled.roundWind > 28;
        if (southFourOrLater && rules.agariyame && rankedPlayers(scores)[0] == settled.dealer) {
            result.finished = true;
            return result;
        }
        if (settled.roundWind == 30 && settled.dealer == 3) {
            result.finished = true;
            return result;
        }
        if (southFourOrLater) {
            if (rules.extension) {
                result.finished = std::any_of(scores.begin(), scores.end(), [&](int score) {
                    return score >= rules.startingScore + rules.extensionTarget;
                });
            } else if (settled.roundWind == 28) {
                result.finished = !repeat;
            } else {
                result.finished = true;
            }
        }
        return result;
    }

    Match::Match(std::uint32_t seed, MatchRules rules)
        : rules_(std::move(rules)), seed_(seed), handsStarted_(1),
          game_(seed, rules_.mode),
          cardRng_(seed ^ 0x9e3779b9u) {
        validateRules(rules_);
        GameState state = game_.state();
        state.startingScore = rules_.startingScore;
        for (Player& player : state.players) {
            player.score = rules_.startingScore;
        }
        game_ = game_.withState(std::move(state));
        if (rules_.mode == GameMode::Saki) {
            dealCards();
        }
    }

    Match::Match(Game initialHand, std::uint32_t seed, MatchRules rules)
        : rules_(std::move(rules)), seed_(seed), handsStarted_(1), game_(std::move(initialHand)),
          cardRng_(seed ^ 0x9e3779b9u) {
        validateRules(rules_);
        if (game_.state().phase == Phase::Ended) {
            throw std::invalid_argument("Initial match hand has already ended");
        }
        if (game_.mode() != rules_.mode) {
            throw std::invalid_argument("Initial game mode differs from match rules");
        }
        GameState initialState = game_.state();
        initialState.startingScore = rules_.startingScore;
        game_ = game_.withState(std::move(initialState));
        if (rules_.mode == GameMode::Saki) {
            dealCards();
        }
    }

    std::uint32_t Match::nextSeed() {
        return seed_ + static_cast<std::uint32_t>(handsStarted_++);
    }

    CardId Match::drawCard() {
        if (cardDeck_.empty()) {
            if (cardDiscard_.empty()) {
                throw std::logic_error("No Saki cards remain to refill a hand");
            }
            cardDeck_ = std::move(cardDiscard_);
            cardDiscard_.clear();
            std::shuffle(cardDeck_.begin(), cardDeck_.end(), cardRng_);
        }
        CardId card = cardDeck_.back();
        cardDeck_.pop_back();
        return card;
    }

    void Match::dealCards() {
        cardDeck_.reserve(cardNames.size());
        for (size_t index = 0; index < cardNames.size(); ++index) {
            if ((!murohashiHirokoEnabled && index == murohashiHirokoCard) ||
                (!fujishiroNanamiEnabled && index == fujishiroNanamiCard)) {
                continue;
            }
            cardDeck_.push_back(static_cast<CardId>(index));
        }
        std::shuffle(cardDeck_.begin(), cardDeck_.end(), cardRng_);
        refillCards();
        cardPhase_ = CardPhase::Select;
        validateCards();
    }

    void Match::refillCards() {
        for (size_t round = 0; round < 6; ++round) {
            for (int player = 0; player < 4; ++player) {
                if (cardHands_[player].size() < 6) {
                    cardHands_[player].push_back(drawCard());
                }
            }
        }
    }

    void Match::validateCards() const {
        if (rules_.mode != GameMode::Saki) {
            return;
        }
        std::array<int, cardNames.size()> seen{};
        auto count = [&](CardId card) {
            if (card >= cardNames.size() ||
                (!murohashiHirokoEnabled && card == murohashiHirokoCard) ||
                (!fujishiroNanamiEnabled && card == fujishiroNanamiCard) ||
                ++seen[card] != 1) {
                throw std::logic_error("Duplicate or unknown Saki card");
            }
        };
        for (CardId card : cardDeck_) {
            count(card);
        }
        for (CardId card : cardDiscard_) {
            count(card);
        }
        for (int player = 0; player < 4; ++player) {
            bool candidateOut = cardPhase_ == CardPhase::Borrow &&
                                borrowingPlayer_ && player != *borrowingPlayer_;
            size_t expected = (borrowedOwner_ == player || candidateOut) ? 5 : 6;
            if (cardHands_[player].size() != expected) {
                throw std::logic_error("A player does not hold six Saki cards");
            }
            for (CardId card : cardHands_[player]) {
                count(card);
            }
            if (selections_[player] && *selections_[player] != tsurutaHimekoCard &&
                std::find(cardHands_[player].begin(), cardHands_[player].end(),
                          *selections_[player]) == cardHands_[player].end()) {
                throw std::logic_error("Selected Saki card is not held by its player");
            }
            if (selections_[player] == tsurutaHimekoCard &&
                himekoOfferHan_[player] <= 0 && cardPhase_ == CardPhase::Select) {
                throw std::logic_error("Himeko was not offered");
            }
        }
        if (borrowedCard_) {
            count(*borrowedCard_);
        }
        for (std::optional<CardId> candidate : borrowCandidates_) {
            if (candidate) {
                count(*candidate);
            }
        }
        for (size_t index = 0; index < seen.size(); ++index) {
            int expected = ((!murohashiHirokoEnabled && index == murohashiHirokoCard) ||
                            (!fujishiroNanamiEnabled && index == fujishiroNanamiCard))
                               ? 0 : 1;
            if (seen[index] != expected) {
                throw std::logic_error("Saki card is missing");
            }
        }
    }

    MatchView Match::viewFor(int viewer) const {
        if (viewer < 0 || viewer >= 4) {
            throw std::invalid_argument("Invalid match viewer");
        }
        MatchView view{riichi::viewFor(game_.state(), viewer), cardPhase_,
                       {}, {}, {}, {}, {}, {}, {}, false, false};
        view.game.seats[viewer].furiten = game_.isFuriten(viewer);
        if (rules_.mode != GameMode::Saki) {
            return view;
        }
        view.yourCards = cardHands_[viewer];
        if (cardPhase_ == CardPhase::Select && himekoOfferHan_[viewer] > 0) {
            view.yourCards.push_back(tsurutaHimekoCard);
        }
        view.yourSelection = selections_[viewer];
        for (int player = 0; player < 4; ++player) {
            view.cardCounts[player] = cardHands_[player].size();
        }
        if (cardPhase_ != CardPhase::Select) {
            view.playedCards = game_.state().activeCards;
            for (int player = 0; player < 4; ++player) {
                view.effectivePlayedCards[player] = effectiveCard(game_.state(), player);
            }
        }
        if (cardPhase_ == CardPhase::Borrow && borrowingPlayer_ == viewer) {
            for (std::optional<CardId> candidate : borrowCandidates_) {
                if (candidate) {
                    view.borrowedCandidates.push_back(*candidate);
                }
            }
        }
        if (cardPhase_ == CardPhase::Mulligan) {
            if (selections_[viewer] == yumenoMahoCard && borrowedCard_ &&
                !borrowedMulliganResponse_) {
                view.yourMulliganCard = borrowedCard_;
            } else if (!mulliganResponses_[viewer]) {
                view.yourMulliganCard = selections_[viewer];
            }
        }
        view.awaitingYourCardResponse =
            cardPhase_ == CardPhase::Select ? !selections_[viewer].has_value()
                : cardPhase_ == CardPhase::Borrow ? borrowingPlayer_ == viewer
                : cardPhase_ == CardPhase::HitomiReveal ? hitomiRevealPlayer_ == viewer
                : cardPhase_ == CardPhase::Mulligan &&
                  ((selections_[viewer] == yumenoMahoCard && borrowedCard_ &&
                    !borrowedMulliganResponse_) || !mulliganResponses_[viewer]);
        view.canMulliganYuuki = cardPhase_ == CardPhase::Select &&
            !selections_[viewer] && game_.state().roundWind == 28 &&
            std::find(cardHands_[viewer].begin(), cardHands_[viewer].end(),
                      kataokaYuukiCard) != cardHands_[viewer].end();
        bool hitomiWon = game_.state().hasWonHand[viewer] ||
            std::any_of(game_.state().wins.begin(), game_.state().wins.end(),
                        [viewer](const WinOutcome& win) {
                            return win.winner == viewer;
                        });
        view.canMulliganHitomi = !finished_ && hitomiWon &&
            selections_[viewer] != ezakiHitomiCard &&
            std::find(cardHands_[viewer].begin(), cardHands_[viewer].end(),
                      ezakiHitomiCard) != cardHands_[viewer].end();
        return view;
    }

    void Match::mulliganYuuki(int player) {
        if (finished_ || rules_.mode != GameMode::Saki ||
            cardPhase_ != CardPhase::Select || player < 0 || player >= 4 ||
            selections_[player] || game_.state().roundWind != 28) {
            throw std::invalid_argument("Yuuki mulligan unavailable");
        }
        std::vector<CardId>& hand = cardHands_[player];
        std::vector<CardId>::iterator yuuki =
            std::find(hand.begin(), hand.end(), kataokaYuukiCard);
        if (yuuki == hand.end()) {
            throw std::invalid_argument("Yuuki card is not held");
        }
        CardId replacement = drawCard();
        hand.erase(yuuki);
        hand.push_back(replacement);
        cardDiscard_.push_back(kataokaYuukiCard);
        validateCards();
    }

    void Match::mulliganHitomi(int player) {
        if (finished_ || rules_.mode != GameMode::Saki || player < 0 || player >= 4 ||
            selections_[player] == ezakiHitomiCard ||
            std::find(cardHands_[player].begin(), cardHands_[player].end(),
                      ezakiHitomiCard) == cardHands_[player].end()) {
            throw std::invalid_argument("Hitomi mulligan unavailable");
        }
        bool won = game_.state().hasWonHand[player] ||
            std::any_of(game_.state().wins.begin(), game_.state().wins.end(),
                        [player](const WinOutcome& win) { return win.winner == player; });
        if (!won) {
            throw std::invalid_argument("Hitomi mulligan requires an earlier win");
        }
        CardId replacement = drawCard();
        std::vector<CardId>& hand = cardHands_[player];
        hand.erase(std::find(hand.begin(), hand.end(), ezakiHitomiCard));
        hand.push_back(replacement);
        cardDiscard_.push_back(ezakiHitomiCard);
        validateCards();
    }

    void Match::decideHitomiReveal(int player, bool show) {
        if (cardPhase_ != CardPhase::HitomiReveal ||
            hitomiRevealPlayer_ != player || !hitomiNextValue_) {
            throw std::invalid_argument("Hitomi reveal unavailable");
        }
        if (show) {
            GameState state = game_.state();
            state.visibility.handRevealTo[player] = 0x0f;
            game_ = game_.withState(std::move(state));
        } else {
            hitomiNextValue_.reset();
        }
        completeHand();
    }

    void Match::beginHitomiReveal() {
        hitomiRevealPlayer_.reset();
        hitomiNextValue_.reset();
        for (int player = 0; player < 4; ++player) {
            std::optional<HitomiValue> value = game_.hitomiTenpaiValue(player);
            if (!value) {
                continue;
            }
            hitomiRevealPlayer_ = player;
            hitomiNextValue_ = std::move(value);
            if (game_.state().visibility.handRevealTo[player] == 0x0f) {
                completeHand();
            } else {
                cardPhase_ = CardPhase::HitomiReveal;
            }
            return;
        }
        completeHand();
    }

    void Match::chooseCard(int player, CardId card) {
        if (finished_ || rules_.mode != GameMode::Saki || cardPhase_ != CardPhase::Select ||
            player < 0 || player >= 4 || selections_[player] ||
            (card == tsurutaHimekoCard
                 ? himekoOfferHan_[player] <= 0
                 : std::find(cardHands_[player].begin(), cardHands_[player].end(), card) ==
                       cardHands_[player].end())) {
            throw std::invalid_argument("Invalid Saki card selection");
        }
        selections_[player] = card;
        if (std::all_of(selections_.begin(), selections_.end(),
                        [](const std::optional<CardId>& choice) { return choice.has_value(); })) {
            GameState state = game_.state();
            state.activeCards = selections_;
            for (int seat = 0; seat < 4; ++seat) {
                state.himekoMinimumHan[seat] =
                    selections_[seat] == tsurutaHimekoCard ? himekoOfferHan_[seat] : 0;
                himekoOfferHan_[seat] = 0;
            }
            game_ = game_.withState(std::move(state));
            cardPhase_ = CardPhase::None;
            prepareBorrow();
        }
        validateCards();
    }

    void Match::prepareBorrow() {
        if (rules_.mode != GameMode::Saki || cardPhase_ != CardPhase::None ||
            borrowedCard_ || borrowingPlayer_) {
            return;
        }
        const GameState& state = game_.state();
        if (state.phase != Phase::Discard &&
            !(state.phase == Phase::Choice && state.choice &&
              state.choice->point == TimingPoint::BeforeDiscard)) {
            return;
        }
        int player = state.currentPlayer;
        if (effectiveCard(state, player) != yumenoMahoCard ||
            !state.players[player].discardHistory.empty()) {
            return;
        }
        int index = 0;
        for (int opponent = 0; opponent < 4; ++opponent) {
            if (opponent == player) {
                continue;
            }
            std::vector<CardId> available;
            for (CardId card : cardHands_[opponent]) {
                if (selections_[opponent] != card) {
                    available.push_back(card);
                }
            }
            if (available.empty()) {
                throw std::logic_error("Opponent has no unplayed Saki card");
            }
            std::uniform_int_distribution<size_t> pick(0, available.size() - 1);
            CardId card = available[pick(cardRng_)];
            borrowCandidates_[index] = card;
            borrowCandidateOwners_[index] = opponent;
            std::vector<CardId>& hand = cardHands_[opponent];
            hand.erase(std::find(hand.begin(), hand.end(), card));
            ++index;
        }
        borrowingPlayer_ = player;
        cardPhase_ = CardPhase::Borrow;
        validateCards();
    }

    void Match::chooseBorrowedCard(int player, CardId card) {
        if (cardPhase_ != CardPhase::Borrow || borrowingPlayer_ != player ||
            std::find(borrowCandidates_.begin(), borrowCandidates_.end(), card) ==
                borrowCandidates_.end()) {
            throw std::invalid_argument("Invalid borrowed Saki card choice");
        }
        int owner = -1;
        for (size_t index = 0; index < borrowCandidates_.size(); ++index) {
            if (borrowCandidates_[index] == card) {
                owner = borrowCandidateOwners_[index];
            } else {
                cardHands_[borrowCandidateOwners_[index]].push_back(
                    *borrowCandidates_[index]);
            }
        }
        if (owner < 0) {
            throw std::logic_error("Borrowed Saki card has no owner");
        }
        borrowedCard_ = card;
        borrowedOwner_ = owner;
        borrowingPlayer_.reset();
        borrowCandidates_.fill(std::nullopt);
        GameState state = game_.state();
        state.borrowedCards[player] = card;
        if (state.choice && state.choice->point == TimingPoint::BeforeDiscard) {
            state.choice.reset();
            state.phase = Phase::Discard;
        }
        game_ = game_.withState(std::move(state));
        cardPhase_ = CardPhase::None;
        validateCards();
    }

    void Match::decideMulligan(int player, bool mulligan) {
        if (finished_ || rules_.mode != GameMode::Saki || cardPhase_ != CardPhase::Mulligan ||
            player < 0 || player >= 4) {
            throw std::invalid_argument("Invalid Saki card mulligan choice");
        }
        if (selections_[player] == yumenoMahoCard && borrowedCard_ &&
            !borrowedMulliganResponse_) {
            borrowedMulliganResponse_ = mulligan;
        } else if (!mulliganResponses_[player]) {
            mulliganResponses_[player] = mulligan;
        } else {
            throw std::invalid_argument("Mulligan choice already made");
        }
        if (std::all_of(mulliganResponses_.begin(), mulliganResponses_.end(),
                        [](const std::optional<bool>& response) { return response.has_value(); }) &&
            (!borrowedCard_ || borrowedMulliganResponse_)) {
            finishMulligans();
        }
    }

    void Match::finishMulligans() {
        if (borrowedCard_) {
            if (*borrowedMulliganResponse_) {
                cardDiscard_.push_back(*borrowedCard_);
            } else {
                cardHands_[*borrowedOwner_].push_back(*borrowedCard_);
            }
            borrowedCard_.reset();
            borrowedOwner_.reset();
            borrowedMulliganResponse_.reset();
        }
        for (int player = 0; player < 4; ++player) {
            if (*mulliganResponses_[player] &&
                selections_[player] != tsurutaHimekoCard) {
                std::vector<CardId>& hand = cardHands_[player];
                hand.erase(std::find(hand.begin(), hand.end(), *selections_[player]));
                cardDiscard_.push_back(*selections_[player]);
            }
            selections_[player].reset();
            mulliganResponses_[player].reset();
        }
        refillCards();
        if (pendingAdvance_->finished) {
            pendingAdvance_.reset();
            cardPhase_ = CardPhase::None;
            validateCards();
            finish();
            return;
        }
        startNextHand(*pendingAdvance_);
        pendingAdvance_.reset();
        cardPhase_ = CardPhase::Select;
        validateCards();
    }

    void Match::finish() {
        const GameState& state = game_.state();
        std::array<int, 4> scores = scoresOf(state);
        std::array<int, 4> ranking = rankedPlayers(scores);
        finalRiichiPotAward_ = state.riichiPot;
        finalCardBetPotAward_ = state.cardBetPot;
        scores[ranking[0]] += finalRiichiPotAward_ + finalCardBetPotAward_;
        for (int rank = 0; rank < 4; ++rank) {
            int player = ranking[rank];
            int placementScore = scores[player] + rules_.uma[rank];
            if (rank == 0) {
                placementScore += rules_.oka;
            }
            standings_.push_back({player, rank + 1, scores[player], placementScore});
        }
        finished_ = true;
    }

    void Match::startNextHand(const MatchAdvance& advance) {
        const GameState& settled = *lastCompletedHand_;
        Game fresh(nextSeed(), rules_.mode, advance.nextDealer);
        GameState next = fresh.state();
        next.startingScore = rules_.startingScore;
        for (int player = 0; player < 4; ++player) {
            next.players[player].score = settled.players[player].score;
            next.players[player].name = settled.players[player].name;
            next.kuroDoraLost[player] = settled.kuroDoraLost[player];
            next.mayaLeftHandUsed[player] = settled.mayaLeftHandUsed[player];
            next.nellyPreviousDealIn[player] = rules_.mode == GameMode::Saki && std::any_of(
                settled.wins.begin(), settled.wins.end(),
                [player](const WinOutcome& win) {
                    return !win.tsumo && win.source == player;
                });
            next.hanadaZeroUsed[player] = settled.hanadaZeroUsed[player];
            next.ikedaInazumaUsed[player] = settled.ikedaInazumaUsed[player];
            next.hasWonHand[player] = settled.hasWonHand[player] ||
                (rules_.mode == GameMode::Saki &&
                 std::any_of(settled.wins.begin(), settled.wins.end(),
                             [player](const WinOutcome& win) {
                                 return win.winner == player;
                             }));
            if (hitomiRevealPlayer_ == player && hitomiNextValue_) {
                next.hitomiPriorN[player] = hitomiNextValue_->total;
                next.hitomiPriorPayments[player] = hitomiNextValue_->payments;
            }
        }
        hitomiRevealPlayer_.reset();
        hitomiNextValue_.reset();
        next.dealer = advance.nextDealer;
        next.currentPlayer = advance.nextDealer;
        next.roundWind = advance.nextRoundWind;
        next.honbaCount = advance.nextHonba;
        next.riichiPot = settled.riichiPot;
        next.cardBetPot = settled.cardBetPot;
        game_ = game_.withState(std::move(next));
    }

    void Match::completeHand() {
        const GameState& settled = game_.state();
        MatchAdvance advance = decideMatchAdvance(rules_, settled);
        lastCompletedHand_ = settled;
        settlements_.push_back(*settled.roundSettlement);
        if (rules_.mode != GameMode::Saki) {
            if (advance.finished) {
                finish();
                return;
            }
            if (rules_.pauseBetweenHands) {
                pendingAdvance_ = advance;
                return;
            }
            startNextHand(advance);
            return;
        }
        pendingAdvance_ = advance;
        cardPhase_ = CardPhase::Mulligan;
        for (const WinOutcome& win : settled.wins) {
            std::optional<CardId> active = settled.activeCards[win.winner];
            for (int owner = 0; owner < 4; ++owner) {
                if (selections_[owner] == active) {
                    mulliganResponses_[owner] = true;
                    if (active == yumenoMahoCard && borrowedCard_) {
                        borrowedMulliganResponse_ = true;
                    }
                    break;
                }
            }
            bool mairu = effectiveCard(settled, win.winner) == shirouzuMairuCard &&
                         !cardSuppressed(settled, win.winner);
            if (mairu && win.score.eligible) {
                himekoOfferHan_[win.winner] = 2 * win.score.han;
            }
        }
        for (int seat = 0; seat < 4; ++seat) {
            if (selections_[seat] == tsurutaHimekoCard) {
                mulliganResponses_[seat] = true;
            }
        }
        validateCards();
    }

    void Match::apply(Command command) {
        if (finished_) {
            throw std::logic_error("Match has ended");
        }
        if (cardPhase_ != CardPhase::None) {
            throw std::logic_error("Resolve Saki card choices before play");
        }
        game_.apply(std::move(command));
        if (game_.state().phase == Phase::Ended) {
            beginHitomiReveal();
        } else {
            prepareBorrow();
        }
    }

    void Match::advanceAfterHand() {
        if (!awaitingAdvance() || game_.state().phase != Phase::Ended) {
            throw std::logic_error("No hand is waiting to advance");
        }
        startNextHand(*pendingAdvance_);
        pendingAdvance_.reset();
    }
} // namespace riichi
