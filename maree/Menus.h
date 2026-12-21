#pragma once
#include "Game.h"

namespace OASIS::Maree {
inline std::string settingLabel(int index, int n) {
    if (index >= TerrainHz) return num(n) + " HZ";
    if (index == Resolution) return num(n) + " %";
    if (index == Geometry) return num(n / 10) + "." + num(n % 10) + " PX";
    if (index == Counter) return n == 0 ? "NON" : n == 1 ? "IPS" : "DETAIL";
    if (index == 3) return num(n) + " %";
    if (index < 7) return (n > 0 && index ? "+" : "") + num(n) + " CM";
    if (index == 7) {
        constexpr const char* shadow[] = {"SANS", "CONTACT", "SOLEIL", "FLORE", "FLORE HD"};
        return shadow[n];
    }
    if (index == 8) {
        constexpr const char* metals[] = {"SANS", "CIEL", "SOLEIL", "HORIZON", "NUAGES"};
        return metals[n];
    }
    if (index == 9) {
        constexpr const char* water[] = {"SIMPLE", "VAGUES", "RIDES", "ECUME", "CAUSTIQUES"};
        return water[n];
    }
    return num(n * 10) + " %";
}
inline void paintMenu(Game& g) {
    using C = Console;
    auto& c = g.console;
    int hit = g.key();
    c.fill(Hud::window, C::Dark);
    c.rect(140, 0, 800, 3, C::Cyan);
    if (g.menu == PlanetMenu) {
        std::string list[9] = {"ORIGINE",
                               "NORD",
                               "+100",
                               "OUEST",
                               num(g.sector & 65535u) + " / " + num(g.sector >> 16) + " MIN " + num(g.cargo),
                               "EST",
                               "-100",
                               "SUD",
                               "RETOUR"};
        for (int j : {1, 3, 5, 7}) list[j] += g.colonies.contains(g.neighbor(j)) ? "  COLONIE" : "  INCONNU";
        for (int i = 0; i < 9; i++) c.key(Hud::atlas(i), list[i], hit == 100 + i, i == 4);
        return;
    }
    if (g.menu == ArcadeMenu) {
        c.text(155,18,"ARCADE  /  MUSEE VULKAN",C::Gold,3);
        c.key(Hud::back,"RETOUR",hit==111);
        const char* names[]={"PORCELAINE","PAPILLONS","MEDUSES","ORGUE","SOLEIL"};
        for(int j=0;j<5;j++) c.key(Hud::tileKey(j),names[j],hit==150+j,false,C::Cyan);
        c.center(630,185,"HUIT SUCCES  /  B POUR SORTIR",C::Lit);
        return;
    }
    if (g.menu == MainMenu) {
        c.text(158, 19, "MAREE INVERSE", C::Gold, 3);
        c.key(Hud::tour,"MUSEE VULKAN / BENCH",hit==140,false,C::Gold);
        c.key(Hud::arcade,"ARCADE",hit==141,false,C::Cyan);
        const char* labels[] = {"REPRENDRE",
                                "CONFORT",
                                "OPTIONS",
                                "RECENTRER",
                                g.mode == Tactics ? "STRATEGIE" : "TACTIQUE",
                                "PLANETE",
                                g.mode == Flight    ? (g.pilot.assist ? "INERTIE" : "FREIN AUTO")
                                : g.mode == Tactics ? "FIN TOUR"
                                : g.paused          ? "LANCER RTS"
                                                    : "PAUSE RTS",
                                g.portal.mine?"ACCUEIL":"QUITTER"};
        for (int i = 0; i < 8; i++) {
            auto b = Hud::tileKey(i);
            c.key(b, labels[i], hit == Hud::shortcuts[i], false, i == 7 ? C::Red : i == 1 || i == 2 ? C::Cyan : C::Lit);
            if (i == 1 || i == 2) {
                for (int j = 0; j < 3; j++) {
                    int x = b.cx() + j * 25 - 34, y = b.y + 15;
                    c.rect(x, y, 19, 2, C::Line);
                    c.rect(x + ((j + i) * 7) % 15, y - 3, 4, 8, C::Gold);
                }
            }
        }
        return;
    }
    bool graphics = tuning(g.menu);
    c.text(158, 18, g.menu == TimingMenu ? "MT2 / CADENCE" : g.menu == PerfMenu ? "PERFORMANCE" : graphics ? "VISUEL" : g.menu == SeatMenu ? "CONFORT / SIEGE" : "CONFORT / HUD", C::Gold);
    if (graphics) c.key(Hud::other, g.menu == GraphicsMenu ? "PERFORMANCE >" :
                        g.menu == PerfMenu ? "MT2 >" : "VISUEL >", hit == 113, false, C::Cyan);
    if (!graphics) c.key(Hud::other, g.menu == SeatMenu ? "VERS HUD" : "VERS SIEGE", hit == 113, false, C::Cyan);
    c.key(Hud::restore, "DEFAUTS", hit == 112);
    c.key(Hud::back, "RETOUR", hit == 111);
    int selected = g.downKey >= 120 ? g.downKey : hit;
    for (int i = 0; i < Preferences::rows(g.menu); i++) {
        int index = Preferences::start(g.menu) + i;
        auto spec = Preferences::controls[index];
        int n = g.prefs.value[index];
        auto b = Hud::slider(i);
        bool active = selected == 120 + i;
        auto x = [&](int v) {
            return Hud::trackMin + (v - spec.low) * (Hud::trackMax - Hud::trackMin) / (spec.high - spec.low);
        };
        c.fill(b, active ? C::Hover : C::Shade);
        c.text(b.x + 10, b.cy() - 6, spec.name, active ? C::Gold : C::Lit);
        c.rect(Hud::trackMin, b.cy() - 2, Hud::trackMax - Hud::trackMin, 5, C::Line);
        int a = x(n), base = x(spec.low < 0 ? 0 : spec.low);
        c.rect(std::min(a, base), b.cy() - 2, std::abs(a - base), 5, C::Cyan);
        if (graphics && spec.high - spec.low <= 12)
            for (int v = spec.low; v <= spec.high; v++) c.rect(x(v) - 1, b.cy() - 6, 3, 13, C::Lit);
        else
            c.rect(x(spec.initial) - 1, b.cy() - 7, 2, 15, C::Lit);
        c.rect(a - 6, b.cy() - 12, 13, 25, active ? C::Gold : C::Cyan);
        c.rect(a - 1, b.cy() - 6, 3, 13, C::Dark);
        c.center(837, b.cy(), settingLabel(index, n), active ? C::Gold : C::Cyan);
    }
    if (g.menu == SeatMenu) c.center(540, 207, "LE SIEGE DEPLACE LA VUE DANS LE MONDE", C::Cyan);
    if (graphics && g.setting(Counter) && g.meter.fps) {
        c.fill({147,5,256,41},C::Dark);
        c.center(275,15,g.menu==TimingMenu?"MT2":g.menu==PerfMenu?"PERFORMANCE":"VISUEL",C::Gold);
        auto& m=g.meter;
        c.center(275,35,num(m.fps)+" IPS  P95 "+num(m.frame95/10)+"."+num(m.frame95%10),C::Cyan);
    }
    std::string hint = graphics ? "A REGLAGES   X BASE   /   STICK DROIT POUR AJUSTER"
                                : "GACHETTE / GLISSER    STICK DROIT / PAS FIN    A / APERCU";
    if (graphics && selected >= 120 && selected <= 123) {
        constexpr const char* tips[] = {
            "CONTACT AU SOL PUIS SOLEIL ET VEGETATION", "REFLETS DU CIEL SUR METAL ET OPALE",
            "VAGUES ET LUMIERE SUR LE FOND", "OPACITE DES VITRES",
            "TAILLE PAR OEIL / 70 % = 49 % DES PIXELS", "PLUS BAS = PLUS DE TRIANGLES",
            "DETAIL / CPU ET GPU EN MS / P95 INTERVALLE", "COUPES DU TERRAIN / MOUVEMENT PRIORITAIRE",
            "PLAFOND DES POSES / SIMULATION INCHANGEE", "POISSONS ET PARTICULES DE LA RIVIERE",
            "CARTE ET INFOS / POINTEUR TOUJOURS DIRECT", "MISES A JOUR DES OMBRES AU SOL"};
        hint = tips[Preferences::start(g.menu) + selected - 120 - Shadow];
    }
    c.center(540, 237, hint, C::Lit);
}
inline void paintSwitches(Game& g) {
    using C = Console;
    auto& c = g.console;
    auto icon = [&](Box b, int id, const char* label) {
        bool hot = g.key() == id;
        c.fill(b, hot ? C::Cyan : C::Line);
        c.rect(b.x + 1, b.y + 1, b.w - 2, b.h - 2, hot ? C::Hover : C::Shade);
        c.center(b.cx(), b.y + b.h - 14, label, hot ? C::Gold : C::Lit, 2);
        return hot ? C::Gold : C::Cyan;
    };
    auto ink = icon(Hud::hamburger, 91, "MENU");
    for (int j = -1; j <= 1; j++) c.rect(Hud::hamburger.cx() - 16, 26 + 10 * j, 32, 4, ink);
    auto b = Hud::swap;
    ink = icon(b, 92,
               g.mode == Strategy ? "PIED"
               : g.mode == Flight ? (g.pilot.below         ? "HAUT"
                                     : g.pilot.atGate(g.w) ? "PUITS"
                                     : g.pilot.landing     ? "STOP"
                                                           : "POSER")
                                  : "TABLE");
    int x = b.cx(), y = b.y + 25;
    if (g.mode == Strategy) {
        c.rect(x + 1, y - 18, 9, 9, ink);
        c.line(x + 3, y - 5, x - 2, y + 6, 5, ink);
        c.line(x + 2, y - 4, x + 11, y + 3, 3, ink);
        c.line(x + 1, y - 5, x - 8, y - 4, 3, ink);
        c.line(x - 8, y - 4, x - 12, y + 2, 3, ink);
        c.line(x - 2, y + 6, x - 12, y + 17, 4, ink);
        c.line(x - 2, y + 6, x + 7, y + 10, 4, ink);
        c.line(x + 7, y + 10, x + 9, y + 19, 4, ink);
    } else if (g.mode == Flight) {
        int sign = g.pilot.below ? -1 : 1;
        c.line(x, y - 14 * sign, x, y + 10 * sign, 4, ink);
        for (int i : {-1, 1}) c.line(x + i * 12, y, x, y + 11 * sign, 4, ink);
        c.rect(x - 17, y + 17 * sign, 35, 3, ink);
    } else {
        for (int side : {-1, 1})
            for (int i = 0; i < 3; i++) {
                int z = y - 12 + i * 7;
                c.line(x + side * 19, z + 9, x, z + 19, 3, ink);
                if (!i) c.line(x + side * 19, z + 9, x, z, 3, ink);
            }
        c.rect(x - 3, y - 8, 7, 7, C::Gold);
    }
}
}
