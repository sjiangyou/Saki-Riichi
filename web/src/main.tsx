import { useCallback, useEffect, useRef, useState } from "react";
import { createRoot } from "react-dom/client";
import "./style.css";
import { arrangeHand, arrangeMeld, doraType, meldPresentation, tileImagePath } from "./tiles";
import type { Face, Meld, Tile } from "./tiles";
import { displayYakuName, parseYakuDisplay } from "./yaku";
import yakuDisplayText from "../resources/yaku-display.txt?raw";

type Seat = {
    name: string;
    score: number;
    riichi: boolean;
    furiten: boolean | null;
    drawnIndex: number | null;
    hand: Tile[];
    pond: Tile[];
    melds: Meld[];
};
type WaitPreview = { type: number; unseen: number; noYaku: boolean };
type Offer = { id: number; kind: string; label: string; tileIndex: number;
    waits?: WaitPreview[]; furiten?: boolean };
type Automation = { autoWin: boolean; autoDeclineCalls: boolean };
type Winner = {
    seat: number; source: number; tsumo: boolean; han: number; fu: number;
    yakuman: number; winningTile: Face;
    yaku: { name: string; han: number; yakuman: number }[];
    dora: number; ura: number; red: number; ability: number;
    riichiAward: number; cardAward: number;
};
type Lobby = { protocolVersion: number; stage: "lobby"; host: boolean;
    canStart: boolean; players: string[] };
type Snapshot = {
    protocolVersion: number;
    version: number;
    seat: number;
    finished: boolean;
    automation: Automation;
    resultPending: boolean;
    resultConfirmed: boolean[];
    game: {
        phase: string;
        currentPlayer: number;
        dealer: number;
        roundWind: number;
        handNumber: number;
        honba: number;
        riichiPot: number;
        liveWallCount: number;
        dora: Face[];
        uraIndicators: Face[];
        seats: Seat[];
        reaction: { sourcePlayer: number; tile: Face | null; pendingRiichi: boolean } | null;
    };
    actions: Offer[];
    lastHand: {
        reason: string;
        winners: Winner[];
        payments: { from: number; to: number; points: number }[];
        tenpai: boolean[] | null;
        waits: number[][] | null;
        scoreChanges: number[];
        scores: number[];
        finalRiichiPotAward: number;
    } | null;
    standings: { seat: number; rank: number; score: number }[];
};

const seatNames = ["East", "South", "West", "North"];
const suitNames = ["Man", "Pin", "Sou"];
const honorNames = ["East", "South", "West", "North", "White", "Green", "Red"];
const yakuDisplay = parseYakuDisplay(yakuDisplayText);

function faceName(face: Face | null): string {
    if (!face) return "Hidden";
    if (face.type < 27) {
        return `${face.type % 9 + 1} ${suitNames[Math.floor(face.type / 9)]}`;
    }
    return honorNames[face.type - 27] ?? "Unknown";
}

function TileView({ tile, onClick, onPreview, onPreviewEnd, drawn, actionLabel, highlighted, dimmed,
    riichiDeclaration, description }: {
    tile: Tile;
    onClick?: () => void;
    onPreview?: () => void;
    onPreviewEnd?: () => void;
    drawn?: boolean;
    actionLabel?: string;
    highlighted?: boolean;
    dimmed?: boolean;
    riichiDeclaration?: boolean;
    description?: string;
}) {
    const title = description ?? `${faceName(tile.face)}${tile.faceDown ? " · face down" : ""}${
        riichiDeclaration ? " · Riichi declaration" : ""}${
        tile.tsumogiri === null || tile.tsumogiri === undefined ? "" :
            tile.tsumogiri ? " · Tsumogiri" : " · Tedashi"}`;
    const className = ["tile", tile.faceDown ? "tile-facedown" : "",
        drawn ? "tile-drawn" : "", onClick ? "tile-clickable" : "",
        highlighted ? "tile-riichi-eligible" : "", dimmed ? "tile-riichi-muted" : "",
        riichiDeclaration ? "tile-riichi-declaration" : "",
        tile.tsumogiri === true ? "tile-tsumogiri" : ""
    ].filter(Boolean).join(" ");
    const image = <img src={tileImagePath(tile.face)} alt="" draggable={false} />;
    return onClick ? (
        <button type="button" className={className} title={actionLabel ?? `Discard ${title}`}
            aria-label={actionLabel ?? `Discard ${title}`} onClick={onClick}
            onMouseEnter={onPreview}
            onMouseLeave={(event) => {
                if (!event.currentTarget.matches(":focus")) onPreviewEnd?.();
            }}
            onFocus={onPreview}
            onBlur={(event) => {
                if (!event.currentTarget.matches(":hover")) onPreviewEnd?.();
            }}>
            {image}
        </button>
    ) : <span className={className} title={title} role="img" aria-label={title}>{image}</span>;
}

