#pragma once

// include
#include "obj2.hpp"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <fontconfig/fontconfig.h>

#include <string>
#include <cstdint>
#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <memory>

namespace Pixel::OBJ {

// ------------------------------------------------------------
// BUNDLED FONT PRESETS
// ------------------------------------------------------------

// Inter is the default "normal" font; DejaVu Sans is the fallback.
// All presets ship in fonts/ and are UTF-8 capable (Latin, Greek,
// Cyrillic, ...). CJK needs a separate font.
enum class FontPreset {
    Inter,
    JetBrainsMono,
    Sans,
    Mono,
    Serif
};

inline const char* fontPresetFile(FontPreset preset) noexcept {
    switch (preset) {
        case FontPreset::JetBrainsMono:
            return "JetBrainsMono-Regular.ttf";
        case FontPreset::Sans:
            return "DejaVuSans.ttf";
        case FontPreset::Mono:
            return "DejaVuSansMono.ttf";
        case FontPreset::Serif:
            return "DejaVuSerif.ttf";
        case FontPreset::Inter:
        default:
            return "Inter-Regular.ttf";
    }
}

inline const char* fontPresetFamily(FontPreset preset) noexcept {
    switch (preset) {
        case FontPreset::JetBrainsMono:
            return "JetBrains Mono";
        case FontPreset::Sans:
            return "DejaVu Sans";
        case FontPreset::Mono:
            return "DejaVu Sans Mono";
        case FontPreset::Serif:
            return "DejaVu Serif";
        case FontPreset::Inter:
        default:
            return "Inter";
    }
}

// Find the shipped font file. CMake defines PIXEL_FONT_DIR; direct g++
// builds fall back to the usual source/build directory layouts.
inline std::string bundledFontPath(FontPreset preset) {
    const std::string file = fontPresetFile(preset);

    const auto exists = [](const std::string& path) {
        return std::ifstream(path, std::ios::binary).good();
    };

#ifdef PIXEL_FONT_DIR
    const std::string configured = std::string(PIXEL_FONT_DIR) + "/" + file;
    if (exists(configured))
        return configured;
#endif

    if (const char* env = std::getenv("PIXEL_FONTS_DIR")) {
        const std::string fromEnv = std::string(env) + "/" + file;
        if (exists(fromEnv))
            return fromEnv;
    }

    for (const char* base : {"fonts", "../fonts", "../../fonts"}) {
        const std::string candidate = std::string(base) + "/" + file;
        if (exists(candidate))
            return candidate;
    }

    return {};
}

class Text {
private:
    struct FontRuntime {
        FT_Library library = nullptr;

        FontRuntime() {
            FT_Init_FreeType(&library);
        }

        ~FontRuntime() {
            if (library)
                FT_Done_FreeType(library);
        }

        FontRuntime(const FontRuntime&) = delete;
        FontRuntime& operator=(const FontRuntime&) = delete;
    };

    static FontRuntime& runtime() {
        static FontRuntime instance;
        return instance;
    }

    FT_Face face_ = nullptr;
    std::string fontPath_;

    FontPreset fontPreset_ = FontPreset::Inter;
    bool hasFontPreset_ = false;

    // Pixel size currently applied to face_. FT_Set_Pixel_Sizes() is
    // comparatively expensive, so it is only called when size actually
    // differs from this value.
    unsigned int appliedSize_ = 0;

    static FontPreset& defaultPreset() {
        static FontPreset preset = FontPreset::Inter;
        return preset;
    }

public:
    int x = 0;
    int y = 0;

    std::string value;

    uint32_t color = 0xFFFFFFFF;
    unsigned int size = 24;

    Text(int x, int y, const std::string& value)
        : x(x), y(y), value(value) {
        initialize(defaultPreset());
    }

    Text(int x, int y, const std::string& value, FontPreset preset)
        : x(x), y(y), value(value) {
        initialize(preset);
    }

    ~Text() {
        cleanup();
    }

    Text(const Text&) = delete;
    Text& operator=(const Text&) = delete;

    Text(Text&&) = delete;
    Text& operator=(Text&&) = delete;

    // Independent copy with its own FreeType face. The font path is
    // reopened so both objects own their faces independently.
    std::unique_ptr<Text> clone() const {
        auto copy = std::make_unique<Text>(x, y, value);

        copy->color = color;
        copy->size = size;

        if (hasFontPreset_)
            copy->setFont(fontPreset_);
        else if (!fontPath_.empty())
            copy->setFont(fontPath_);

        return copy;
    }

