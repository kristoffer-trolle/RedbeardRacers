/* The icons (icons.h): 10x10 pixel pictures, drawn as little quads. Colours: k black, g grey, l light grey, y yellow,
 * b brown, r red, o orange, w white, s dark, G green, B blue, c ice blue. (Written once by a script; edit freely.) */
#include <string.h>

#include "icons.h"
#include "lang.h"
#include "../render/render.h"

static const char *k_names[] = {"PISTOL", "AMMO", "HEART", "MINIGUN", "X", "PIRATE", "HELI", "GOLD", "POLICE", "CAR", "FIRE", "OK", "FIST", "SWORD", "BOW", "LASER", "BAZOOKA", "MUSKET", "SLIME", "ICE", "CHEST", "CANNON", "DRAGON", "BUILD", "UP", "DOWN", "FUEL", "SKULL", "STAR", "SAW", "HAT", "FACE", "SHIRT", "LEGS", "MOD", "BOLT", "BOTTLE", "CLOCK", "BANANA", "BRICK", "WARN", "TRASH", "LEFT", "RIGHT", "TURN", "BACK", "ALIEN", "UFO", "ANCHOR", "TREE", "HOOK", "SNAKE", "HELMET", "SHIELD", "CLOVER", "VOLCANO", "METEOR", "CASTLE", "PARROT", "PYRAMID", "ROCKET", "CROWN", "FLAG", "SPHINX", "NOTE", "MUMMY", "WHIP", "WITCH", "BTRON", "ISLAND", "RADIO", "BURGER", "ARMOR", "TOILET", "SINK", "URINAL", "BAT", "PEN", "BRUSH", "PAINT", "KNIGHT", "SAFE", "TANK", "CONE", "WHEEL", "TORNADO", "TACO", "ZOMBIE", "FISH", "TAXI", "LOCK"};
static const char *k_pic[][10] = {
    {"..........", ".kkkkkkkk.", ".kggggggkk", ".kkkkkkkk.", "....kbbk..", "....kbbk..", "...kbbbk..", "...kbbk...", "...kkkk...", ".........."},
    {"..........", "..y...y...", ".yyy.yyy..", ".yyy.yyy..", ".yyy.yyy..", ".yyy.yyy..", ".bbb.bbb..", ".bbb.bbb..", "..........", ".........."},
    {"..........", ".rr...rr..", "rrrr.rrrr.", "rrwrrrrrr.", "rrrrrrrrr.", ".rrrrrrr..", "..rrrrr...", "...rrr....", "....r.....", ".........."},
    {"..........", "gggggggg..", "kkkkkkkkkk", "gggggggg..", "kkkkkkkkkk", "gggggggg..", "...kkkk...", "...kbbk...", "...kkkk...", ".........."},
    {"rr......rr", "rrr....rrr", ".rrr..rrr.", "..rrrrrr..", "...rrrr...", "...rrrr...", "..rrrrrr..", ".rrr..rrr.", "rrr....rrr", "rr......rr"},
    {"...kkkk...", "..kkwwkk..", ".kkkkkkkk.", "kkkkkkkkkk", "..yyyyyy..", "..yksyks..", "..yyyyyy..", "..yrrrry..", "...yyyy...", "..rrwwrr.."},
    {"kkkkkkkkkk", "....kk....", "....kk....", "..rrrrr...", ".rrwwrrrrr", "rrrwwrr..r", ".rrrrrr...", "..k...k...", ".kkkkkkk..", ".........."},
    {"...yyyy...", ".yyyyyyyy.", ".yywyyyyy.", "yywyyyyyyy", "yywyyyyyyy", "yyyyyyyyyy", "yyyyyyyyby", ".yyyyyyby.", ".ybbbbbby.", "...yyyy..."},
    {"....BB....", "...kBBk...", "..wwwwww..", ".wwkwwkww.", "wwwwwwwwww", "kkkkkkkkkk", "wwwwwwwwww", "wkkwwwwkkw", ".kk....kk.", ".........."},
    {"..........", "...rrrr...", "..rccccr..", ".rrrrrrrr.", "rrrrrrrrrr", "yrrrrrrrry", "rrrrrrrrrr", ".kk....kk.", ".kk....kk.", ".........."},
    {"....o.....", "...oo.....", "...oro..o.", "..orro.oo.", ".orrrooro.", ".orryrrro.", "orryyyrrro", "orryyyyrro", ".orryyrro.", "..oorroo.."},
    {"..........", ".........G", "........GG", ".......GG.", "G.....GG..", "GG...GG...", ".GG.GG....", "..GGG.....", "...G......", ".........."},
    {"..........", "..yyyyy...", ".yyyyyyy..", ".ykykykyy.", ".yyyyyyyy.", ".yyyyyyyy.", "..yyyyyy..", "...yyyy...", "...yyyy...", ".........."},
    {".........w", "........wl", ".......wl.", "......wl..", ".....wl...", "..y.wl....", "...yl.....", "..byy.....", ".bb..y....", "bb........"},
    {"..bb......", ".b..w.....", "b...w.....", "b...w..k..", "b...wkkkkk", "b...w..k..", "b...w.....", ".b..w.....", "..bb......", ".........."},
    {"..........", "..........", "llllllll..", "llllllllGG", "llllllll..", ".kk.......", ".kk.......", ".kk.......", "..........", ".........."},
    {"..........", "..........", "..........", "GGGGGGGGrr", "GGGGGGGGrr", "GGGGGGGGrr", "..kk......", "..kk......", "..........", ".........."},
    {"..........", "..........", "..........", "bbbkkkkkkk", "bbbbkkkkky", "bbb.......", ".bb.......", "..........", "..........", ".........."},
    {"....G.....", "....G.....", "...GGG....", "...GGG....", "..GGwGG...", "..GwGGG...", ".GGGGGGG..", ".GGGGGGG..", "..GGGGG...", "...GGG...."},
    {"..........", ".cccccccc.", ".cwcccccc.", ".cwcccccc.", ".cccccccc.", ".cccccccc.", ".ccccccwc.", ".cccccccc.", ".cccccccc.", ".........."},
    {"..........", "..bbbbbb..", ".bbbbbbbb.", ".yyyyyyyy.", ".bbbyybbb.", ".bbbbbbbb.", ".bbbbbbbb.", ".yyyyyyyy.", "..........", ".........."},
    {"..........", "..........", "kkkkkkk...", "kkkkkkkk..", "kkkkkkk...", "..bbbb....", ".bb..bb...", ".bb..bb...", "..........", ".........."},
    {"..........", "..G...G...", ".GGGGGGG..", "GGwkGGGGGG", "GGGGGGGGGG", "GGGGGGrrr.", ".GGGGGG...", "..GGGG....", "..........", ".........."},
    {"..........", ".kkkkk....", ".kkkkkk...", ".kkkkk....", "...b......", "...bb.....", "....b.....", ".....b....", "......b...", ".........."},
    {"....yy....", "...yyyy...", "..yyyyyy..", ".yyyyyyyy.", "...yyyy...", "...yyyy...", "...yyyy...", "...yyyy...", "...yyyy...", ".........."},
    {"..........", "...yyyy...", "...yyyy...", "...yyyy...", "...yyyy...", "...yyyy...", ".yyyyyyyy.", "..yyyyyy..", "...yyyy...", "....yy...."},
    {"..rrrrr...", "..rwwwr...", "..rwwwr.k.", "..rrrrr..k", "..rrrrr..k", "..rrrrrkk.", "..rrrrr...", "..rrrrr...", ".kkkkkkk..", ".........."},
    {"..wwwwww..", ".wwwwwwww.", ".wkkwwkkw.", ".wkkwwkkw.", ".wwwwwwww.", "..wwkkww..", "..wwwwww..", "...wkwk...", "..........", ".........."},
    {"....yy....", "....yy....", "yyyyyyyyyy", ".yyyyyyyy.", "..yyyyyy..", "..yyyyyy..", ".yyy..yyy.", ".yy....yy.", "..........", ".........."},
    {"..........", "......ooo.", ".....ooooo", "BBBBBooooo", "BkkBBooooo", "BBBBBooooo", ".kk..ooooo", ".kk...ooo.", "..........", ".........."},
    {"..........", "...kkkk...", "..kkkkkk..", "k.kkwwkk.k", "kkkwkkwkkk", "kkkkwwkkkk", ".kkkkkkkk.", "..yyyyyy..", "..........", ".........."},
    {"...yyyy...", "..yyyyyy..", ".yyyyyyyy.", ".yykyykyy.", ".yyyyyyyy.", ".ykyyyyky.", ".yykkkkyy.", ".yyyyyyyy.", "..yyyyyy..", ".........."},
    {"..........", "...rrrr...", "..rrrrrr..", ".rrrrrrrr.", ".rrrrrrrr.", "rrrrrrrrrr", "rrrrrrrrrr", "yrrrrrrrry", "y.rrrrrr.y", ".........."},
    {"..........", ".BBBBBBBB.", ".BBBBBBBB.", ".BBB..BBB.", ".BBB..BBB.", ".BBB..BBB.", ".BBB..BBB.", "BBBB..BBBB", "BBBB..BBBB", ".........."},
    {"....y.....", "..y.y.y...", "...yyy....", ".yyyyyyy..", "...yyy....", "..y.y.y...", "....yk....", ".....k....", "......k...", ".......k.."},
    {".....BBB..", "....BBB...", "...BBB....", "..BBBBBB..", ".....BBB..", "....BBB...", "...BBB....", "..BB......", ".B........", ".........."},
    {"....o.....", "...oyo....", "....w.....", "....G.....", "...GGG....", "..GGGGG...", "..GwGGG...", "..GwGGG...", "..GGGGG...", "...GGG...."},
    {"..kkkkkk..", ".kwwwwwwk.", "kwwwkwwwwk", "kwwwkwwwwk", "kwwwkwwwwk", "kwwwkkkwwk", "kwwwwwwwwk", "kwwwwwwwwk", ".kwwwwwwk.", "..kkkkkk.."}, /* CLOCK (round 73: slow time) */
    {"........b.", ".......by.", ".......yy.", "......yyy.", ".....yyyy.", "...yyyyy..", ".yyyyyyy..", "yyyyyyy...", "byyyy.....", ".bb......."}, /* BANANA (round 74: the DJ booed) */
    {"..........", ".rr..rr...", ".rr..rr...", "rrrrrrrrr.", "rwrrrrrrrk", "rwrrrrrrrk", "rrrrrrrrrk", "rrrrrrrrrk", ".kkkkkkkkk", ".........."}, /* BRICK (round 76: the car builder) */
    {"....kk....", "...kyyk...", "...kyyk...", "..kykkyk..", "..kykkyk..", ".kyykkyyk.", ".kyyyyyyk.", "kyyykkyyyk", "kyyyyyyyyk", "kkkkkkkkkk"}, /* WARN */
    {"...kkkk...", "kkkkkkkkkk", ".gggggggg.", ".glgglggl.", ".glgglggl.", ".glgglggl.", ".glgglggl.", ".glgglggl.", "..gggggg..", ".........."}, /* TRASH */
    {"..........", "...y......", "..yy......", ".yyyyyyyy.", "yyyyyyyyy.", "yyyyyyyyy.", ".yyyyyyyy.", "..yy......", "...y......", ".........."}, /* LEFT */
    {"..........", "......y...", "......yy..", ".yyyyyyyy.", ".yyyyyyyyy", ".yyyyyyyyy", ".yyyyyyyy.", "......yy..", "......y...", ".........."}, /* RIGHT */
    {"..........", "...yyyy...", ".yy....y..", ".y......y.", "y.....yyyy", "y......yy.", "y.........", ".y......y.", "..yy..yy..", "....yy...."}, /* TURN */
    {"...w......", "..ww......", ".wwwwwww..", "wwwwwwwww.", ".wwwwwwwww", "..ww....ww", "...w....ww", "........ww", "..wwwwwww.", "..wwwwww.."}, /* BACK (14-12: a U-turn arrow = "back", the red X is only for cancelling) */
    {"...GGGG...", ".GGGGGGGG.", "GGGGGGGGGG", "GkkkGGkkkG", "GkwkGGkwkG", ".GkkGGkkG.", ".GGGGGGGG.", "..GGkkGG..", "...GGGG...", "....GG...."}, /* ALIEN (DJ song) */
    {"..........", "....cc....", "...cccc...", "..cwcccc..", ".llllllll.", "gygggygggy", ".gggggggg.", "..y....y..", ".y......y.", ".........."}, /* UFO (DJ song) */
    {"....ll....", "...l..l...", "....ll....", "..llllll..", "....ll....", "....ll....", "l...ll...l", "ll..ll..ll", ".llllllll.", "...llll..."}, /* ANCHOR (DJ song) */
    {"....GG....", "...GGGG...", "..GGGGGG..", "...GGGG...", "..GGGGGG..", ".GGGGGGGG.", "..GGGGGG..", ".GGGGGGGG.", "GGGGGGGGGG", "....bb...."}, /* TREE (DJ song) */
    {"......bb..", "......ll..", "......ll..", "......ll..", ".l....ll..", "ll....ll..", "ll....ll..", ".ll..ll...", "..llll....", ".........."}, /* HOOK (DJ song) */
    {"..........", "......GGG.", ".....GkGGG", ".....GGGGr", "......GG..", ".GGGGGG...", "GG........", "GG........", ".GGGGGGGG.", "........G."}, /* SNAKE (DJ song) */
    {"....rr....", "...llll...", "..llllll..", ".llllllll.", ".kkkkkkkk.", ".llllllll.", ".llkllkll.", ".llllllll.", ".gggggggg.", ".........."}, /* HELMET (DJ song) */
    {".gggggggg.", ".gBByyBBg.", ".gBByyBBg.", ".gyyyyyyg.", ".gBByyBBg.", ".gBByyBBg.", "..gByyBg..", "..gByyBg..", "...gyyg...", "....gg...."}, /* SHIELD (DJ song) */
    {".GG....GG.", "GGGG..GGGG", "GGGGGGGGGG", ".GGGGGGGG.", "...GGGG...", ".GGGGGGGG.", "GGGGGGGGGG", "GGGG..GGGG", ".GG..b.GG.", ".....b...."}, /* CLOVER (DJ song) */
    {"..o.r..o..", "...orro...", "....rr....", "...bbrb...", "..bbrbbb..", "..bbrbbb..", ".bbbbrbbb.", ".bbbbrbbbb", "bbbbbbrbbb", "bbbbbbbbbb"}, /* VOLCANO (DJ song) */
    {"y.........", ".yo.......", "..oo......", "...oor....", "....orr...", ".....bbbb.", "....bbgbbb", "....bgbbbb", "....bbbbgb", ".....bbbb."}, /* METEOR (DJ song) */
    {"g.g.gg.g.g", "ggg.gg.ggg", "gggggggggg", ".gggkkggg.", ".ggkkkkgg.", ".ggkkkkgg.", ".gggggggg.", "BBBBBBBBBB", "BcBBcBBcBB", "BBBBBBBBBB"}, /* CASTLE (DJ song) */
    {"...rrr....", "..rwkrr...", "..rrrrryy.", "..rrrr..y.", ".rrBBr....", ".rBBBr....", ".rBGGr....", "..rGGr....", "..rrrrb...", "..r.r....."}, /* PARROT (DJ song) */
    {"y.........", "....db....", "...ddbb...", "..dddbbb..", "..dddbbb..", ".ddddbbbb.", ".ddddbbbb.", "dddddbbbbb", "dddddbbbbb", "yyyyyyyyyy"}, /* PYRAMID (DJ song) */
    {"....rr....", "...rwwr...", "...wwww...", "...wBBw...", "...wBBw...", "...wwww...", "..rwwwwr..", ".rr.ww.rr.", "....oo....", "...yooy..."}, /* ROCKET (DJ song) */
    {"..........", "y...yy...y", "yy..yy..yy", "yyy.yy.yyy", "yyyyyyyyyy", "yryyByyryy", "yyyyyyyyyy", "yyyyyyyyyy", "..........", ".........."}, /* CROWN (DJ song) */
    {"gkwkwkwk..", "gwkwkwkw..", "gkwkwkwk..", "gwkwkwkw..", "gkwkwkwk..", "g.........", "g.........", "g.........", "g.........", "g........."}, /* FLAG (DJ song) */
    {"...BBBB...", "..ByyyyB..", ".BydddddB.", "BydkddkdyB", "yBddddddBy", "ByddddddyB", "yBddrrddBy", "By.dddd.yB", "yB..dy..By", "By......yB"}, /* SPHINX (DJ song) */
    {"...yyyyyy.", "...yyyyyy.", "...y....y.", "...y....y.", "...y....y.", "...y....y.", ".yyy..yyy.", "yyyy.yyyy.", "yyyy.yyyy.", ".yy...yy.."}, /* NOTE (DJ song) */
    {"..wwwwww..", ".wlwwwlww.", ".wwwwwwww.", ".lkwwwwkl.", ".wwllwwww.", ".wwwwwlww.", "..lwwwwl..", "..wwllww..", ".wwwwwwww.", "wwlwwwwlww"}, /* MUMMY (DJ song) */
    {"bb........", "bbb.......", ".bbb......", "..kb......", "...b..bbb.", "...b.b...b", "....b....b", "....b...b.", ".....bbb..", ".........."}, /* WHIP (DJ song) */
    {"......p...", ".....pp...", "....ppp...", "....pppp..", "...ppppp..", "...yyyyy..", "..ppppppp.", "pppppppppp", ".pppppppp.", ".........."}, /* WITCH (DJ song) */
    {"..wwwwww..", ".wkkkkkkw.", "wkGGGGkkkw", "wkGkkkGkkw", "wkGGGGkkkw", "wkGkkkGkkw", "wkGkkkGkkw", "wkGGGGkkkw", ".wkkkkkkw.", "..wwwwww.."}, /* BTRON (DJ song) */
    {"....GGG...", "..GGGGGGG.", ".G..b...G.", ".....b....", ".....b....", "....b.....", "...ddddd..", "..ddddddd.", "BBBBBBBBBB", "BcBBBcBBBc"}, /* ISLAND (DJ song) */
    {"........w.", ".......w..", "......w...", "rrrrrrrrrr", "rkkkkrwwwr", "rkwkwrwrwr", "rkkkkrwwwr", "rkwkwrrrrr", "rkkkkrwkwr", "rrrrrrrrrr"}, /* RADIO (16-12: Radio Bricks) */
    {"..........", "..oooooo..", ".owoooowo.", "oooooooooo", "GGGGGGGGGG", "yyyyyyyyyy", "bbbbbbbbbb", "rrrrrrrrrr", "oooooooooo", ".oooooooo."}, /* BURGER (16-12: the burger bar) */
    {"gg......gg", "glgggggglg", "gllllllllg", ".gwllllllg", ".gwllyllg.", ".glyyyylg.", ".gllyllg..", "..gllllg..", "..gggggg..", ".........."}, /* ARMOR (16-12: the armour smith) */
    {"..wwww....", "..wllw....", "..wwww....", "..w..w....", ".wwwwwwww.", ".wkkkkkkw.", "..wwwwww..", "...wwww...", "...wwww...", ".........."}, /* TOILET (16-12: the public toilet) */
    {"...ggg....", "...g.gg...", "......g...", "......B...", "......B...", ".wwwwwwww.", ".wlBBBBlw.", "..wwwwww..", "....gg....", "....gg...."}, /* SINK */
    {"..wwwww...", ".wwllllw..", ".wlllllw..", ".wllyllw..", ".wlllllw..", "..wllyw...", "..wwwww...", "...y.y....", "....y.....", ".........."}, /* URINAL */
    {"...k..k...", "k..kkkk..k", "kk.krrk.kk", "kpkkkkkkpk", "kppkkkkppk", ".kppkkppk.", ".kk.kk.kk.", ".k..kk..k.", "..........", ".........."}, /* BAT (17-12: Basil-Brine - a black bat, red eyes) */
    {"........kk", ".......kyk", "......kyyk", ".....kyyk.", "....kyyk..", "...kyyk...", "..kddk....", ".kddk.....", ".kkk......", "k........."}, /* PEN (18-12: the thin brush - a pencil) */
    {".......bb.", "......bbb.", ".....bbb..", "....bbb...", "...llll...", "..rrrrl...", ".rrrrr....", "rrrrr.....", ".rrr......", ".........."}, /* BRUSH (the thick brush, red paint) */
    {"..dddddd..", ".dddddddd.", "ddrddddBdd", "dddddddddd", "dGdd..dddd", "dddd..dyd.", "dddddddd..", ".dddkddd..", "..dddddd..", ".........."}, /* PAINT (a painter's palette) */
    {"....rrr...", "...rr.....", "..llllll..", ".lwllllgl.", ".lllllllg.", ".kkkkkkkk.", ".lllkklgg.", ".lllkklgg.", "..lllllg..", ".........."}, /* KNIGHT (19-12: a knight's great helm, red plume - the knights' song) */
    {"kkkkkkkkkk", "kggggggggk", "kgllllllgk", "kglkyykgk.", "kglyklygkk", "kglykyygkk", "kglkyykglk", "kgllllllgk", "kggggggggk", "kk......kk"}, /* SAFE (22-12: the money safe - grey box, gold dial) */
    {"..........", "...GGG....", "..GGGGkkkk", "..GGGG....", ".bGGGGGGd.", "GGbGGdGGGG", "GGGGGGGGGG", "kkkkkkkkkk", "klkklkklkk", ".kkkkkkkk."}, /* TANK */
    {"....r.....", "...bbbb...", "..wwwwww..", "..wwwwww..", ".pppppppp.", ".pppppppp.", "..oyoyoy..", "...oyoy...", "....oy....", "....o....."}, /* CONE */
    {"...gggg...", ".gggggggg.", ".ggkyykgg.", "ggkyyyykgg", "ggyywwyygg", "ggyywwyygg", "ggkyyyykgg", ".ggkyykgg.", ".gggggggg.", "...gggg..."}, /* WHEEL */
    {"wwwwwwwwww", "lwwccwwwwl", ".gllllllg.", ".wwwwwccw.", "..gllllg..", "..wwccw...", "...glllg..", "...wwcw...", "....gg....", ".....w...."}, /* TORNADO */
    {"..........", "...G.r.G..", "..GrGyGrG.", ".oyyyyyyyo", "oyyyyyyyyy", "oyyyyoyyyy", "yyoyyyyyyy", "yyyyyyyoyy", "yyyyyyyyyy", ".........."}, /* TACO */
    {"..GGGGGG..", ".GGGGGGGG.", "GkkGGGGkkG", "GkrkGGkrkG", "GkkGGGGkkG", "GGGGGGGGGG", ".GGkkkkGG.", ".GkwkkwkG.", "..GkkkkG..", "...GGGG..."}, /* ZOMBIE */
    {"..........", "....rr....", "..rrrrr..r", ".rwwwrrGrr", "rrkwkrrrrr", "rrwkwrGrrr", "rrkwkrrrrr", ".rwwwrrGrr", "..rrrrr..r", ".........."}, /* FISH (dead: an X for an eye) */
    {"...yyyy...", "...ykky...", "..yyyyyy..", ".yccyyccy.", "yyccyyccyy", "yyyyyyyyyy", "ykykykykyk", "yyyyyyyyyy", ".kk....kk.", ".kk....kk."}, /* TAXI */
    {"...gggg...", "..gg..gg..", "..g....g..", "..g....g..", ".yyyyyyyy.", ".yyykkyyy.", ".yyykkyyy.", ".yyykkyyy.", ".yyyyyyyy.", ".........."}, /* LOCK */
};
enum { NICONS = (int)(sizeof k_names / sizeof k_names[0]) };
/* (round 58: SAW had a name but no picture - drawing it read past the table and the game crashed when the saw was picked up) */
_Static_assert(sizeof k_pic / sizeof k_pic[0] == sizeof k_names / sizeof k_names[0], "icons: a name without a picture (or the other way)");

