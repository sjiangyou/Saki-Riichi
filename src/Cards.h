#pragma once

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string_view>

namespace riichi {
    using CardId = std::uint8_t;
    inline constexpr CardId kakuraKurumiCard = 59;
    inline constexpr CardId kanbaraSatomiCard = 0;
    inline constexpr CardId niemannLottaCard = 10;
    inline constexpr CardId sawamuraTomokiCard = 15;
    inline constexpr CardId haramuraNodokaCard = 24;
    inline constexpr CardId aislinnWishartCard = 17;
    inline constexpr CardId takimiHaruCard = 45;
    inline constexpr CardId inoueJunCard = 58;
    inline constexpr CardId motouchiNarukaCard = 51;
    inline constexpr CardId shishiharaSawayaCard = 53;
    inline constexpr CardId fukujiMihokoCard = 1;
    inline constexpr CardId tsujigaitoSatohaCard = 47;
    inline constexpr CardId atagoKinueCard = 65;
    inline constexpr CardId iwadateYuanCard = 66;
    inline constexpr CardId usuzawaSaeCard = 18;
    inline constexpr CardId someyaMakoCard = 42;
    inline constexpr CardId atagoHiroeCard = 9;
    inline constexpr CardId kosegawaShiromiCard = 30;
    inline constexpr CardId ryuumonbuchiToukaCard = 38;
    inline constexpr CardId takeiHisaCard = 44;
    inline constexpr CardId anetaiToyoneCard = 8;
    inline constexpr CardId miyanagaSakiCard = 63;
    inline constexpr CardId sueharaKyoukoCard = 56;
    inline constexpr CardId tsuikiMokoCard = 7;
    inline constexpr CardId yaeKobashiriCard = 52;
    inline constexpr CardId funakuboHirokoCard = 49;
    inline constexpr CardId ezakiHitomiCard = 4;
    inline constexpr CardId haoHuiyuCard = 23;
    inline constexpr CardId meganDavinCard = 62;
    inline constexpr CardId shiratsukiShinoCard = 55;
    inline constexpr CardId shibuyaTakamiCard = 3;
    inline constexpr CardId atarashiAkoCard = 21;
    inline constexpr CardId kunihiroHajimeCard = 31;
    inline constexpr CardId shirouzuMairuCard = 11;
    inline constexpr CardId kokajiSukoyaCard = 14;
    inline constexpr CardId iwatoKasumiCard = 26;
    inline constexpr CardId tsurutaHimekoCard = 69;
    inline constexpr CardId matsumiKuroCard = 60;
    inline constexpr CardId takakamoShizunoCard = 43;
    inline constexpr CardId jindaiKomakiCard = 2;
    inline constexpr CardId toyoukoMomokoCard = 46;
    inline constexpr CardId karijukuTomoeCard = 29;
    inline constexpr CardId yoshitomeMiharuCard = 50;
    inline constexpr CardId senooKaoriCard = 40;
    inline constexpr CardId mayaYukikoCard = 61;
    inline constexpr CardId kajikiYumiCard = 28;
    inline constexpr CardId fujitaYasukoCard = 54;
    inline constexpr CardId matanoSeikoCard = 33;
    inline constexpr CardId matsumiYuuCard = 34;
    inline constexpr CardId nanpoKazueCard = 35;
    inline constexpr CardId nellyVirsaladzeCard = 36;
    inline constexpr CardId hanadaKirameCard = 12;
    inline constexpr CardId ikedaKanaCard = 16;
    inline constexpr CardId miyanagaTeruCard = 13;
    inline constexpr CardId usuzumiHatsumiCard = 48;
    inline constexpr CardId maseYuukoCard = 32;
    inline constexpr CardId eguchiSeraCard = 67;
    inline constexpr CardId kataokaYuukiCard = 5;
    inline constexpr CardId onjoujiTokiCard = 6;
    inline constexpr CardId amaeKoromoCard = 19;
    inline constexpr CardId kainouYoshikoCard = 27;
    inline constexpr CardId arakawaKeiCard = 20;
    inline constexpr CardId sagimoriArataCard = 39;
    inline constexpr CardId choeMyeonghwaCard = 22;
    inline constexpr CardId hiroseSumireCard = 25;
    inline constexpr CardId yumenoMahoCard = 64;
    inline constexpr CardId murohashiHirokoCard = 57;
    // Retired printing-sheet entry. Preserve IDs of the other cards.
    inline constexpr CardId fujishiroNanamiCard = 68;
    inline constexpr CardId oohoshiAwaiCard = 37;
    inline constexpr CardId shimizudaniRyuukaCard = 41;
    // Defer Hiroko's passes until the other card abilities are implemented.
    inline constexpr bool murohashiHirokoEnabled = false;
    inline constexpr bool fujishiroNanamiEnabled = false;

    // Printing-sheet order supplies stable catalog IDs. Retired Nanami and
    // deferred Hiroko do not enter the deck. Himeko is earned separately.
    inline constexpr std::array<std::string_view, 69> cardNames = {
        "Kanbara Satomi", "Fukuji Mihoko", "Jindai Komaki", "Shibuya Takami",
        "Ezaki Hitomi", "Kataoka Yuuki", "Onjouji Toki", "Tsuiki Moko",
        "Anetai Toyone", "Atago Hiroe", "Niemann Lotta", "Shirouzu Mairu",
        "Hanada Kirame", "Miyanaga Teru", "Kokaji Sukoya", "Sawamura Tomoki",
        "Ikeda Kana", "Aislinn Wishart", "Usuzawa Sae", "Amae Koromo",
        "Arakawa Kei", "Atarashi Ako", "Choe Myeonghwa", "Hao Huiyu",
        "Haramura Nodoka", "Hirose Sumire", "Iwato Kasumi", "Kainou Yoshiko",
        "Kajiki Yumi", "Karijuku Tomoe", "Kosegawa Shiromi", "Kunihiro Hajime",
        "Mase Yuuko", "Matano Seiko", "Matsumi Yuu", "Nanpo Kazue",
        "Nelly Virsaladze", "Oohoshi Awai", "Ryuumonbuchi Touka",
        "Sagimori Arata", "Senoo Kaori", "Shimizudani Ryuuka", "Someya Mako",
        "Takakamo Shizuno", "Takei Hisa", "Takimi Haru", "Toyouko Momoko",
        "Tsujigaito Satoha", "Usuzumi Hatsumi", "Funakubo Hiroko",
        "Yoshitome Miharu", "Motouchi Naruka", "Yae Kobashiri",
        "Shishihara Sawaya", "Fujita Yasuko", "Shiratsuki Shino",
        "Suehara Kyouko", "Murohashi Hiroko", "Inoue Jun", "Kakura Kurumi",
        "Matsumi Kuro", "Maya Yukiko", "Megan Davin", "Miyanaga Saki",
        "Yumeno Maho", "Atago Kinue", "Iwadate Yuan", "Eguchi Sera",
        "Fujishiro Nanami"
    };

    inline std::string_view cardName(CardId card) {
        if (card == tsurutaHimekoCard) {
            return "Tsuruta Himeko";
        }
        if (card >= cardNames.size()) {
            throw std::out_of_range("Unknown Saki card");
        }
        return cardNames[card];
    }
} // namespace riichi
