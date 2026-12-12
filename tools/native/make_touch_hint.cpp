// tools/native/make_touch_hint.cpp (built and run by make_touch_hint.py): the card shown when a screen played only by
// touch turns the stick's touch cursor on, for the native games, written as touch_hint.h. FullDex's glass card (as the
// achievement card in main.cpp): a heading with the controller icon, then each control as a chip with what it does.
// The native games draw the card's and the chips' rounded shapes themselves (ntr_render.h); kept here, per language and
// for a 720p and a 1080p view, are the shapes' places and the ink of the letters and the icon, drawn with the
// interface's own lettering (ui_settings.h, SettingsArt) and icons (glass.h).
#include "ui.h"
#include <cstdio>
using namespace SettingsArt;
// (The native games' touch cursor: the right stick moves it and a click of the right stick touches, on every platform
// (libsim's sim_config.c: TouchJoyKey), not main.cpp's left trigger: so words of their own.)
struct Words { const char *code, *head, *chip[2], *act[2]; };
static const Words kWords[] = {
  {"en", "TOUCH CURSOR", {"RIGHT STICK", "PRESS RIGHT STICK"}, {"Move the cursor", "Touch"}},
  {"es", "CURSOR TÁCTIL", {"STICK DERECHO", "PULSAR STICK DERECHO"}, {"Mover el cursor", "Tocar"}},
  {"it", "CURSORE TOUCH", {"LEVETTA DESTRA", "PREMI LEVETTA DESTRA"}, {"Muovi il cursore", "Tocca"}},
  {"fr", "CURSEUR TACTILE", {"STICK DROIT", "CLIC STICK DROIT"}, {"Déplacer le curseur", "Toucher"}},
  {"de", "TOUCH-CURSOR", {"RECHTER STICK", "RECHTEN STICK DRÜCKEN"}, {"Cursor bewegen", "Tippen"}},
  {"pt", "CURSOR DE TOQUE", {"STICK DIREITO", "CLICAR STICK DIREITO"}, {"Mover o cursor", "Tocar"}},
  {"ja", "タッチカーソル", {"右スティック", "右スティック押し込み"}, {"カーソル移動", "タッチ"}},
  {"ko", "터치 커서", {"오른쪽 스틱", "오른쪽 스틱 누르기"}, {"커서 이동", "터치"}},
  {"zh", "触摸光标", {"右摇杆", "按下右摇杆"}, {"移动光标", "触摸"}},
};
// The card's look (main.cpp's achievement card): its colours, and its sizes at 720p (k 1).
static const uint32_t kAccent = 0x8CC8FFu, kChipInk = 0xDDE6F0u, kActInk = 0xF2F5F9u;
struct Layout { int w, h, headBottom, chip[2][4]; };
static Layout Lay(const Words &t, float k, Canvas *c) {
  auto K = [&](float v) { return (int)std::lround(v * k); };
  const int pad = K(18), headH = K(28), chipH = K(36), rowH = K(46), fHead = K(17), fChip = K(16), fAct = K(23), gap = K(18);
  int chipW = 0, actW = 0;
  for (int i = 0; i < 2; i++) { chipW = std::max(chipW, W(t.chip[i], fChip, true) + K(36)); actW = std::max(actW, W(t.act[i], fAct, true, false)); }
  const int headW = K(30) + W(t.head, fHead, true);
  Layout L{};
  L.w = pad + std::max(chipW + gap + actW, headW) + pad;
  L.h = pad + headH + 2 * rowH - (rowH - chipH) + pad;
  L.headBottom = pad + headH - K(4);
  for (int i = 0; i < 2; i++) { L.chip[i][0] = pad; L.chip[i][1] = pad + headH + i * rowH; L.chip[i][2] = chipW; L.chip[i][3] = chipH; }
  if (c) { // (the ink: white on black, its cover read back)
    Glass::DrawIcon(*c, Glass::I_PAD, pad + K(11), pad + K(10), K(11), 0xFFFFFFFFu);
    T(*c, pad + K(30), pad + K(16), t.head, fHead, 0xFFFFFFFFu, true);
    for (int i = 0; i < 2; i++) {
      const int *r = L.chip[i];
      T(*c, r[0] + (chipW - W(t.chip[i], fChip, true)) / 2, r[1] + chipH / 2 + K(6), t.chip[i], fChip, 0xFFFFFFFFu, true);
      T(*c, r[0] + chipW + gap, r[1] + chipH / 2 + K(8), t.act[i], fAct, 0xFFFFFFFFu, true, false);
    }
  }
  return L;
}
int main(int argc, char **argv) {
  if (argc < 2) return 2;
  if ((int)(sizeof kWords / sizeof kWords[0]) != UiLang::CodeCount) { fprintf(stderr, "words for each of the %d languages\n", UiLang::CodeCount); return 1; }
  const float scales[2] = {1.0f, 1.5f};
  std::string body, table;
  for (int l = 0; l < UiLang::CodeCount; l++) {
    const Words &t = kWords[l];
    if (strcmp(t.code, UiLang::Codes[l])) { fprintf(stderr, "language %d is %s, not %s\n", l, UiLang::Codes[l], t.code); return 1; }
    UiLang::lang = l;
    CleanFont::Cjk() = true; /* (Japanese, Korean and Chinese drawn smooth (Noto Sans), as the launcher draws them) */
    for (int s = 0; s < 2; s++) {
      Layout L = Lay(t, scales[s], nullptr);
      if (L.w > (int)(1280 * scales[s]) - 64) { fprintf(stderr, "%s: the card is %d wide\n", t.code, L.w); return 1; }
      Canvas c; c.Resize(L.w, L.h); std::fill(c.px.begin(), c.px.end(), 0xFF000000u);
      Lay(t, scales[s], &c);
      // (cover: run-length coded, a run of n zeros is 0 n)
      std::vector<uint8_t> out; int ink = 0;
      for (int i = 0; i < L.w * L.h;) {
        const uint8_t a = (uint8_t)((c.px[i] >> 8) & 0xFF); /* (green: the white ink's cover over black) */
        if (!a) { int n = 0; while (i < L.w * L.h && !((c.px[i] >> 8) & 0xFF) && n < 255) { n++; i++; } out.push_back(0); out.push_back((uint8_t)n); }
        else { out.push_back(a); i++; ink++; }
      }
      char name[48]; snprintf(name, sizeof name, "kTouchHint_%s_%d", t.code, s);
      body += "static const uint8_t " + std::string(name) + "[" + std::to_string(out.size()) + "] = {";
      for (size_t i = 0; i < out.size(); i++) { if (i % 40 == 0) body += "\n"; body += std::to_string(out[i]) + ","; }
      body += "\n};\n";
      char row[256];
      snprintf(row, sizeof row, "  { \"%s\", %.1ff, %s, (int)sizeof %s, %d, %d, %d, {{%d, %d, %d, %d}, {%d, %d, %d, %d}} },\n", t.code, scales[s], name, name,
               L.w, L.h, L.headBottom, L.chip[0][0], L.chip[0][1], L.chip[0][2], L.chip[0][3], L.chip[1][0], L.chip[1][1], L.chip[1][2], L.chip[1][3]);
      table += row;
      printf("%s x%.1f: %d x %d, %d ink pixels, %zu bytes\n", t.code, scales[s], L.w, L.h, ink, out.size());
      if (argc > 2 && s == 0) { // (a preview: the card as main.cpp would draw it, on grey)
        Canvas p; p.Resize(L.w + 40, L.h + 40); std::fill(p.px.begin(), p.px.end(), 0xFF5A6478u);
        Glass::Round(p, 20, 20, L.w, L.h, 20, 0xEB1E222Bu, 0x3DFFFFFFu, 1.0f);
        for (int i = 0; i < 2; i++) Glass::Round(p, 20 + L.chip[i][0], 20 + L.chip[i][1], L.chip[i][2], L.chip[i][3], L.chip[i][3] / 2.0f, 0xFF0E1219u, 0x30FFFFFFu, 1.0f);
        Glass::DrawIcon(p, Glass::I_PAD, 20 + 18 + 11, 20 + 18 + 10, 11, 0xFF000000u | kAccent);
        auto K = [&](float v) { return (int)std::lround(v); };
        T(p, 20 + 18 + 30, 20 + 18 + 16, t.head, 17, 0xFF000000u | kAccent, true);
        for (int i = 0; i < 2; i++) {
          const int *r = L.chip[i];
          T(p, 20 + r[0] + (r[2] - W(t.chip[i], 16, true)) / 2, 20 + r[1] + r[3] / 2 + 6, t.chip[i], 16, 0xFF000000u | kChipInk, true);
          T(p, 20 + r[0] + r[2] + 18, 20 + r[1] + r[3] / 2 + 8, t.act[i], 23, 0xFF000000u | kActInk, true, false);
        }
        (void)K;
        char fn[256]; snprintf(fn, sizeof fn, "%s/prev-%s.ppm", argv[2], t.code);
        FILE *f = fopen(fn, "wb"); fprintf(f, "P6 %d %d 255\n", p.w, p.h);
        for (uint32_t q : p.px) { uint8_t rgb[3] = {(uint8_t)(q >> 16), (uint8_t)(q >> 8), (uint8_t)q}; fwrite(rgb, 1, 3, f); }
        fclose(f);
      }
    }
  }
  FILE *o = fopen(argv[1], "w");
  if (!o) return 1;
  fprintf(o, "// touch_hint.h -- written by tools/native/make_touch_hint.py: do not edit, run it again.\n"
             "// The card for a screen played only by touch (the stick's touch cursor), for the native games, which have no fonts:\n"
             "// per language and view size (scale 1: 720p, 1.5: 1080p) the card's size, the heading's bottom, the two chips'\n"
             "// rectangles, and the ink of its letters and icon (cover, run-length coded: a run of n zeros is 0 n), drawn with\n"
             "// the interface's lettering and icons. The heading's ink is the accent, the chips' their own, the rest white.\n"
             "#pragma once\n#include <cstdint>\n"
             "struct TouchHint { const char *lang; float scale; const uint8_t *cover; int coverLen; int w, h, headBottom; int chip[2][4]; };\n"
             "static const uint32_t kTouchHintAccent = 0x%06X, kTouchHintChipInk = 0x%06X, kTouchHintActInk = 0x%06X;\n",
          kAccent, kChipInk, kActInk);
  fputs(body.c_str(), o);
  fprintf(o, "static const TouchHint kTouchHints[] = {\n%s};\n", table.c_str());
  fclose(o);
  return 0;
}
