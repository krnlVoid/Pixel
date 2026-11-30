#pragma once

// include
#include "obj2.hpp"
#include "../lifetime.hpp"
#include "../bind.hpp"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <fontconfig/fontconfig.h>

#include <string>
#include <atomic>
#include <mutex>
#include <cstdint>
#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Pixel::OBJ {

namespace Internal {

    // FreeType's FT_Library and the glyph slot of each face are shared
    // process-wide state. A recursive mutex lets Text methods call each
    // other (clone/setFont/ensureSize/...) without self-deadlocking.
    inline std::recursive_mutex& fontMutex() {
        static std::recursive_mutex mutex;
        return mutex;
    }

    // FcInit()/FcFini() bracket the process lifetime so LeakSanitizer does
    // not report Fontconfig's lazily allocated configuration.
    struct FontconfigRuntime {
        bool initialized = false;

        FontconfigRuntime() {
            std::lock_guard<std::recursive_mutex> lock(fontMutex());
            initialized = FcInit() != FcFalse;
        }

        ~FontconfigRuntime() {
            std::lock_guard<std::recursive_mutex> lock(fontMutex());
            if (initialized)
                FcFini();
        }

        FontconfigRuntime(const FontconfigRuntime&) = delete;
        FontconfigRuntime& operator=(const FontconfigRuntime&) = delete;
    };

    inline FontconfigRuntime& fontconfigRuntime() {
        static FontconfigRuntime instance;
        return instance;
    }

} // namespace Internal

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

