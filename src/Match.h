#pragma once

#include "View.h"
#include <array>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

namespace riichi {
    struct MatchRules {
        int startingScore = 25000;
        bool bankruptcy = true;
        bool extension = true;
        int extensionTarget = 5000;
        bool agariyame = true;
        std::array<int, 4> uma{};
        int oka = 0;
        GameMode mode = GameMode::Ordinary;
        bool pauseBetweenHands = false;
    };

    struct MatchStanding {
        int player;
        int rank;
        int rawScore;
        int placementScore;
    };

    struct MatchAdvance {
        bool finished = false;
        int nextDealer = 0;
        int nextRoundWind = 27;
        int nextHonba = 0;
    };

    // Uses the settled hand as input. Current ordinary simultaneous ron winners
    // all belong to the first winning group (group zero).
    MatchAdvance decideMatchAdvance(const MatchRules& rules, const GameState& settled);

    enum class CardPhase { None, Select, Borrow, Mulligan, HitomiReveal };

    struct MatchView {
        GameView game;
        CardPhase cardPhase;
        std::vector<CardId> yourCards;
        std::optional<CardId> yourSelection;
        std::array<size_t, 4> cardCounts{};
        std::array<std::optional<CardId>, 4> playedCards{};
        std::array<std::optional<CardId>, 4> effectivePlayedCards{};
        std::vector<CardId> borrowedCandidates;
        std::optional<CardId> yourMulliganCard;
        bool awaitingYourCardResponse = false;
        bool canMulliganYuuki = false;
        bool canMulliganHitomi = false;
    };

    class Match {
        MatchRules rules_;
        std::uint32_t seed_;
        std::uint64_t handsStarted_ = 0;
        Game game_;
        bool finished_ = false;
        std::vector<RoundSettlement> settlements_;
        std::optional<GameState> lastCompletedHand_;
        std::vector<MatchStanding> standings_;
        int finalRiichiPotAward_ = 0;
        int finalCardBetPotAward_ = 0;
        CardPhase cardPhase_ = CardPhase::None;
        std::array<std::vector<CardId>, 4> cardHands_;
        std::array<std::optional<CardId>, 4> selections_{};
        std::array<std::optional<bool>, 4> mulliganResponses_{};
        std::optional<bool> borrowedMulliganResponse_;
        std::optional<CardId> borrowedCard_;
        std::optional<int> borrowedOwner_;
        std::optional<int> borrowingPlayer_;
        std::array<std::optional<CardId>, 3> borrowCandidates_{};
        std::array<int, 3> borrowCandidateOwners_{};
        std::array<int, 4> himekoOfferHan_{};
        std::vector<CardId> cardDeck_;
        std::vector<CardId> cardDiscard_;
        std::mt19937 cardRng_;
        std::optional<MatchAdvance> pendingAdvance_;
        std::optional<int> hitomiRevealPlayer_;
        std::optional<HitomiValue> hitomiNextValue_;

        std::uint32_t nextSeed();
        CardId drawCard();
        void dealCards();
        void refillCards();
        void startNextHand(const MatchAdvance& advance);
        void finishMulligans();
        void validateCards() const;
        void finish();
        void completeHand();
        void beginHitomiReveal();
        void prepareBorrow();

    public:
        explicit Match(std::uint32_t seed = 0, MatchRules rules = {});
        // An initial hand may be supplied for deterministic transition tests.
        explicit Match(Game initialHand, std::uint32_t seed, MatchRules rules = {});

        const Game& game() const {
            return game_;
        }
        const MatchRules& rules() const {
            return rules_;
        }
        bool finished() const {
            return finished_;
        }
        bool awaitingAdvance() const {
            return rules_.pauseBetweenHands && pendingAdvance_.has_value() &&
                   rules_.mode == GameMode::Ordinary;
        }
        const std::vector<RoundSettlement>& settlements() const {
            return settlements_;
        }
        const std::optional<GameState>& lastCompletedHand() const {
            return lastCompletedHand_;
        }
        const std::vector<MatchStanding>& standings() const {
            return standings_;
        }
        int finalRiichiPotAward() const {
            return finalRiichiPotAward_;
        }
        int finalCardBetPotAward() const {
            return finalCardBetPotAward_;
        }
        CardPhase cardPhase() const {
            return cardPhase_;
        }
        size_t cardDeckSize() const {
            return cardDeck_.size();
        }
        size_t cardDiscardSize() const {
            return cardDiscard_.size();
        }
        MatchView viewFor(int viewer) const;
        void chooseCard(int player, CardId card);
        void mulliganYuuki(int player);
        void mulliganHitomi(int player);
        void decideHitomiReveal(int player, bool show);
        void chooseBorrowedCard(int player, CardId card);
        void decideMulligan(int player, bool mulligan);
        void apply(Command command);
        void advanceAfterHand();
    };
} // namespace riichi
