import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { displayYakuName, parseYakuDisplay } from "../src/yaku.ts";

const text = readFileSync(new URL("../resources/yaku-display.txt", import.meta.url), "utf8");
const display = parseYakuDisplay(text);

test("ordinary scorer names display with English and Japanese", () => {
    const ordinary = [
        "riichi", "double riichi", "ippatsu", "menzen tsumo", "pinfu", "iipeikou",
        "haitei", "houtei", "rinshan kaihou", "chankan", "tanyao",
        "yakuhai seat wind", "yakuhai round wind", "yakuhai white",
        "yakuhai green", "yakuhai red", "chanta", "sanshoku doujun", "ittsuu",
        "toitoi", "sanankou", "sanshoku doukou", "sankantsu", "chiitoitsu",
        "honroutou", "shousangen", "honitsu", "junchan", "ryanpeikou",
        "chinitsu", "kokushi musou", "daisangen", "suuankou", "shousuushii",
        "daisuushii", "tsuuiisou", "ryuuiisou", "chinroutou",
        "chuuren poutou", "suukantsu", "tenhou", "chiihou"
    ];
    for (const name of ordinary) {
        assert.match(displayYakuName(name, display), / · [^·]+$/, name);
    }
    assert.equal(displayYakuName("menzen tsumo", display),
        "Menzenchin Tsumo · 門前清自摸和");
    assert.equal(displayYakuName("yakuhai green", display),
        "Green Dragon · 役牌（發）");
    assert.equal(displayYakuName("houtei", display), "Houtei Raoyui · 河底撈魚");
});

test("workbook Saki yaku use their written names; unknown names stay in English", () => {
    assert.equal(displayYakuName("shiisuupuutaa", display),
        "Shiisuupuutaa · 十四不塔");
    assert.equal(displayYakuName("shiiaru raotai", display),
        "Shiiaru Raotai · 十二落抬");
    assert.equal(displayYakuName("uumensai", display), "Uumensai · 五門斉");
    assert.equal(displayYakuName("hiroe furiten ron", display), "Hiroe Furiten Ron");
});

test("dora bonuses retain separate Japanese labels", () => {
    assert.equal(displayYakuName("Dora", display), "Dora · ドラ");
    assert.equal(displayYakuName("Ura dora", display), "Ura dora · 裏ドラ");
    assert.equal(displayYakuName("Aka dora", display), "Aka dora · 赤ドラ");
});
