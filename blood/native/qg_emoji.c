// Colour emoji: the UI's text engine only draws glyphs in one colour, so each emoji is taken from
// the desktop's colour emoji font as a small picture. Called from the window's thread only.
#include <ft2build.h>
#include FT_FREETYPE_H
#include <fontconfig/fontconfig.h>
#include <hb-ft.h>
#include <hb.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

static FT_Library library;
static FT_Face face;
static hb_font_t *font;

static bool open_font(void) {
    static bool tried;
    if (tried) return font != NULL;
    tried = true;
    if (!FcInit() || FT_Init_FreeType(&library)) return false;
    FcPattern *want = FcNameParse((const FcChar8 *)"emoji:color=true");
    if (!want) return false;
    FcConfigSubstitute(NULL, want, FcMatchPattern);
    FcDefaultSubstitute(want);
    FcResult result;
    FcFontSet *set = FcFontSort(NULL, want, FcTrue, NULL, &result);
    for (int i = 0; set && i < set->nfont && i < 16 && !font; i++) {
        FcChar8 *file;
        int index = 0;
        if (FcPatternGetString(set->fonts[i], FC_FILE, 0, &file) != FcResultMatch) continue;
        FcPatternGetInteger(set->fonts[i], FC_INDEX, 0, &index);
        if (FT_New_Face(library, (const char *)file, index, &face)) continue;
        // Only fonts that hold ready-made pictures.
        int best = 0;
        for (int s = 1; s < face->num_fixed_sizes; s++)
            if (face->available_sizes[s].height > face->available_sizes[best].height) best = s;
        if (FT_HAS_COLOR(face) && face->num_fixed_sizes > 0 && !FT_Select_Size(face, best)) font = hb_ft_font_create_referenced(face);
        if (!font) FT_Done_Face(face);
    }
    if (set) FcFontSetDestroy(set);
    FcPatternDestroy(want);
    return font != NULL;
}

// Paints the emoji `text` as side x side straight-alpha RGBA. 0 when the font has no picture of it.
uint32_t qg_emoji_paint(const uint8_t *text, uint64_t len, uint8_t *out, uint64_t cap, uint32_t side) {
    if (!side || side > 512 || cap < (uint64_t)side * side * 4 || !len || len > 256 || !open_font()) return 0;
    hb_buffer_t *b = hb_buffer_create();
    hb_buffer_add_utf8(b, (const char *)text, (int)len, 0, (int)len);
    hb_buffer_guess_segment_properties(b);
    hb_shape(font, b, NULL, 0);
    unsigned n = 0;
    hb_glyph_info_t *glyphs = hb_buffer_get_glyph_infos(b, &n);
    // A sequence the font does not know falls apart: show its first part.
    uint32_t glyph = n ? glyphs[0].codepoint : 0;
    hb_buffer_destroy(b);
    if (!glyph || FT_Load_Glyph(face, glyph, FT_LOAD_COLOR)) return 0;
    const FT_Bitmap *m = &face->glyph->bitmap;
    if (m->pixel_mode != FT_PIXEL_MODE_BGRA || !m->buffer || !m->width || !m->rows || m->pitch <= 0) return 0;
    memset(out, 0, (size_t)side * side * 4);
    uint32_t large = m->width > m->rows ? m->width : m->rows;
    double step = (double)large / side;
    double left = (m->width - (double)large) / 2, top = (m->rows - (double)large) / 2;
    for (uint32_t y = 0; y < side; y++) {
        for (uint32_t x = 0; x < side; x++) {
            // The mean of the source pixels this one covers; their colours are premultiplied.
            double x0 = left + x * step, x1 = x0 + step, y0 = top + y * step, y1 = y0 + step, sum[4] = {0}, area = 0;
            for (int sy = (int)(y0 < 0 ? 0 : y0); sy < y1 && sy < (int)m->rows; sy++) {
                double h = (sy + 1 < y1 ? sy + 1 : y1) - (sy > y0 ? sy : y0);
                if (h <= 0) continue;
                for (int sx = (int)(x0 < 0 ? 0 : x0); sx < x1 && sx < (int)m->width; sx++) {
                    double w = (sx + 1 < x1 ? sx + 1 : x1) - (sx > x0 ? sx : x0);
                    if (w <= 0) continue;
                    const uint8_t *p = m->buffer + (size_t)sy * (size_t)m->pitch + (size_t)sx * 4;
                    for (int c = 0; c < 4; c++) sum[c] += p[c] * w * h;
                    area += w * h;
                }
            }
            if (area <= 0 || sum[3] <= 0) continue;
            uint8_t *o = out + ((size_t)y * side + x) * 4;
            for (int c = 0; c < 3; c++) {
                double v = sum[2 - c] * 255 / sum[3] + 0.5;
                o[c] = (uint8_t)(v > 255 ? 255 : v);
            }
            o[3] = (uint8_t)(sum[3] / (step * step) + 0.5);
        }
    }
    return 1;
}
