import assert from "node:assert/strict";
import { existsSync } from "node:fs";
import { test } from "node:test";
import { arrangeHand, arrangeMeld, doraType, meldPresentation, tileImagePath } from "../src/tiles.ts";

const face = (type, red = false) => ({ type, red });

test("every ordinary tile face has a supplied image", () => {
    for (let type = 0; type < 34; type += 1) {
        const path = tileImagePath(face(type));
        assert.ok(existsSync(new URL(`../resources${path}`, import.meta.url)), path);
    }
    for (const type of [4, 13, 22]) {
        const path = tileImagePath(face(type, true));
        assert.ok(path.includes("Tile-0"));
        assert.ok(existsSync(new URL(`../resources${path}`, import.meta.url)), path);
    }
    assert.equal(tileImagePath(null), "/tiles/Tile-unknown.png");
});

test("dora indicator mapping wraps within suits, winds, and dragons", () => {
    assert.equal(doraType(0), 1);
    assert.equal(doraType(8), 0);
    assert.equal(doraType(17), 9);
    assert.equal(doraType(26), 18);
    assert.equal(doraType(30), 27);
    assert.equal(doraType(33), 31);
});

test("hand arrangement keeps action indexes while putting the drawn tile last", () => {
    const hand = [face(31), face(13, true), face(3), face(4), face(10), face(22)]
        .map((value) => ({ face: value, faceDown: false }));
    const arranged = arrangeHand(hand, 4);
    assert.deepEqual(arranged.map((entry) => entry.originalIndex), [2, 3, 1, 5, 0, 4]);
    assert.equal(arranged.at(-1).tile, hand[4]);
});

test("call layout follows source side, called tile, and added kan", () => {
    const chii = { kind: "chii", concealed: false, addedKan: false,
        sourceOffset: 3, calledIndex: 2, tiles: [face(5), face(4), face(3)] };
    assert.deepEqual(arrangeMeld(chii).map((slot) => [slot.face?.type, slot.sideways]),
        [[3, true], [4, false], [5, false]]);

    const pon = { kind: "pon", concealed: false, addedKan: false,
        sourceOffset: 1, calledIndex: 2, tiles: [face(4), face(4), face(4, true)] };
    assert.equal(arrangeMeld(pon)[2].face.red, true);
    assert.equal(arrangeMeld(pon)[2].sideways, true);

    const daiminkan = { kind: "kan", concealed: false, addedKan: false,
        sourceOffset: 1, calledIndex: 3,
        tiles: [face(1), face(1), face(1), face(1)] };
    assert.equal(meldPresentation(daiminkan), "daiminkan");
    assert.equal(arrangeMeld(daiminkan).length, 4);
    assert.equal(arrangeMeld(daiminkan)[3].sideways, true);

    const shouminkan = { ...daiminkan, addedKan: true, sourceOffset: 2,
        calledIndex: 2 };
    assert.equal(meldPresentation(shouminkan), "shouminkan");
    assert.equal(arrangeMeld(shouminkan).length, 3);
    assert.equal(arrangeMeld(shouminkan)[1].stackedFace.type, 1);

    const ankan = { ...daiminkan, concealed: true, sourceOffset: null,
        calledIndex: null };
    assert.equal(meldPresentation(ankan), "ankan");
    assert.deepEqual(arrangeMeld(ankan).map((slot) => slot.face?.type ?? null),
        [null, 1, 1, null]);
});