function MeldView({ meld }: { meld: Meld }) {
    const presentation = meldPresentation(meld);
    const slots = arrangeMeld(meld);
    return <div className={`meld meld-${presentation}`} title={presentation}
        role="img" aria-label={`${presentation} of ${meld.tiles.map(faceName).join(", ")}`}>
        {slots.map((slot, index) => <span key={index} className={[
            "call-slot", slot.sideways ? "call-sideways" : "",
            slot.stackedFace ? "call-stacked" : ""
        ].filter(Boolean).join(" ")}>
            <img className={slot.sideways ? "call-rotated" : ""}
                src={tileImagePath(slot.face)} alt="" draggable={false} />
            {slot.stackedFace && <img className="call-rotated call-top"
                src={tileImagePath(slot.stackedFace)} alt="" draggable={false} />}
        </span>)}
    </div>;
}

const resultNames: Record<string, string> = {
    win: "Win", exhaustiveDraw: "Exhaustive draw", fourRiichi: "Four Riichi",
    fourKans: "Four Kans", nineTerminals: "Nine terminals", fourWinds: "Four Winds"
};

function AutomationControls({ automation, busy, onToggle }: {
    automation: Automation; busy: boolean;
    onToggle: (setting: keyof Automation) => void;
}) {
    return <div className="automation-controls" aria-label="Automatic actions">
        <button type="button" aria-pressed={automation.autoWin} disabled={busy}
            onClick={() => onToggle("autoWin")}>Auto-win: {
                automation.autoWin ? "On" : "Off"}</button>
        <button type="button" aria-pressed={automation.autoDeclineCalls} disabled={busy}
            onClick={() => onToggle("autoDeclineCalls")}>Auto-decline calls: {
                automation.autoDeclineCalls ? "On" : "Off"}</button>
    </div>;
}

