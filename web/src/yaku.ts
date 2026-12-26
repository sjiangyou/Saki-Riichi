export type YakuDisplay = Map<string, { english: string; japanese: string }>;

const scorerAliases: Record<string, string> = {
    "menzen tsumo": "Menzenchin Tsumo",
    ittsuu: "Ittsu",
    haitei: "Haitei Raoyue",
    houtei: "Houtei Raoyui",
    "yakuhai seat wind": "Seat Wind",
    "yakuhai round wind": "Round Wind",
    "yakuhai white": "White Dragon",
    "yakuhai green": "Green Dragon",
    "yakuhai red": "Red Dragon"
};

export function parseYakuDisplay(source: string): YakuDisplay {
    const display: YakuDisplay = new Map();
    for (const line of source.split(/\r?\n/)) {
        if (!line.trim()) continue;
        const separator = line.indexOf(":");
        if (separator < 1) throw new Error(`Invalid yaku display line: ${line}`);
        const english = line.slice(0, separator).trim();
        const japanese = line.slice(separator + 1).trim();
        if (!japanese || display.has(english.toLowerCase())) {
            throw new Error(`Invalid or duplicate yaku display name: ${english}`);
        }
        display.set(english.toLowerCase(), { english, japanese });
    }
    return display;
}

export function displayYakuName(name: string, display: YakuDisplay): string {
    const key = scorerAliases[name.toLowerCase()] ?? name;
    const translated = display.get(key.toLowerCase());
    if (translated) return `${translated.english} · ${translated.japanese}`;
    return name.replace(/\b[a-z]/g, (letter) => letter.toUpperCase());
}