class Text : public Pixel::LifetimeToken,
             public Pixel::Bindable<Text> {
private:
    struct FontRuntime {
        FT_Library library = nullptr;

        FontRuntime() {
            std::lock_guard<std::recursive_mutex> lock(
                Internal::fontMutex()
            );
            FT_Init_FreeType(&library);
        }

        ~FontRuntime() {
            std::lock_guard<std::recursive_mutex> lock(
                Internal::fontMutex()
            );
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

    // Rasterised coverage masks are reused between frames. FreeType glyph
    // loading and rendering is by far the most expensive part of Text::draw();
    // the mask itself is tiny (a few dozen bytes per glyph).
    struct GlyphMask {
        bool valid = false;
        FT_UInt index = 0;
        int width = 0;
        int rows = 0;
        int left = 0;
        int top = 0;
        int advance = 0;
        std::vector<unsigned char> coverage;
    };

    struct Cache {
        std::unordered_map<std::uint32_t, GlyphMask> glyphs;
        std::unordered_map<std::uint64_t, int> kerning;
        std::string fontPath;
        unsigned int size = 0;
    } cache;

    struct FontState {
        FT_Face face = nullptr;
        std::string path;
        FontPreset preset = FontPreset::Inter;
        bool hasPreset = false;

        // Pixel size currently applied to face. FT_Set_Pixel_Sizes() is
        // comparatively expensive, so it is only called when style.size
        // differs from this value.
        unsigned int appliedSize = 0;
    } fontState;

    static std::atomic<FontPreset>& defaultPreset() {
        static std::atomic<FontPreset> preset{FontPreset::Inter};
        return preset;
    }

public:
    // Structured API: font lookup lives under Text::Font::... .
    struct Font {
        static const char* file(FontPreset);
        static const char* family(FontPreset);
        static std::string bundledPath(FontPreset);
    };

    // `smoothResize` scales text geometry gently; it has nothing to do with
    // glyph antialiasing. Definitions live in structured_api.hpp.
    struct Rendering {
        static bool resizesSmoothly(const Text&);
        static void setResizeSmoothly(Text&, bool);
    };

    struct Geometry {
        int x = 0;
        int y = 0;
    } geometry;

    struct Content {
        std::string value;
    } content;

    struct Style {
        uint32_t color = 0xFFFFFFFF;
        unsigned int size = 24;

        // Opt-in: draw this text slightly larger when the window grows.
        bool smoothResize = false;
    } style;

    Text(int x, int y, const std::string& value)
        : geometry{x, y}, content{value} {
        initialize(defaultPreset().load(std::memory_order_relaxed));
    }

    Text(int x, int y, const std::string& value, FontPreset preset)
        : geometry{x, y}, content{value} {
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
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );

        auto copy = std::make_unique<Text>(
            geometry.x, geometry.y, content.value
        );

        copy->style.color = style.color;
        copy->style.size = style.size;

        if (fontState.hasPreset)
            copy->setFont(fontState.preset);
        else if (!fontState.path.empty())
            copy->setFont(fontState.path);

        return copy;
    }

    bool isReady() const {
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );
        return fontState.face != nullptr;
    }

    // Affects Text objects created afterwards, including Button labels.
    static void setDefaultFont(FontPreset preset) {
        defaultPreset().store(preset, std::memory_order_relaxed);
    }

    static FontPreset defaultFont() {
        return defaultPreset().load(std::memory_order_relaxed);
    }

    FontPreset getFontPreset() const {
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );
        return fontState.preset;
    }

    bool usesPreset() const {
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );
        return fontState.hasPreset;
    }

    const std::string& getFontPath() const {
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );
        return fontState.path;
    }

    bool setFont(const std::string& name) {
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );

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

        const unsigned int initialSize =
            style.size != 0 ? style.size : 12u;

        if (FT_Set_Pixel_Sizes(newFace, 0, initialSize)) {
            FT_Done_Face(newFace);
            return false;
        }

        if (fontState.face)
            FT_Done_Face(fontState.face);

        fontState.face = newFace;
        fontState.path = path;
        fontState.appliedSize = initialSize;
        fontState.hasPreset = false;

        return true;
    }

    bool setFont(FontPreset preset) {
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );

        if (fontState.face && fontState.hasPreset && fontState.preset == preset)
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

        fontState.preset = usedFallback ? FontPreset::Sans : preset;
        fontState.hasPreset = true;
        return true;
    }

    bool setSize(unsigned int pixelSize) {
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );

        if (!fontState.face)
            return false;

        if (pixelSize == 0)
            pixelSize = fontState.appliedSize != 0 ? fontState.appliedSize : 12u;

        if (fontState.appliedSize == pixelSize) {
            style.size = pixelSize;
            return true;
        }

        if (FT_Set_Pixel_Sizes(fontState.face, 0, pixelSize))
            return false;

        style.size = pixelSize;
        fontState.appliedSize = pixelSize;
        return true;
    }

    template <typename Target, typename Scale = Pixel::Bind::NoScale>
    bool draw(Target& screen, const Scale& scale = Scale{}) {
        if (!Internal::validScreen(screen))
            return false;

        if (scale.active() && Pixel::Bind::drawDepth() == 0)
            Pixel::Bind::sync();

        Pixel::Detail::TextGeometryGuard guard(*this, scale);

        // Covers face metrics, glyph rasterisation and kerning. The mutex is
        // recursive because the helpers below are also called directly.
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );

        if (!ensureSize())
            return false;

        ensureGlyphCache();

        const int lineHeight = std::max(
            1,
            static_cast<int>(
                fontState.face->size->metrics.height >> 6
            )
        );

        int penX = geometry.x;

        int baseline = geometry.y + static_cast<int>(
            fontState.face->size->metrics.ascender >> 6
        );

        FT_UInt previousGlyph = 0;

        for (size_t i = 0; i < content.value.size();) {
            const uint32_t codepoint = decodeUTF8(content.value, i);

            if (codepoint == '\n') {
                penX = geometry.x;
                baseline += lineHeight;
                previousGlyph = 0;
                continue;
            }

            if (codepoint == '\r')
                continue;

            const GlyphMask& glyph = glyphFor(codepoint);

            if (!glyph.valid) {
                previousGlyph = 0;
                continue;
            }

            penX += kerningFor(previousGlyph, glyph.index);

            const int drawX = penX + glyph.left;
            const int drawY = baseline - glyph.top;

            for (int row = 0; row < glyph.rows; ++row) {
                const std::size_t rowOffset =
                    static_cast<std::size_t>(row) *
                    static_cast<std::size_t>(glyph.width);

                for (int col = 0; col < glyph.width; ++col) {
                    const unsigned char coverage =
                        glyph.coverage[rowOffset +
                                       static_cast<std::size_t>(col)];

                    if (!coverage)
                        continue;

                    const int px = drawX + col;
                    const int py = drawY + row;

                    if (px < 0 || py < 0 ||
                        px >= Internal::targetWidth(screen) ||
                        py >= Internal::targetHeight(screen))
                        continue;

                    blendPixel(screen, px, py, coverage);
                }
            }

            penX += glyph.advance;
            previousGlyph = glyph.index;
        }

        return true;
    }

    bool getVerticalMetrics(int& ascender, int& descender) {
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );

        if (!ensureSize())
            return false;

        ascender = static_cast<int>(
            fontState.face->size->metrics.ascender >> 6
        );

        descender = static_cast<int>(
            fontState.face->size->metrics.descender >> 6
        );

        return true;
    }

    int getWidth() {
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );

        if (!ensureSize())
            return 0;

        ensureGlyphCache();

        int penX = 0;
        int maxWidth = 0;

        FT_UInt previousGlyph = 0;

        for (size_t i = 0; i < content.value.size();) {
            uint32_t codepoint = decodeUTF8(content.value, i);

            if (codepoint == '\n') {
                maxWidth = std::max(maxWidth, penX);
                penX = 0;
                previousGlyph = 0;
                continue;
            }

            if (codepoint == '\r')
                continue;

            const GlyphMask& glyph = glyphFor(codepoint);

            if (!glyph.valid) {
                previousGlyph = 0;
                continue;
            }

            penX += kerningFor(previousGlyph, glyph.index);
            penX += glyph.advance;

            maxWidth = std::max(maxWidth, penX);
            previousGlyph = glyph.index;
        }

        return maxWidth;
    }