    bool isReady() const {
        return face_ != nullptr;
    }

    // Affects Text objects created afterwards, including Button labels.
    static void setDefaultFont(FontPreset preset) {
        defaultPreset() = preset;
    }

    static FontPreset defaultFont() {
        return defaultPreset();
    }

    FontPreset getFontPreset() const {
        return fontPreset_;
    }

    bool usesPreset() const {
        return hasFontPreset_;
    }

    const std::string& getFontPath() const {
        return fontPath_;
    }

    bool setFont(const std::string& name) {
        FT_Library library = runtime().library;

        if (!library || name.empty())
            return false;

        std::string path;

        FT_Face newFace = nullptr;

        if (!FT_New_Face(
                library,
                name.c_str(),
                0,
                &newFace)) {
            path = name;
        }
        else {
            if (!findFont(name, path))
                return false;

            if (FT_New_Face(
                    library,
                    path.c_str(),
                    0,
                    &newFace)) {
                return false;
            }
        }

        if (FT_Select_Charmap(newFace, FT_ENCODING_UNICODE)) {
            FT_Done_Face(newFace);
            return false;
        }

        if (FT_Set_Pixel_Sizes(newFace, 0, size)) {
            FT_Done_Face(newFace);
            return false;
        }

        if (face_)
            FT_Done_Face(face_);

        face_ = newFace;
        fontPath_ = path;
        appliedSize_ = size;
        hasFontPreset_ = false;

        return true;
    }

    bool setFont(FontPreset preset) {
        if (face_ && hasFontPreset_ && fontPreset_ == preset)
            return true;

        std::string path = bundledFontPath(preset);
        bool usedFallback = false;

        // Explicit fallback: never let Fontconfig resolve "Inter" to some
        // unrelated system font when the bundled file is missing.
        if (path.empty() && preset != FontPreset::Sans) {
            path = bundledFontPath(FontPreset::Sans);
            usedFallback = !path.empty();
        }

        if (path.empty()) {
            if (!findFont(fontPresetFamily(FontPreset::Sans), path))
                return false;
            usedFallback = true;
        }

        if (!setFont(path))
            return false;

        fontPreset_ = usedFallback ? FontPreset::Sans : preset;
        hasFontPreset_ = true;
        return true;
    }

    bool setSize(unsigned int pixelSize) {
        if (!face_ || pixelSize == 0)
            return false;

        if (appliedSize_ == pixelSize) {
            size = pixelSize;
            return true;
        }

        if (FT_Set_Pixel_Sizes(face_, 0, pixelSize))
            return false;

        size = pixelSize;
        appliedSize_ = pixelSize;
        return true;
    }