function ResultScreen({ snapshot, tableCode, send, toggleAutomation, busy, error, leave }: {
    snapshot: Snapshot; tableCode: string; send: (offer: Offer) => void;
    toggleAutomation: (setting: keyof Automation) => void;
    busy: boolean; error: string; leave: () => void;
}) {
    const result = snapshot.lastHand!;
    const confirmation = snapshot.actions.find((offer) => offer.kind === "confirmResult");
    const confirmedCount = snapshot.resultConfirmed.filter(Boolean).length;
    return <main className="app-shell">
        <header className="topbar">
            <div className="wordmark"><span>咲</span><div><strong>Saki Riichi</strong>
                <small>Table {tableCode}</small></div></div>
            <div className="topbar-actions">
                <AutomationControls automation={snapshot.automation} busy={busy}
                    onToggle={toggleAutomation} />
                <button className="seat-switch" type="button" onClick={leave}>Leave table</button>
            </div>
        </header>
        <div className="result-wrap"><section className="result-panel" aria-label="Hand result">
            <p className="eyebrow">{seatNames[snapshot.game.roundWind - 27] ?? "Extra"} {
                snapshot.game.handNumber} · Honba {snapshot.game.honba}</p>
            <h1>{resultNames[result.reason] ?? "Hand complete"}</h1>
            {result.winners.length > 0 && <div className="result-indicators">
                <div className="result-indicator-row">
                    <strong>Dora indicators</strong>
                    <div className="result-indicator-tiles">{snapshot.game.dora.map(
                        (face, index) => <TileView key={index}
                            tile={{ face, faceDown: false }}
                            description={`Dora indicator: ${faceName(face)}; dora: ${
                                faceName({ type: doraType(face.type), red: false })}`} />)}</div>
                </div>
                <div className="result-indicator-row">
                    <strong>Ura dora indicators</strong>
                    {snapshot.game.uraIndicators.length > 0 ?
                        <div className="result-indicator-tiles">{
                            snapshot.game.uraIndicators.map((face, index) => <TileView
                                key={index} tile={{ face, faceDown: false }}
                                description={`Ura dora indicator: ${faceName(face)}; ura dora: ${
                                    faceName({ type: doraType(face.type), red: false })}`} />)}
                        </div> : <span>None revealed</span>}
                </div>
            </div>}
            {result.winners.length > 0 ? <div className="result-winners">
                {result.winners.map((win, index) => {
                    const player = snapshot.game.seats[win.seat];
                    const concealed = arrangeHand(player.hand, null).map(({ tile }) => tile);
                    if (win.tsumo) {
                        const remove = concealed.findIndex((tile) =>
                            tile.face?.type === win.winningTile.type &&
                            tile.face?.red === win.winningTile.red);
                        if (remove >= 0) concealed.splice(remove, 1);
                    }
                    return <article className="winner-card" key={`${win.seat}-${index}`}>
                        <div className="winner-heading"><h2>{player.name}</h2>
                            <strong>{win.tsumo ? "Tsumo" : `Ron from ${
                                snapshot.game.seats[win.source].name}`}</strong></div>
                        <div className="result-hand">
                            <div className="result-tiles" aria-label="Winning hand">{
                                concealed.map((tile, tileIndex) => <TileView key={tileIndex} tile={tile} />)}
                                <span className="result-winning-tile"><TileView tile={{
                                    face: win.winningTile, faceDown: false }} />
                                    <small>Winning tile</small></span>
                            </div>
                            {player.melds.length > 0 && <div className="result-melds">{
                                player.melds.map((meld, meldIndex) => <MeldView
                                    key={meldIndex} meld={meld} />)}</div>}
                        </div>
                        <div className="result-score-title">{win.yakuman > 0 ?
                            `${win.yakuman} yakuman` : `${win.han} han · ${win.fu} fu`}</div>
                        <ul className="result-yaku">{win.yaku.map((yaku, yakuIndex) =>
                            <li key={yakuIndex}><span className="result-yaku-name">{
                                displayYakuName(yaku.name, yakuDisplay)}</span><strong>{
                                yaku.yakuman > 0 ? `${yaku.yakuman} yakuman` : `${yaku.han} han`
                            }</strong></li>)}
                            {[["Dora", win.dora], ["Ura dora", win.ura],
                                ["Aka dora", win.red]].map(([name, count]) => <li key={name}>
                                    <span className="result-yaku-name">{
                                        displayYakuName(String(name), yakuDisplay)}</span>
                                    <strong>{count} han</strong></li>)}
                            {win.ability > 0 && <li><span>Ability</span>
                                <strong>{win.ability} han</strong></li>}
                        </ul>
                        {(win.riichiAward > 0 || win.cardAward > 0) &&
                            <p className="result-awards">{win.riichiAward > 0 &&
                                `Riichi pot +${win.riichiAward.toLocaleString()}`}{
                                win.riichiAward > 0 && win.cardAward > 0 ? " · " : ""}{
                                win.cardAward > 0 && `Card pot +${win.cardAward.toLocaleString()}`}</p>}
                    </article>;
                })}
            </div> : result.tenpai && <div className="result-draw-grid">{
                result.tenpai.map((ready, seat) => {
                    const player = snapshot.game.seats[seat];
                    return <article className="draw-seat-card" key={seat}>
                        <div className="draw-seat-heading"><h2>{player.name}</h2>
                            <strong>{ready ? "Tenpai" : "Noten"}</strong></div>
                        {ready && <>
                            <div className="result-hand">
                                <div className="result-tiles" aria-label={`${player.name} shown hand`}>{
                                    arrangeHand(player.hand, null).map(({ tile }, index) =>
                                        <TileView tile={tile} key={index} />)}</div>
                                {player.melds.length > 0 && <div className="result-melds">{
                                    player.melds.map((meld, index) => <MeldView
                                        meld={meld} key={index} />)}</div>}
                            </div>
                            <div className="result-waits"><strong>Waits</strong>
                                <div className="result-wait-tiles" aria-label={`${player.name} waits`}>{
                                    (result.waits?.[seat] ?? []).map((type) => <TileView
                                        key={type} tile={{ face: { type, red: false },
                                            faceDown: false }} />)}</div>
                            </div>
                        </>}
                    </article>;
                })}
            </div>}
            {result.payments.length > 0 && <section className="result-payments">
                <h2>Payments</h2><div>{result.payments.map((payment, index) =>
                    <span key={index}>{snapshot.game.seats[payment.from].name} → {
                        snapshot.game.seats[payment.to].name}: {
                        payment.points.toLocaleString()}</span>)}</div>
            </section>}
            <section className="result-standings"><h2>{snapshot.finished ?
                "Final standings" : "Scores after this hand"}</h2>
                <div>{(snapshot.finished ? snapshot.standings.map((standing) => standing.seat) :
                    [0, 1, 2, 3]).map((seat) => <div key={seat}>
                    <span>{snapshot.finished ? `${snapshot.standings.find((item) =>
                        item.seat === seat)?.rank}. ` : ""}{snapshot.game.seats[seat].name}</span>
                    <strong>{result.scores[seat].toLocaleString()} <small>{
                        result.scoreChanges[seat] > 0 ? "+" : ""}{
                        result.scoreChanges[seat].toLocaleString()}</small></strong>
                </div>)}</div>
                {result.finalRiichiPotAward > 0 && <p className="result-awards">
                    Unclaimed Riichi pot of {result.finalRiichiPotAward.toLocaleString()} awarded
                    to the first place player at match end.</p>}
            </section>
            {snapshot.resultPending && <div className="result-confirm">
                <p>{confirmedCount}/4 players confirmed</p>
                <div className="confirm-players">{snapshot.game.seats.map((player, seat) =>
                    <span key={seat} className={snapshot.resultConfirmed[seat] ?
                        "confirmed" : ""}>{player.name}: {
                        snapshot.resultConfirmed[seat] ? "Confirmed" : "Waiting"}</span>)}</div>
                {confirmation ? <button type="button" disabled={busy}
                    onClick={() => void send(confirmation)}>Confirm result</button> :
                    <p>Waiting for the other players.</p>}
            </div>}
            {error && <p className="error" role="alert">{error}</p>}
        </section></div>
    </main>;
}