int icon_find(const char *name, int len) {
    for (int i = 0; i < NICONS; i++)
        if ((int)strlen(k_names[i]) == len && !strncmp(k_names[i], name, (size_t)len)) return i;
    return -1;
}

static u32 pic_col(char ch) {
    return ch == 'k' ? 0x1b1b1bff : ch == 'g' ? 0x9aa0a6ff : ch == 'l' ? 0xc8ccd0ff : ch == 'y' ? 0xF2CD37ff
         : ch == 'b' ? 0x7a4a20ff : ch == 'r' ? 0xd02020ff : ch == 'o' ? 0xf08020ff : ch == 'w' ? 0xf4f4f4ff
         : ch == 's' ? 0x202020ff : ch == 'G' ? 0x30b040ff : ch == 'B' ? 0x2060e0ff : ch == 'c' ? 0x9ed4f8ff
         : ch == 'p' ? 0x9a40d0ff : ch == 'd' ? 0xd8b070ff : 0;
}

void icon_draw(int icon, f32 x, f32 y, f32 px) {
    if (icon < 0 || icon >= NICONS) return;
    for (int r = 0; r < 10; r++)
        for (int q = 0; q < 10;) { /* (22-12: a run of one colour is one quad - before one per pixel, up to 100 an icon) */
            u32 col = pic_col(k_pic[icon][r][q]);
            int e = q + 1;
            while (e < 10 && pic_col(k_pic[icon][r][e]) == col) e++;
            if (col) r_quad2d(x + q * px, y + r * px, px * (e - q), px, 0, 0, 0, 0, 0, col);
            q = e;
        }
}

