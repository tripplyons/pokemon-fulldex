// tools/native/make_sm_words.cpp (built and run by make_sm_words.py): BATTLE BUTTONS: SUN AND MOON's words
// (frontend/sm_buttons_art.h) for the native games, written as sm_words.h: per language the ink's cover of each
// pixel, run-length coded, and the four labels.
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include "sm_buttons_art.h"
#include <map>
int main(int argc, char** argv) {
  FILE* o = fopen(argv[1], "w");
  fprintf(o, "// sm_words.h -- written by tools/native/make_sm_words.py: do not edit, run it again.\n"
             "// BATTLE BUTTONS: SUN AND MOON's words (frontend/sm_buttons_art.h) for the native games, which have no fonts:\n"
             "// per language the ink's cover of each pixel (run-length coded: a run of n zeros is 0 n, else the value) and the labels;\n"
             "// the picture is each label's button colour blended to the ink (0x100E12) by that cover, as sm_buttons_art.h makes it.\n#pragma once\n#include <cstdint>\n"
             "struct SmWords { const char* lang; const uint8_t* cover; int coverLen; int label[4][4]; float cap[4][2]; };\n");
  const int langs[] = {0, 1, 2, 3, 4};
  for (int lang : langs) {
    SmButtonsArt::Ensure(lang);
    const uint32_t* p = SmButtonsArt::Pixels();
    std::vector<uint8_t> cov(256 * 192, 0);
    const uint32_t ink = 0x100E12;
    for (int b = 0; b < 4; b++) {
      const SmButtons::Label& l = SmButtons::S().label[b];
      const uint32_t fill = SmButtons::LookOf(b).fill;
      int sh = 0, best = -1; for (int k = 0; k <= 16; k += 8) { int d = std::abs((int)((fill >> k) & 0xFF) - (int)((ink >> k) & 0xFF)); if (d > best) { best = d; sh = k; } }
      for (int y = l.y; y < l.y + l.h; y++) for (int x = l.x; x < l.x + l.w; x++) {
        const float f = (fill >> sh) & 0xFF, i = (ink >> sh) & 0xFF, v = (p[y * 256 + x] >> sh) & 0xFF;
        cov[y * 256 + x] = (uint8_t)std::clamp((int)std::lround((f - v) / (f - i) * 255), 0, 255);
      }
    }
    std::vector<uint8_t> out;
    for (int i = 0; i < 256*192;) {
      const uint8_t a = cov[i];
      if (!a) { int n = 0; while (i < 256*192 && !cov[i] && n < 255) { n++; i++; } out.push_back(0); out.push_back((uint8_t)n); }
      else { out.push_back(a); i++; }
    }
    fprintf(o, "static const uint8_t kSmWords_%s[%zu] = {", UiLang::Codes[lang], out.size());
    for (size_t i = 0; i < out.size(); i++) fprintf(o, "%s%u,", i % 40 ? "" : "\n", out[i]);
    fprintf(o, "\n};\n");
  }
  fprintf(o, "static const SmWords kSmWords[] = {\n");
  for (int lang : langs) {
    SmButtonsArt::Ensure(lang);
    fprintf(o, "  { \"%s\", kSmWords_%s, (int)sizeof kSmWords_%s, {", UiLang::Codes[lang], UiLang::Codes[lang], UiLang::Codes[lang]);
    for (auto& l : SmButtons::S().label) fprintf(o, "{%d, %d, %d, %d}, ", l.x, l.y, l.w, l.h);
    fprintf(o, "}, {");
    for (auto& l : SmButtons::S().label) fprintf(o, "{%.2ff, %.2ff}, ", l.capTop, l.capH);
    fprintf(o, "} },\n");
  }
  fprintf(o, "};\n");
  fclose(o);
}
