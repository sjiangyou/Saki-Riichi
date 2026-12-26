#pragma once
#include "Game.h"

namespace riichi {
    struct TileFace {
        int type;
        std::optional<bool> red;
    };
    struct TileView {
        std::optional<TileFace> face;
        bool faceDown = false;
        std::optional<int> closedChiiSourceOffset = std::nullopt;
        bool riichiDeclaration = false;
        std::optional<bool> tsumogiri = std::nullopt;
    };
    struct MeldView {
        MeldKind kind;
        bool concealed;
        std::vector<TileFace> tiles;
        std::optional<int> sourcePlayer;
        std::optional<int> sourceOffset;
        std::optional<size_t> calledIndex;
        bool addedKan = false;
    };
    struct SeatView {
        int score;
        bool riichi;
        std::optional<bool> furiten;
        bool tenpaiDeclared = false;
        std::optional<int> saeTarget;
        bool deadHand;
        bool retired = false;
        bool leftHandPlay = false;
        std::vector<std::string> ryuukaDeclaredYaku;
        std::vector<TileView> hand;
        // Present only to the owner; maps display order to authoritative concealed order.
        std::vector<size_t> displayToConcealedIndex;
        std::optional<size_t> drawnIndex;
        std::vector<TileView> pond;
        std::vector<MeldView> melds;
        std::vector<TileFace> kita;
    };
    struct ReactionView {
        int sourcePlayer;
        ReactionKind kind;
        std::optional<TileFace> tile;
        bool awaitingYourResponse;
        std::vector<TileFace> offeredTiles;
        bool pendingRiichi = false;
    };
    struct ChoiceView {
        TimingPoint point;
        std::vector<std::string> options;
    };
    struct PreventionView {
        PreventionKind kind;
        int proposedPlayer;
    };
    struct FunakuboView {
        int owner;
        int first;
        int second;
        bool canDecline;
        bool canSelect;
        std::array<bool, 4> confirmed{};
    };
    struct WallPeek {
        WallZone zone;
        size_t index;
        TileFace tile;
    };
    struct SetAsideView {
        int owner;
        TileView tile;
    };
    struct GameView {
        int viewer;
        Phase phase;
        EndReason endReason;
        int currentPlayer;
        bool turnIsExtra;
        std::array<int, 4> extraTurnsTaken;
        int dealer;
        int roundWind;
        int honbaCount;
        int riichiPot;
        int cardBetPot;
        std::array<SeatView, 4> seats;
        size_t liveWallCount;
        size_t replacementCount;
        std::vector<TileFace> doraIndicators;
        std::vector<TileFace> uraIndicators;
        std::vector<WallPeek> knownWallTiles;
        std::vector<SetAsideView> setAside;
        std::optional<ReactionView> reaction;
        std::optional<ChoiceView> choice;
        bool canShowTenpai = false;
        std::optional<DuelState> duel;
        std::optional<PreventionView> prevention;
        std::optional<FunakuboView> funakubo;
        std::optional<int> tokiArrangingPlayer;
        std::optional<int> activeWallOwner;
    };

    // Read-only projection. The server must derive viewer from an authenticated seat.
    GameView viewFor(const GameState& state, int viewer,
                     const ScoringRules& scoringRules = {});
    void refreshCardVisibility(GameState& state);
    void revealTileTo(GameState& state, TileId tile, int viewer);
    void hideTileFrom(GameState& state, TileId tile, int viewer);
    void clearTileVisibilityFor(GameState& state, TileId tile, int viewer);
    void revealHandTo(GameState& state, int owner, int viewer);
    void hideHandFrom(GameState& state, int owner, int viewer);
} // namespace riichi