/* walks a text: icons ("[NAME]") and plain pieces in order; draw = 0 only measures, 1 the text, 2 the icons (22-12: icons first, then
 * all the text - they never overlap, and the HUD's 2D batches are not broken by each icon: text, icon, text ...) */
static f32 walk(const char *s, f32 x, f32 y, f32 sc, u32 rgba, int draw) {
    s = lang_tr(s); /* (the whole text with its icons is the key - lang.c) */
    f32 px = sc * 1.1f, x0 = x;
    char piece[128];
    int n = 0;
    for (const char *p = s;; p++) {
        int icon = -1;
        const char *e = NULL;
        if (*p == '[' && (e = strchr(p, ']')) != NULL) icon = icon_find(p + 1, (int)(e - p - 1));
        if (icon >= 0 || !*p) { /* flush the text so far */
            piece[n] = 0;
            if (n) {
                if (draw == 1) font_draw_shadow(piece, x, y, sc, rgba);
                x += font_width(piece, sc);
                n = 0;
            }
            if (!*p) break;
            if (draw == 2) {
                /* a soft dark square behind it so it shows on anything, then the picture */
                r_quad2d(x + px * 0.3f, y - px * 1.9f + sc, px * 10.6f, px * 10.6f, 0, 0, 0, 0, 0, 0x00000050);
                icon_draw(icon, x + px * 0.6f, y - px * 1.6f + sc, px);
            }
            x += px * 11.5f;
            p = e;
            continue;
        }
        if (n < (int)sizeof piece - 1) piece[n++] = *p;
    }
    return x - x0;
}

f32 icon_text_width(const char *s, f32 sc) { return walk(s, 0, 0, sc, 0, 0); }
void icon_text_draw(const char *s, f32 x, f32 y, f32 sc, u32 rgba) {
    if (strchr(s, '[')) walk(s, x, y, sc, rgba, 2);
    walk(s, x, y, sc, rgba, 1);
}