function SeatArea({ snapshot, seat, position, send, busy, riichiMode, onPreview }: {
    snapshot: Snapshot;
    seat: number;
    position: string;
    send: (offer: Offer) => void;
    busy: boolean;
    riichiMode: boolean;
    onPreview: (offer: Offer | null) => void;
}) {
    const player = snapshot.game.seats[seat];
    const self = seat === snapshot.seat;
    const pendingRiichi = snapshot.game.reaction?.pendingRiichi &&
        snapshot.game.reaction.sourcePlayer === seat;
    const discards = new Map(snapshot.actions.filter((offer) => offer.kind === "discard")
        .map((offer) => [offer.tileIndex, offer]));
    const riichiDiscards = new Map(snapshot.actions.filter((offer) => offer.kind === "riichi")
        .map((offer) => [offer.tileIndex, offer]));
    const displayedHand = self ? arrangeHand(player.hand, player.drawnIndex)
        : player.hand.map((tile, originalIndex) => ({ tile, originalIndex }));
    return <section className={`seat-area seat-${position} ${snapshot.game.currentPlayer === seat ? "seat-active" : ""}`}>
        <div className="seat-heading">
            <span className="seat-badge">{seatNames[(seat - snapshot.game.dealer + 4) % 4]}</span>
            <strong>{player.name || `Player ${seat + 1}`}{self ? " · You" : ""}</strong>
            <span className="seat-score">{player.score.toLocaleString()}</span>
            {player.riichi && <span className="riichi-badge">Riichi</span>}
            {pendingRiichi && <span className="riichi-badge riichi-pending">Riichi declared</span>}
            {self && player.furiten && <span className="furiten-badge">Furiten</span>}
        </div>
        <div className="seat-river">
            <div className="pond" aria-label={`Player ${seat + 1} pond`}>
                {player.pond.length === 0 && <span className="empty-pond">No discards</span>}
                {player.pond.map((tile, index) => <TileView key={index} tile={tile}
                    riichiDeclaration={tile.riichiDeclaration ||
                        (!!pendingRiichi && index === player.pond.length - 1)} />)}
            </div>
            <div className="seat-meld-column">
                {player.riichi && <img className="riichi-stick" src="/calls/riichi_stick.png"
                    alt="Riichi stick" />}
                {player.melds.length > 0 && <div className="melds">
                    {player.melds.map((meld, index) => <MeldView meld={meld} key={index} />)}
                </div>}
            </div>
        </div>
        <div className={`hand ${self ? "own-hand" : ""}`} aria-label={`Player ${seat + 1} hand`}>
            {displayedHand.map(({ tile, originalIndex }) => {
                const selected = self ? (riichiMode ? riichiDiscards : discards).get(originalIndex)
                    : undefined;
                return <TileView key={originalIndex} tile={tile}
                    drawn={player.drawnIndex === originalIndex}
                    highlighted={self && riichiMode && !!selected}
                    dimmed={self && riichiMode && !selected}
                    actionLabel={riichiMode ? `Riichi: discard ${faceName(tile.face)}` : undefined}
                    onClick={selected && !busy ? () => send(selected) : undefined}
                    onPreview={selected && !busy ? () => onPreview(selected) : undefined}
                    onPreviewEnd={selected ? () => onPreview(null) : undefined} />;
            })}
        </div>
    </section>;
}