    template <typename Target>
    bool draw(Target& screen) {
        if (!screen.initialized)
            return false;

        if (!ensureSize())
            return false;

        const int lineHeight = std::max(
            1,
            static_cast<int>(
                face_->size->metrics.height >> 6
            )
        );

        int penX = x;

        int baseline = y + static_cast<int>(
            face_->size->metrics.ascender >> 6
        );

        FT_UInt previousGlyph = 0;

        for (size_t i = 0; i < value.size();) {
            uint32_t codepoint = decodeUTF8(value, i);

            if (codepoint == '\n') {
                penX = x;
                baseline += lineHeight;
                previousGlyph = 0;
                continue;
            }

            if (codepoint == '\r')
                continue;

            FT_UInt glyphIndex =
                FT_Get_Char_Index(face_, codepoint);

            // Falls ein Zeichen fehlt, Ersatzzeichen versuchen.
            if (glyphIndex == 0) {
                glyphIndex = FT_Get_Char_Index(face_, 0xFFFD);

                if (glyphIndex == 0)
                    glyphIndex = FT_Get_Char_Index(face_, '?');
            }

            if (glyphIndex == 0) {
                previousGlyph = 0;
                continue;
            }

            if (previousGlyph && FT_HAS_KERNING(face_)) {
                FT_Vector kerning;

                if (!FT_Get_Kerning(
                        face_,
                        previousGlyph,
                        glyphIndex,
                        FT_KERNING_DEFAULT,
                        &kerning)) {
                    penX += static_cast<int>(kerning.x >> 6);
                }
            }

            if (FT_Load_Glyph(
                    face_,
                    glyphIndex,
                    FT_LOAD_DEFAULT)) {
                previousGlyph = 0;
                continue;
            }

            if (FT_Render_Glyph(
                    face_->glyph,
                    FT_RENDER_MODE_NORMAL)) {
                previousGlyph = 0;
                continue;
            }

            FT_GlyphSlot glyph = face_->glyph;
            FT_Bitmap& bitmap = glyph->bitmap;

            const int drawX = penX + glyph->bitmap_left;
            const int drawY = baseline - glyph->bitmap_top;

            const unsigned int pitch =
                static_cast<unsigned int>(
                    bitmap.pitch < 0
                        ? -bitmap.pitch
                        : bitmap.pitch
                );

            for (unsigned int row = 0;
                 row < bitmap.rows; ++row) {

                const unsigned char* rowData =
                    bitmap.pitch >= 0
                        ? bitmap.buffer + row * pitch
                        : bitmap.buffer +
                          (bitmap.rows - 1 - row) * pitch;

                for (unsigned int col = 0;
                     col < bitmap.width; ++col) {

                    const int px = drawX + static_cast<int>(col);
                    const int py = drawY + static_cast<int>(row);

                    if (px < 0 || py < 0 ||
                        px >= static_cast<int>(screen.width) ||
                        py >= static_cast<int>(screen.height))
                        continue;

                    unsigned char coverage = 0;

                    if (bitmap.pixel_mode == FT_PIXEL_MODE_GRAY) {
                        coverage = rowData[col];

                        if (bitmap.num_grays > 1 &&
                            bitmap.num_grays != 256) {
                            coverage = static_cast<unsigned char>(
                                static_cast<unsigned int>(coverage) *
                                255 /
                                (bitmap.num_grays - 1)
                            );
                        }
                    }
                    else if (bitmap.pixel_mode == FT_PIXEL_MODE_MONO) {
                        coverage = (
                            rowData[col / 8] &
                            (0x80 >> (col % 8))
                        ) ? 255 : 0;
                    }
                    else {
                        continue;
                    }

                    if (coverage)
                        blendPixel(screen, px, py, coverage);
                }
            }

            penX += static_cast<int>(glyph->advance.x >> 6);
            previousGlyph = glyphIndex;
        }

        return true;
    }

    bool getVerticalMetrics(int& ascender, int& descender) {
        if (!ensureSize())
            return false;

        ascender = static_cast<int>(
            face_->size->metrics.ascender >> 6
        );

        descender = static_cast<int>(
            face_->size->metrics.descender >> 6
        );

        return true;
    }

    int getWidth() {
        if (!ensureSize())
            return 0;

        int penX = 0;
        int maxWidth = 0;

        FT_UInt previousGlyph = 0;

        for (size_t i = 0; i < value.size();) {
            uint32_t codepoint = decodeUTF8(value, i);

            if (codepoint == '\n') {
                maxWidth = std::max(maxWidth, penX);
                penX = 0;
                previousGlyph = 0;
                continue;
            }

            if (codepoint == '\r')
                continue;

            FT_UInt glyphIndex = FT_Get_Char_Index(face_, codepoint);

            if (glyphIndex == 0) {
                glyphIndex = FT_Get_Char_Index(face_, 0xFFFD);

                if (glyphIndex == 0)
                    glyphIndex = FT_Get_Char_Index(face_, '?');
            }

            if (glyphIndex == 0) {
                previousGlyph = 0;
                continue;
            }

            if (previousGlyph && FT_HAS_KERNING(face_)) {
                FT_Vector kerning;

                if (!FT_Get_Kerning(
                        face_,
                        previousGlyph,
                        glyphIndex,
                        FT_KERNING_DEFAULT,
                        &kerning)) {
                    penX += static_cast<int>(kerning.x >> 6);
                }
            }

            if (FT_Load_Glyph(face_, glyphIndex, FT_LOAD_DEFAULT)) {
                previousGlyph = 0;
                continue;
            }

            penX += static_cast<int>(face_->glyph->advance.x >> 6);

            maxWidth = std::max(maxWidth, penX);
            previousGlyph = glyphIndex;
        }

        return maxWidth;
    }

private:

    // Applies size to the face only when it changed. Public code may assign
    // size directly, so we compare against the value actually applied to the
    // FreeType face rather than tracking setter calls.
    bool ensureSize() {
        if (!face_ || size == 0)
            return false;

        if (appliedSize_ == size)
            return true;

        if (FT_Set_Pixel_Sizes(face_, 0, size))
            return false;

        appliedSize_ = size;
        return true;
    }