private:

    // Applies size to the face only when it changed. Public code may assign
    // size directly, so we compare against the value actually applied to the
    // FreeType face rather than tracking setter calls.
    bool ensureSize() {
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );

        if (!fontState.face)
            return false;

        if (fontState.appliedSize == style.size && style.size != 0)
            return true;

        // An invalid/zero requested size is not a reason to stop rendering:
        // keep the size that is already applied to the face, or the smallest
        // usable fallback when nothing was applied yet.
        const unsigned int requestedSize =
            style.size != 0 ? style.size
            : (fontState.appliedSize != 0 ? fontState.appliedSize : 12u);

        if (FT_Set_Pixel_Sizes(fontState.face, 0, requestedSize))
            return false;

        fontState.appliedSize = requestedSize;
        return true;
    }

    void ensureGlyphCache() {
        if (cache.fontPath != fontState.path || cache.size != fontState.appliedSize) {
            cache.glyphs.clear();
            cache.kerning.clear();
            cache.fontPath = fontState.path;
            cache.size = fontState.appliedSize;
        }
    }

    const GlyphMask& glyphFor(std::uint32_t codepoint) {
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );

        auto existing = cache.glyphs.find(codepoint);

        if (existing != cache.glyphs.end())
            return existing->second;

        GlyphMask mask;

        FT_UInt index = FT_Get_Char_Index(fontState.face, codepoint);

        if (index == 0)
            index = FT_Get_Char_Index(fontState.face, 0xFFFD);

        if (index == 0)
            index = FT_Get_Char_Index(fontState.face, '?');

        mask.index = index;

        if (index != 0 &&
            !FT_Load_Glyph(fontState.face, index, FT_LOAD_DEFAULT) &&
            !FT_Render_Glyph(fontState.face->glyph, FT_RENDER_MODE_NORMAL)) {

            const FT_GlyphSlot slot = fontState.face->glyph;
            const FT_Bitmap& bitmap = slot->bitmap;

            const unsigned int pitch = static_cast<unsigned int>(
                bitmap.pitch < 0 ? -bitmap.pitch : bitmap.pitch
            );

            mask.width = static_cast<int>(bitmap.width);
            mask.rows = static_cast<int>(bitmap.rows);
            mask.left = slot->bitmap_left;
            mask.top = slot->bitmap_top;
            mask.advance = static_cast<int>(slot->advance.x >> 6);
            mask.coverage.resize(
                static_cast<std::size_t>(mask.width) *
                static_cast<std::size_t>(mask.rows)
            );

            for (int row = 0; row < mask.rows; ++row) {
                const unsigned char* rowData =
                    bitmap.pitch >= 0
                        ? bitmap.buffer +
                          static_cast<std::size_t>(row) * pitch
                        : bitmap.buffer +
                          static_cast<std::size_t>(mask.rows - 1 - row) *
                              pitch;

                for (int col = 0; col < mask.width; ++col) {
                    unsigned char coverage = 0;

                    if (bitmap.pixel_mode == FT_PIXEL_MODE_GRAY) {
                        coverage = rowData[col];

                        if (bitmap.num_grays > 1 &&
                            bitmap.num_grays != 256) {
                            coverage = static_cast<unsigned char>(
                                static_cast<unsigned int>(coverage) * 255 /
                                (bitmap.num_grays - 1)
                            );
                        }
                    } else if (bitmap.pixel_mode == FT_PIXEL_MODE_MONO) {
                        coverage = (
                            rowData[static_cast<std::size_t>(col) / 8] &
                            (0x80 >> (col % 8))
                        ) ? 255 : 0;
                    } else {
                        continue;
                    }

                    mask.coverage[
                        static_cast<std::size_t>(row) *
                            static_cast<std::size_t>(mask.width) +
                        static_cast<std::size_t>(col)
                    ] = coverage;
                }
            }

            mask.valid = true;
        }

        return cache.glyphs.emplace(codepoint, std::move(mask)).first->second;
    }

    int kerningFor(FT_UInt previous, FT_UInt current) {
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );

        if (previous == 0 || current == 0 || !FT_HAS_KERNING(fontState.face))
            return 0;

        const std::uint64_t key =
            (static_cast<std::uint64_t>(previous) << 32) | current;

        auto existing = cache.kerning.find(key);

        if (existing != cache.kerning.end())
            return existing->second;

        int value = 0;
        FT_Vector kerning;

        if (!FT_Get_Kerning(
                fontState.face,
                previous,
                current,
                FT_KERNING_DEFAULT,
                &kerning)) {
            value = static_cast<int>(kerning.x >> 6);
        }

        cache.kerning[key] = value;
        return value;
    }

    void initialize(FontPreset preset) {
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );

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
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );

        if (fontState.face) {
            FT_Done_Face(fontState.face);
            fontState.face = nullptr;
        }

        fontState.appliedSize = 0;

        cache.glyphs.clear();
        cache.kerning.clear();
        cache.fontPath.clear();
        cache.size = 0;
    }

    static bool findFont(
        const std::string& family,
        std::string& outputPath
    ) {
        std::lock_guard<std::recursive_mutex> lock(
            Internal::fontMutex()
        );

        if (!Internal::fontconfigRuntime().initialized)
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

        // sourceOverCoverage() promotes a zero source alpha byte to 255
        // (legacy RGB_* convention) before applying glyph coverage, and
        // honours the destination alpha as well.
        screen.setPixel(
            x,
            y,
            Internal::sourceOverCoverage(background, style.color, coverage)
        );
    }
};

// Delayed measurement helper: Bind::readBounds() needs the real advance
// width, but Text is necessarily incomplete where that template is declared.
inline int textMeasuredWidth(const void* object) {
    return const_cast<Text*>(static_cast<const Text*>(object))->getWidth();
}

} // namespace Pixel::OBJ
