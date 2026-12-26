export type Face = { type: number; red: boolean | null };
export type Tile = { face: Face | null; faceDown: boolean; riichiDeclaration?: boolean;
    tsumogiri?: boolean | null };
export type Meld = {
    kind: string;
    concealed: boolean;
    addedKan: boolean;
    sourceOffset: number | null;
    calledIndex: number | null;
    tiles: Face[];
};

export type DisplayTile = { tile: Tile; originalIndex: number };
export type MeldSlot = { face: Face | null; sideways: boolean; stackedFace?: Face };

export function doraType(indicatorType: number): number {
    if (!Number.isInteger(indicatorType) || indicatorType < 0 || indicatorType > 33) {
        throw new RangeError("Invalid dora indicator tile type");
    }
    if (indicatorType < 27) {
        return Math.floor(indicatorType / 9) * 9 + (indicatorType % 9 + 1) % 9;
    }
    if (indicatorType < 31) {
        return 27 + (indicatorType - 27 + 1) % 4;
    }
    return 31 + (indicatorType - 31 + 1) % 3;
}

export function tileImagePath(face: Face | null): string {
    if (!face || !Number.isInteger(face.type) || face.type < 0 || face.type > 33) {
        return "/tiles/Tile-unknown.png";
    }
    if (face.type < 27) {
        const suit = ["m", "p", "s"][Math.floor(face.type / 9)];
        const rank = face.type % 9 + 1;
        return `/tiles/Tile-${face.red === true && rank === 5 ? 0 : rank}${suit}.png`;
    }
    return `/tiles/Tile-${face.type - 26}z.png`;
}

export function arrangeHand(hand: Tile[], drawnIndex: number | null): DisplayTile[] {
    const indexed = hand.map((tile, originalIndex) => ({ tile, originalIndex }));
    const sorted = indexed.filter(({ originalIndex }) => originalIndex !== drawnIndex);
    sorted.sort((left, right) => {
        const leftType = left.tile.face?.type ?? 100;
        const rightType = right.tile.face?.type ?? 100;
        if (leftType !== rightType) return leftType - rightType;
        const leftRed = left.tile.face?.red === true ? 1 : 0;
        const rightRed = right.tile.face?.red === true ? 1 : 0;
        return leftRed - rightRed || left.originalIndex - right.originalIndex;
    });
    if (drawnIndex !== null && indexed[drawnIndex]) {
        sorted.push(indexed[drawnIndex]);
    }
    return sorted;
}

export function meldPresentation(meld: Meld): string {
    if (meld.kind === "kan") {
        return meld.concealed ? "ankan" : meld.addedKan ? "shouminkan" : "daiminkan";
    }
    return meld.kind;
}

export function arrangeMeld(meld: Meld): MeldSlot[] {
    if (meldPresentation(meld) === "ankan") {
        return [
            { face: null, sideways: false },
            { face: meld.tiles[1] ?? null, sideways: false },
            { face: meld.tiles[2] ?? null, sideways: false },
            { face: null, sideways: false }
        ];
    }
    const calledIndex = meld.calledIndex ?? meld.tiles.length - 1;
    const called = meld.tiles[calledIndex];
    if (!called || meld.sourceOffset === null) {
        return meld.tiles.map((face) => ({ face, sideways: false }));
    }
    const sourcePosition = meld.sourceOffset === 3 ? 0 : meld.sourceOffset === 2 ? 1 : 2;
    const presentation = meldPresentation(meld);
    const addedIndex = presentation === "shouminkan" ? meld.tiles.length - 1 : -1;
    const remaining = meld.tiles
        .filter((_, index) => index !== calledIndex && index !== addedIndex)
        .sort((left, right) => left.type - right.type || Number(left.red) - Number(right.red));
    const calledSlot: MeldSlot = {
        face: called,
        sideways: true,
        ...(addedIndex >= 0 ? { stackedFace: meld.tiles[addedIndex] } : {})
    };
    const position = presentation === "daiminkan" && sourcePosition === 2
        ? 3 : sourcePosition;
    const slots: MeldSlot[] = remaining.map((face) => ({ face, sideways: false }));
    slots.splice(position, 0, calledSlot);
    return slots;
}