    void initialize(FontPreset preset) {
        if (!runtime().library)
            return;

        if (!setFont(preset)) {
            // Last-resort system lookup if the bundled files are missing.
            if (!setFont("DejaVu Sans")) {
                setFont("Liberation Sans");
            }
        }
    }

    void cleanup() {
        if (face_) {
            FT_Done_Face(face_);
            face_ = nullptr;
        }

        appliedSize_ = 0;
    }

    static bool findFont(
        const std::string& family,
        std::string& outputPath
    ) {
        if (!FcInit())
            return false;

        FcPattern* pattern = FcPatternCreate();

        if (!pattern)
            return false;

        FcPatternAddString(
            pattern,
            FC_FAMILY,
            reinterpret_cast<const FcChar8*>(family.c_str())
        );

        FcConfigSubstitute(
            nullptr,
            pattern,
            FcMatchPattern
        );

        FcDefaultSubstitute(pattern);

        FcResult result;

        FcPattern* match = FcFontMatch(
            nullptr,
            pattern,
            &result
        );

        FcPatternDestroy(pattern);

        if (!match)
            return false;

        FcChar8* file = nullptr;

        bool found = (
            FcPatternGetString(
                match,
                FC_FILE,
                0,
                &file
            ) == FcResultMatch
        );

        if (found)
            outputPath = reinterpret_cast<const char*>(file);

        FcPatternDestroy(match);

        return found;
    }

    // UTF-8 Decoder
    static uint32_t decodeUTF8(
        const std::string& str,
        size_t& i
    ) {
        if (i >= str.size())
            return 0;

        const auto* s =
            reinterpret_cast<const unsigned char*>(str.data());

        unsigned char c = s[i++];

        if (c < 0x80)
            return c;

        uint32_t result = 0;
        uint32_t minimum = 0;
        unsigned int count = 0;

        if ((c & 0xE0) == 0xC0) {
            result = c & 0x1F;
            count = 1;
            minimum = 0x80;
        }
        else if ((c & 0xF0) == 0xE0) {
            result = c & 0x0F;
            count = 2;
            minimum = 0x800;
        }
        else if ((c & 0xF8) == 0xF0) {
            result = c & 0x07;
            count = 3;
            minimum = 0x10000;
        }
        else {
            return 0xFFFD;
        }

        if (i + count > str.size())
            return 0xFFFD;

        for (unsigned int n = 0; n < count; ++n) {
            unsigned char next = s[i];

            if ((next & 0xC0) != 0x80)
                return 0xFFFD;

            ++i;

            result = (result << 6) | (next & 0x3F);
        }

        if (result < minimum ||
            result > 0x10FFFF ||
            (result >= 0xD800 && result <= 0xDFFF)) {
            return 0xFFFD;
        }

        return result;
    }

    template <typename Target>
    void blendPixel(
        Target& screen,
        int x,
        int y,
        unsigned char coverage
    ) {
        uint32_t background = 0;

        if (!screen.getPixel(x, y, background))
            return;

        const unsigned int srcA =
            ((color >> 24) & 0xFF) * coverage / 255;

        if (srcA == 0)
            return;

        const unsigned int dstA =
            (background >> 24) & 0xFF;

        const unsigned int srcR = (color >> 16) & 0xFF;
        const unsigned int srcG = (color >> 8) & 0xFF;
        const unsigned int srcB = color & 0xFF;

        const unsigned int dstR = (background >> 16) & 0xFF;
        const unsigned int dstG = (background >> 8) & 0xFF;
        const unsigned int dstB = background & 0xFF;

        const unsigned int outA =
            srcA + dstA * (255 - srcA) / 255;

        if (outA == 0)
            return;

        auto blend = [&](unsigned int src,
                         unsigned int dst) -> uint32_t {

            const unsigned int premultiplied =
                src * srcA +
                dst * dstA * (255 - srcA) / 255;

            return std::min(
                255u,
                premultiplied / outA
            );
        };

        const uint32_t result =
            (outA << 24) |
            (blend(srcR, dstR) << 16) |
            (blend(srcG, dstG) << 8) |
            blend(srcB, dstB);

        screen.setPixel(x, y, result);
    }
};

} // namespace Pixel::OBJ