function statusText(snapshot: Snapshot): string {
    if (snapshot.finished) return "Match complete";
    if (snapshot.actions.length > 0) {
        if (snapshot.game.phase === "reaction") return "Your reaction";
        if (snapshot.game.phase === "drawReveal") return "Choose whether to show tenpai";
        return "Your turn";
    }
    if (snapshot.game.phase === "reaction") return "Waiting for reactions";
    if (snapshot.game.phase === "drawReveal") return "Waiting for tenpai declarations";
    return `Waiting for ${snapshot.game.seats[snapshot.game.currentPlayer].name ||
        `Player ${snapshot.game.currentPlayer + 1}`}`;
}

function riichiUnavailableReason(snapshot: Snapshot): string {
    const player = snapshot.game.seats[snapshot.seat];
    if (player.riichi) return "Already in riichi.";
    if (player.melds.some((meld) => !meld.concealed)) return "Riichi requires a closed hand.";
    if (player.score < 1000) return "At least 1,000 points are required.";
    if (snapshot.game.liveWallCount < 4) return "At least four live-wall tiles must remain.";
    return "The server found no eligible Riichi discard this turn.";
}

function App() {
    const [token, setToken] = useState(() => sessionStorage.getItem("saki-player-token") ?? "");
    const [tableCode, setTableCode] = useState(() => sessionStorage.getItem("saki-table-code") ?? "");
    const [playerName, setPlayerName] = useState(() => sessionStorage.getItem("saki-player-name") ?? "");
    const [entryCode, setEntryCode] = useState("");
    const [entryName, setEntryName] = useState("");
    const [lobby, setLobby] = useState<Lobby | null>(null);
    const [snapshot, setSnapshot] = useState<Snapshot | null>(null);
    const [error, setError] = useState("");
    const [busy, setBusy] = useState(false);
    const [riichiSelectionVersion, setRiichiSelectionVersion] = useState<number | null>(null);
    const [previewChoice, setPreviewChoice] = useState<{
        version: number; id: number; kind: string } | null>(null);
    const busyRef = useRef(false);

    const acceptState = useCallback((result: Lobby | Snapshot) => {
        if (result.protocolVersion !== 1) throw new Error("Unsupported server protocol");
        if ("stage" in result) {
            setLobby(result);
        } else {
            setLobby(null);
            setSnapshot((previous) => !previous || result.version >= previous.version
                ? result : previous);
        }
    }, []);

    const load = useCallback(async (seatCode: string) => {
        if (!seatCode || busyRef.current) return;
        try {
            const response = await fetch("/api/state", {
                headers: { "X-Seat-Code": seatCode }, cache: "no-store"
            });
            const result = await response.json();
            if (!response.ok) throw new Error(result.error ?? "Unable to load match");
            acceptState(result as Lobby | Snapshot);
            setError("");
        } catch (caught) {
            setError(caught instanceof Error ? caught.message : "Unable to load match");
        }
    }, [acceptState]);

    useEffect(() => {
        if (!token) return;
        let active = true;
        let connected = false;
        let connecting = false;
        const reconnect = async () => {
            if (connecting) return;
            connecting = true;
            try {
                const response = await fetch("/api/reconnect", {
                    method: "POST", headers: { "X-Seat-Code": token }, cache: "no-store"
                });
                const result = await response.json();
                if (!response.ok) throw new Error(result.error ?? "Unable to reconnect");
                if (!active) return;
                acceptState(result as Lobby | Snapshot);
                connected = true;
                setError("");
            } catch (caught) {
                if (active) setError(caught instanceof Error ? caught.message :
                    "Unable to reconnect");
            } finally {
                connecting = false;
            }
        };
        void reconnect();
        const interval = window.setInterval(() => {
            if (connected) void load(token);
            else void reconnect();
        }, 1500);
        return () => {
            active = false;
            window.clearInterval(interval);
        };
    }, [token, load, acceptState]);

    const send = async (offer: Offer) => {
        if (!snapshot || busyRef.current) return;
        setPreviewChoice(null);
        busyRef.current = true;
        setBusy(true);
        setError("");
        try {
            const body = new URLSearchParams({
                version: String(snapshot.version),
                requestId: crypto.randomUUID(),
                actionId: String(offer.id)
            });
            const response = await fetch("/api/action", {
                method: "POST",
                headers: { "X-Seat-Code": token,
                    "Content-Type": "application/x-www-form-urlencoded" },
                body
            });
            const result = await response.json();
            if (!response.ok) throw new Error(result.error ?? "Action failed");
            setSnapshot(result as Snapshot);
        } catch (caught) {
            setError(caught instanceof Error ? caught.message : "Action failed");
            busyRef.current = false;
            await load(token);
        } finally {
            busyRef.current = false;
            setBusy(false);
        }
    };

    const toggleAutomation = async (setting: keyof Automation) => {
        if (!snapshot || busyRef.current) return;
        busyRef.current = true;
        setBusy(true);
        setError("");
        try {
            const next = { ...snapshot.automation,
                [setting]: !snapshot.automation[setting] };
            const response = await fetch("/api/automation", {
                method: "POST",
                headers: { "X-Seat-Code": token,
                    "Content-Type": "application/x-www-form-urlencoded" },
                body: new URLSearchParams({
                    autoWin: String(next.autoWin),
                    autoDeclineCalls: String(next.autoDeclineCalls)
                })
            });
            const result = await response.json();
            if (!response.ok) throw new Error(result.error ?? "Unable to update settings");
            setSnapshot(result as Snapshot);
        } catch (caught) {
            setError(caught instanceof Error ? caught.message : "Unable to update settings");
            busyRef.current = false;
            await load(token);
        } finally {
            busyRef.current = false;
            setBusy(false);
        }
    };

    const leave = () => {
        sessionStorage.removeItem("saki-player-token");
        sessionStorage.removeItem("saki-table-code");
        sessionStorage.removeItem("saki-player-name");
        setToken("");
        setTableCode("");
        setPlayerName("");
        setLobby(null);
        setSnapshot(null);
        setRiichiSelectionVersion(null);
        setPreviewChoice(null);
        setError("");
    };

    if (!token || (!snapshot && !lobby)) {
        return <main className="entry-screen">
            <div className="entry-card">
                <div className="brand-mark">咲</div>
                <p className="eyebrow">Local multiplayer</p>
                <h1>Saki Riichi</h1>
                <p>{token ? "Connecting to your table…" :
                    "Enter your name and the table code agreed with your friends. The first player creates the table."}</p>
                {!token && <form onSubmit={async (event) => {
                    event.preventDefault();
                    if (busy) return;
                    const nextCode = entryCode.trim().toLowerCase();
                    const nextName = entryName.trim();
                    setBusy(true);
                    setError("");
                    try {
                        const savedKey = `saki-player:${nextCode}:${nextName.toLowerCase()}`;
                        let nextToken = localStorage.getItem(savedKey) ?? "";
                        if (nextToken) {
                            const check = await fetch("/api/state", {
                                headers: { "X-Seat-Code": nextToken }, cache: "no-store"
                            });
                            if (!check.ok) {
                                localStorage.removeItem(savedKey);
                                nextToken = "";
                            }
                        }
                        if (!nextToken) {
                            const response = await fetch("/api/join", {
                                method: "POST",
                                headers: { "Content-Type": "application/x-www-form-urlencoded" },
                                body: new URLSearchParams({ tableCode: nextCode, name: nextName })
                            });
                            const result = await response.json();
                            if (!response.ok) throw new Error(result.error ?? "Unable to join table");
                            nextToken = result.token;
                            localStorage.setItem(savedKey, nextToken);
                        }
                        sessionStorage.setItem("saki-player-token", nextToken);
                        sessionStorage.setItem("saki-table-code", nextCode);
                        sessionStorage.setItem("saki-player-name", nextName);
                        setTableCode(nextCode);
                        setPlayerName(nextName);
                        setToken(nextToken);
                        setRiichiSelectionVersion(null);
                    } catch (caught) {
                        setError(caught instanceof Error ? caught.message : "Unable to join table");
                    } finally {
                        setBusy(false);
                    }
                }}>
                    <label htmlFor="player-name">Your shown name</label>
                    <input id="player-name" value={entryName}
                        onChange={(event) => setEntryName(event.target.value)}
                        maxLength={48} autoComplete="nickname" required />
                    <label htmlFor="table-code">Shared table code</label>
                    <input id="table-code" value={entryCode}
                        onChange={(event) => setEntryCode(event.target.value)}
                        minLength={4} maxLength={16} pattern="[A-Za-z0-9-]{4,16}"
                        autoComplete="off" spellCheck={false} required />
                    <button type="submit" disabled={busy}>Join table</button>
                </form>}
                {error && <p className="error" role="alert">{error}</p>}
                {token && <button className="link-button" type="button" onClick={leave}>
                    Use another table</button>}
            </div>
        </main>;
    }

    if (lobby && !snapshot) {
        return <main className="entry-screen"><div className="entry-card lobby-card">
            <div className="brand-mark">咲</div>
            <p className="eyebrow">Table {tableCode}</p>
            <h1>Waiting for players</h1>
            <p>Welcome, {playerName}. Your seat will be chosen at random when the match starts.</p>
            <ol className="lobby-players">{lobby.players.map((name, index) =>
                <li key={index}>{name}{index === 0 ? " · Host" : ""}</li>)}</ol>
            <p>{lobby.players.length}/4 players joined</p>
            {lobby.host ? <button className="lobby-start" type="button"
                disabled={!lobby.canStart || busy} onClick={async () => {
                    setBusy(true);
                    setError("");
                    try {
                        const response = await fetch("/api/start", {
                            method: "POST", headers: { "X-Seat-Code": token }
                        });
                        const result = await response.json();
                        if (!response.ok) throw new Error(result.error ?? "Unable to start table");
                        setLobby(null);
                        setSnapshot(result as Snapshot);
                    } catch (caught) {
                        setError(caught instanceof Error ? caught.message : "Unable to start table");
                    } finally {
                        setBusy(false);
                    }
                }}>Start match</button> : <p>The host starts the match after all four players join.</p>}
            {error && <p className="error" role="alert">{error}</p>}
            <button className="link-button" type="button" onClick={leave}>Leave table</button>
        </div></main>;
    }

    if (!snapshot) return null;

    if (snapshot.game.phase === "ended" && snapshot.lastHand) {
        return <ResultScreen snapshot={snapshot} tableCode={tableCode} send={send}
            toggleAutomation={toggleAutomation} busy={busy} error={error} leave={leave} />;
    }

    const seatAt = (offset: number) => (snapshot.seat + offset) % 4;
    const riichiOffers = snapshot.actions.filter((offer) => offer.kind === "riichi");
    const riichiMode = riichiSelectionVersion === snapshot.version;
    const yourDiscardTurn = snapshot.game.phase === "discard" &&
        snapshot.game.currentPlayer === snapshot.seat && !snapshot.finished;
    const secondary = snapshot.actions.filter((offer) =>
        offer.kind !== "discard" && offer.kind !== "riichi");
    const onPreview = (offer: Offer | null) => setPreviewChoice(offer ? {
        version: snapshot.version, id: offer.id, kind: offer.kind
    } : null);
    const preview = previewChoice?.version === snapshot.version ?
        snapshot.actions.find((offer) => offer.id === previewChoice.id &&
            offer.kind === previewChoice.kind &&
            offer.kind === (riichiMode ? "riichi" : "discard") &&
            offer.waits && offer.waits.length > 0) : undefined;
    return <main className="app-shell">
        <header className="topbar">
            <div className="wordmark"><span>咲</span><div><strong>Saki Riichi</strong><small>Table {tableCode} · {playerName}</small></div></div>
            <div className="topbar-actions">
                <AutomationControls automation={snapshot.automation} busy={busy}
                    onToggle={toggleAutomation} />
                <button className="seat-switch" type="button" onClick={leave}>Leave table</button>
            </div>
        </header>

        <div className="layout">
            <div className="table-wrap">
                <div className="table-felt">
                    <SeatArea snapshot={snapshot} seat={seatAt(2)} position="top" send={send}
                        busy={busy} riichiMode={false} onPreview={onPreview} />
                    <SeatArea snapshot={snapshot} seat={seatAt(3)} position="left" send={send}
                        busy={busy} riichiMode={false} onPreview={onPreview} />
                    <div className="table-center">
                        <div className="center-meta">
                            <span className="center-symbol">咲</span>
                            <strong>{seatNames[snapshot.game.roundWind - 27] ?? "Extra"} {
                                snapshot.game.handNumber} · Honba {snapshot.game.honba}</strong>
                            <span>{snapshot.game.liveWallCount} live wall · Riichi pot {
                                snapshot.game.riichiPot.toLocaleString()}</span>
                            <div className="dora-row">Dora indicator{
                                snapshot.game.dora.length === 1 ? "" : "s"}:
                                {snapshot.game.dora.map((face, index) => <TileView key={index}
                                    tile={{ face, faceDown: false }}
                                    description={`Dora indicator: ${face.red ? "Red " : ""}${faceName(face)}; dora: ${
                                        faceName({ type: doraType(face.type), red: false })}`} />)}
                            </div>
                        </div>
                        <section className="table-decision" aria-label="Decision">
                            <h2>{statusText(snapshot)}</h2>
                            {snapshot.game.phase === "drawReveal" && <p>{
                                snapshot.actions.some((offer) => offer.kind === "tenpai") ?
                                    "Show your hand to count as tenpai, or count as noten." :
                                    "The result appears after tenpai choices are complete."}</p>}
                            {snapshot.game.reaction?.pendingRiichi &&
                                <div className="riichi-announcement" role="status">
                                    <strong>{snapshot.game.reaction.sourcePlayer === snapshot.seat ?
                                        "You declared Riichi" :
                                        `${snapshot.game.seats[snapshot.game.reaction.sourcePlayer].name} declared Riichi`}</strong>
                                    <span>This is the Riichi declaration tile.</span>
                                </div>}
                            {snapshot.game.reaction && <div className="reaction-note">{
                                snapshot.game.seats[snapshot.game.reaction.sourcePlayer].name} offered <TileView
                                    tile={{ face: snapshot.game.reaction.tile, faceDown: false }} />
                                <span>{faceName(snapshot.game.reaction.tile)}</span></div>}
                            {yourDiscardTurn && <div className="riichi-control">
                                <button type="button" className="riichi-toggle"
                                    disabled={busy || riichiOffers.length === 0}
                                    onClick={() => {
                                        setPreviewChoice(null);
                                        setRiichiSelectionVersion(riichiMode ? null : snapshot.version);
                                    }}>
                                    {riichiMode ? "Cancel Riichi" : "Declare Riichi"}
                                </button>
                                <p>{riichiMode ? "Choose a highlighted tile." :
                                    riichiOffers.length > 0 ? `${riichiOffers.length} eligible discard${
                                        riichiOffers.length === 1 ? "" : "s"}.` :
                                        riichiUnavailableReason(snapshot)}</p>
                            </div>}
                            {preview && <div className="wait-preview" role="status" aria-live="polite">
                                <strong>{riichiMode ? "Riichi" : "Discard"} {faceName(
                                    snapshot.game.seats[snapshot.seat].hand[preview.tileIndex]?.face ?? null
                                )} · waits</strong>
                                <div className="wait-preview-list">{preview.waits?.map((wait) => {
                                    const face: Face = { type: wait.type, red: false };
                                    return <div className="wait-preview-item" key={wait.type}
                                        aria-label={`${faceName(face)}: ${wait.unseen} unseen${
                                            wait.noYaku ? ", no yaku" : ""}${
                                            preview.furiten ? ", furiten" : ""}`}>
                                        <TileView tile={{ face, faceDown: false }} />
                                        <span className="wait-count" title="Copies unseen from your view">
                                            {wait.unseen} left</span>
                                        {wait.noYaku && <span className="wait-badge">No Yaku</span>}
                                        {preview.furiten && <span className="wait-badge">Furiten</span>}
                                    </div>;
                                })}</div>
                            </div>}
                            {snapshot.finished ? <div className="final-standings">
                                {snapshot.standings.map((standing) => <span key={standing.seat}>
                                    {standing.rank}. {snapshot.game.seats[standing.seat].name} · {
                                        standing.score.toLocaleString()}</span>)}
                            </div> : secondary.length > 0 ? <div className="action-list">
                                {secondary.map((offer) => <button key={offer.id} type="button"
                                    disabled={busy} onClick={() => void send(offer)}>{offer.label}</button>)}
                            </div> : snapshot.actions.some((offer) => offer.kind === "discard") ?
                                <p className="action-hint">{riichiMode ?
                                    "Choose a highlighted tile for Riichi, or cancel." :
                                    "Select a tile in your hand to discard."}</p> :
                                <p className="action-hint">Waiting for another player.</p>}
                            {error && <p className="error" role="alert">{error}</p>}
                        </section>
                    </div>
                    <SeatArea snapshot={snapshot} seat={seatAt(1)} position="right" send={send}
                        busy={busy} riichiMode={false} onPreview={onPreview} />
                    <SeatArea snapshot={snapshot} seat={snapshot.seat} position="bottom" send={send}
                        busy={busy} riichiMode={riichiMode} onPreview={onPreview} />
                </div>
            </div>

        </div>
    </main>;
}

createRoot(document.getElementById("root")!).render(<App />);
