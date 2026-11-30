#pragma once

// include
#include <cstdint>

namespace Color {

constexpr std::uint32_t RGBA(
    std::uint8_t r,
    std::uint8_t g,
    std::uint8_t b,
    std::uint8_t a = 255
) {
    return (static_cast<std::uint32_t>(a) << 24) |
           (static_cast<std::uint32_t>(r) << 16) |
           (static_cast<std::uint32_t>(g) << 8) |
           static_cast<std::uint32_t>(b);
}

constexpr std::uint32_t RGB(
    std::uint8_t r,
    std::uint8_t g,
    std::uint8_t b
) {
    return RGBA(r, g, b, 255);
}

// Primary & Secondary (1–8)
constexpr std::uint32_t RGB_BLACK   = 0x000000;
constexpr std::uint32_t RGB_WHITE   = 0xFFFFFF;
constexpr std::uint32_t RGB_RED     = 0xFF0000;
constexpr std::uint32_t RGB_GREEN   = 0x00FF00;
constexpr std::uint32_t RGB_BLUE    = 0x0000FF;
constexpr std::uint32_t RGB_CYAN    = 0x00FFFF;
constexpr std::uint32_t RGB_MAGENTA = 0xFF00FF;
constexpr std::uint32_t RGB_YELLOW  = 0xFFFF00;

// Grayscale Ramp (9–18)
constexpr std::uint32_t RGB_GRAY    = 0x808080;
constexpr std::uint32_t RGB_DGRAY   = 0x404040;
constexpr std::uint32_t RGB_DIMGRAY = 0x696969;
constexpr std::uint32_t RGB_SILVER  = 0xC0C0C0;
constexpr std::uint32_t RGB_GRAYISH = 0xA9A9A9;
constexpr std::uint32_t RGB_BLACK2  = 0x1A1A1A;
constexpr std::uint32_t RGB_GRAY2   = 0x555555;
constexpr std::uint32_t RGB_GRAY3   = 0x999999;
constexpr std::uint32_t RGB_GRAY4   = 0xBBBBBB;
constexpr std::uint32_t RGB_WHITE2  = 0xF0F0F0;

// Red Spectrum (19–28)
constexpr std::uint32_t RGB_LRED    = 0xFF7777;
constexpr std::uint32_t RGB_CRIMSON = 0xDC143C;
constexpr std::uint32_t RGB_CARMINE = 0x960018;
constexpr std::uint32_t RGB_SALMON  = 0xFA8072;
constexpr std::uint32_t RGB_TOMATO  = 0xFF6347;
constexpr std::uint32_t RGB_CORAL   = 0xFF7F50;
constexpr std::uint32_t RGB_RED2    = 0xFF3333;
constexpr std::uint32_t RGB_BROWN   = 0xA52A2A;
constexpr std::uint32_t RGB_MAROON  = 0x800000;
constexpr std::uint32_t RGB_DARKRED = 0x8B0000;

// Green Spectrum (29–38)
constexpr std::uint32_t RGB_LGREEN  = 0x77FF77;
constexpr std::uint32_t RGB_LIME    = 0x00FF00;
constexpr std::uint32_t RGB_OLIVE   = 0x808000;
constexpr std::uint32_t RGB_FOREST  = 0x228B22;
constexpr std::uint32_t RGB_SEAGREEN= 0x2E8B57;
constexpr std::uint32_t RGB_EMERALD = 0x50C878;
constexpr std::uint32_t RGB_OLIVE2  = 0x6B8E23;
constexpr std::uint32_t RGB_GREEN2  = 0x008000;
constexpr std::uint32_t RGB_TEAL    = 0x008080;
constexpr std::uint32_t RGB_DARKGREEN=0x006400;

// Blue Spectrum (39–48)
constexpr std::uint32_t RGB_LBLUE   = 0x7777FF;
constexpr std::uint32_t RGB_NAVY    = 0x000080;
constexpr std::uint32_t RGB_COBALT  = 0x0047AB;
constexpr std::uint32_t RGB_SKYBLUE = 0x87CEEB;
constexpr std::uint32_t RGB_AZURE   = 0x007FFF;
constexpr std::uint32_t RGB_STEEL   = 0x4682B4;
constexpr std::uint32_t RGB_DODGER  = 0x1E90FF;
constexpr std::uint32_t RGB_BLUE2   = 0x0000EE;
constexpr std::uint32_t RGB_INDIGO  = 0x4B0082;
constexpr std::uint32_t RGB_DARKBLUE= 0x00008B;

// Purple & Violet (49–58)
constexpr std::uint32_t RGB_PURPLE  = 0x800080;
constexpr std::uint32_t RGB_VIOLET  = 0xEE82EE;
constexpr std::uint32_t RGB_PLUM    = 0xDDA0DD;
constexpr std::uint32_t RGB_LAVENDER= 0xE6E6FA;
constexpr std::uint32_t RGB_ORCHID  = 0xDA70D6;
constexpr std::uint32_t RGB_MAGENTA2= 0xFF00FF;
constexpr std::uint32_t RGB_THISTLE = 0xD8BFD8;
constexpr std::uint32_t RGB_DARKVIO = 0x9400D3;
constexpr std::uint32_t RGB_BLUEVIO = 0x8A2BE2;
constexpr std::uint32_t RGB_REDBLUE = 0x8B008B;

// Orange & Yellow (59–68)
constexpr std::uint32_t RGB_ORANGE  = 0xFFA500;
constexpr std::uint32_t RGB_GOLD    = 0xFFD700;
constexpr std::uint32_t RGB_GOLDEN  = 0xFFDF00;
constexpr std::uint32_t RGB_AMBER   = 0xFFBF00;
constexpr std::uint32_t RGB_GOLDEN2 = 0xDAA520;
constexpr std::uint32_t RGB_GOLDEN3 = 0xB8860B;
constexpr std::uint32_t RGB_YELLOW2 = 0xFFFF00;
constexpr std::uint32_t RGB_LIMEG   = 0x32CD32;
constexpr std::uint32_t RGB_CHART   = 0x7FFF00;
constexpr std::uint32_t RGB_KHAKI   = 0xF0E68C;

// Pink & Brown (69–78)
constexpr std::uint32_t RGB_PINK    = 0xFFC0CB;
constexpr std::uint32_t RGB_DARKPINK= 0xFF1493;
constexpr std::uint32_t RGB_HOTPINK = 0xFF69B4;
constexpr std::uint32_t RGB_PINK2   = 0xFFB6C1;
constexpr std::uint32_t RGB_ROSE    = 0xFF007F;
constexpr std::uint32_t RGB_BROWN2  = 0xA52A2A;
constexpr std::uint32_t RGB_CHOCO   = 0xD2691E;
constexpr std::uint32_t RGB_SAND    = 0xF4A460;
constexpr std::uint32_t RGB_WHEAT   = 0xF5DEB3;
constexpr std::uint32_t RGB_TAN     = 0xD2B48C;

// Teal, Turquoise & Special (79–88)
constexpr std::uint32_t RGB_TEAL2   = 0x008080;
constexpr std::uint32_t RGB_TURQ    = 0x40E0D0;
constexpr std::uint32_t RGB_MINT    = 0x3BB2FF;
constexpr std::uint32_t RGB_AQUA    = 0x00FFFF;
constexpr std::uint32_t RGB_MINT2   = 0x98FF98;
constexpr std::uint32_t RGB_SEA     = 0x2E8B57;
constexpr std::uint32_t RGB_OCEAN   = 0x0077BE;
constexpr std::uint32_t RGB_BLUE3   = 0x0066CC;
constexpr std::uint32_t RGB_BLUE4   = 0x003366;
constexpr std::uint32_t RGB_NAVY2   = 0x001F3F;

// Neons & Pastels (89–100)
constexpr std::uint32_t RGB_NEON    = 0x39FF14;
constexpr std::uint32_t RGB_PINK3   = 0xFF6EC7;
constexpr std::uint32_t RGB_BERLIN  = 0xE32636;
constexpr std::uint32_t RGB_PEACH   = 0xFFCBA4;
constexpr std::uint32_t RGB_IVORY   = 0xFFFFF0;
constexpr std::uint32_t RGB_BEIGE   = 0xF5F5DC;
constexpr std::uint32_t RGB_LAVEN   = 0x967BB6;
constexpr std::uint32_t RGB_MIDNIGHT= 0x191970;
constexpr std::uint32_t RGB_CHARCOAL= 0x36454F;
constexpr std::uint32_t RGB_SMOKE   = 0x737373;
constexpr std::uint32_t RGB_OGREN   = 0x7CFC00;
constexpr std::uint32_t RGB_ORANGE2 = 0xFF8C00;



// Primary & Secondary (1–8)
constexpr std::uint32_t RGBA_BLACK   = 0xFF000000;
constexpr std::uint32_t RGBA_WHITE   = 0xFFFFFFFF;
constexpr std::uint32_t RGBA_RED     = 0xFFFF0000;
constexpr std::uint32_t RGBA_GREEN   = 0xFF00FF00;
constexpr std::uint32_t RGBA_BLUE    = 0xFF0000FF;
constexpr std::uint32_t RGBA_CYAN    = 0xFF00FFFF;
constexpr std::uint32_t RGBA_MAGENTA = 0xFFFF00FF;
constexpr std::uint32_t RGBA_YELLOW  = 0xFFFFFF00;

// Grayscale Ramp (9–18)
constexpr std::uint32_t RGBA_GRAY    = 0xFF808080;
constexpr std::uint32_t RGBA_DGRAY   = 0xFF404040;
constexpr std::uint32_t RGBA_DIMGRAY = 0xFF696969;
constexpr std::uint32_t RGBA_SILVER  = 0xFFC0C0C0;
constexpr std::uint32_t RGBA_GRAYISH = 0xFFA9A9A9;
constexpr std::uint32_t RGBA_BLACK2  = 0xFF1A1A1A;
constexpr std::uint32_t RGBA_GRAY2   = 0xFF555555;
constexpr std::uint32_t RGBA_GRAY3   = 0xFF999999;
constexpr std::uint32_t RGBA_GRAY4   = 0xFFBBBBBB;
constexpr std::uint32_t RGBA_WHITE2  = 0xFFF0F0F0;

// Red Spectrum (19–28)
constexpr std::uint32_t RGBA_LRED    = 0xFFFF7777;
constexpr std::uint32_t RGBA_CRIMSON = 0xFFDC143C;
constexpr std::uint32_t RGBA_CARMINE = 0xFF960018;
constexpr std::uint32_t RGBA_SALMON  = 0xFFFA8072;
constexpr std::uint32_t RGBA_TOMATO  = 0xFFFF6347;
constexpr std::uint32_t RGBA_CORAL   = 0xFFFF7F50;
constexpr std::uint32_t RGBA_RED2    = 0xFFFF3333;
constexpr std::uint32_t RGBA_BROWN   = 0xFFA52A2A;
constexpr std::uint32_t RGBA_MAROON  = 0xFF800000;
constexpr std::uint32_t RGBA_DARKRED = 0xFF8B0000;
[[deprecated("use Color::RGBA_DARKRED")]]
constexpr std::uint32_t RGBADARKRED = RGBA_DARKRED;

// Green Spectrum (29–38)
constexpr std::uint32_t RGBA_LGREEN   = 0xFF77FF77;
constexpr std::uint32_t RGBA_LIME     = 0xFF00FF00;
constexpr std::uint32_t RGBA_OLIVE    = 0xFF808000;
constexpr std::uint32_t RGBA_FOREST   = 0xFF228B22;
constexpr std::uint32_t RGBA_SEAGREEN = 0xFF2E8B57;
constexpr std::uint32_t RGBA_EMERALD  = 0xFF50C878;
constexpr std::uint32_t RGBA_OLIVE2   = 0xFF6B8E23;
constexpr std::uint32_t RGBA_GREEN2   = 0xFF008000;
constexpr std::uint32_t RGBA_TEAL     = 0xFF008080;
constexpr std::uint32_t RGBA_DARKGREEN= 0xFF006400;

// Blue Spectrum (39–48)
constexpr std::uint32_t RGBA_LBLUE    = 0xFF7777FF;
constexpr std::uint32_t RGBA_NAVY     = 0xFF000080;
constexpr std::uint32_t RGBA_COBALT   = 0xFF0047AB;
constexpr std::uint32_t RGBA_SKYBLUE  = 0xFF87CEEB;
constexpr std::uint32_t RGBA_AZURE    = 0xFF007FFF;
[[deprecated("use Color::RGBA_AZURE")]]
constexpr std::uint32_t RGBA_ZURE    = RGBA_AZURE;
constexpr std::uint32_t RGBA_STEEL    = 0xFF4682B4;
constexpr std::uint32_t RGBA_DODGER   = 0xFF1E90FF;
constexpr std::uint32_t RGBA_BLUE2    = 0xFF0000EE;
constexpr std::uint32_t RGBA_INDIGO   = 0xFF4B0082;
constexpr std::uint32_t RGBA_DARKBLUE = 0xFF00008B;

// Purple & Violet (49–58)
constexpr std::uint32_t RGBA_PURPLE   = 0xFF800080;
constexpr std::uint32_t RGBA_VIOLET   = 0xFFEE82EE;
constexpr std::uint32_t RGBA_PLUM     = 0xFFDDA0DD;
constexpr std::uint32_t RGBA_LAVENDER = 0xFFE6E6FA;
constexpr std::uint32_t RGBA_ORCHID   = 0xFFDA70D6;
constexpr std::uint32_t RGBA_MAGENTA2 = 0xFFFF00FF;
constexpr std::uint32_t RGBA_THISTLE  = 0xFFD8BFD8;
constexpr std::uint32_t RGBA_DARKVIO  = 0xFF9400D3;
constexpr std::uint32_t RGBA_BLUEVIO  = 0xFF8A2BE2;
constexpr std::uint32_t RGBA_REDBLUE  = 0xFF8B008B;

// Orange & Yellow (59–68)
constexpr std::uint32_t RGBA_ORANGE  = 0xFFFFA500;
constexpr std::uint32_t RGBA_GOLD    = 0xFFFFD700;
constexpr std::uint32_t RGBA_GOLDEN  = 0xFFFFDF00;
constexpr std::uint32_t RGBA_AMBER   = 0xFFFFBF00;
constexpr std::uint32_t RGBA_GOLDEN2 = 0xFFDAA520;
constexpr std::uint32_t RGBA_GOLDEN3 = 0xFFB8860B;
constexpr std::uint32_t RGBA_YELLOW2 = 0xFFFFFF00;
constexpr std::uint32_t RGBA_LIMEG   = 0xFF32CD32;
constexpr std::uint32_t RGBA_CHART   = 0xFF7FFF00;
constexpr std::uint32_t RGBA_KHAKI   = 0xFFF0E68C;

// Pink & Brown (69–78)
constexpr std::uint32_t RGBA_PINK     = 0xFFFFC0CB;
constexpr std::uint32_t RGBA_DARKPINK = 0xFFFF1493;
constexpr std::uint32_t RGBA_HOTPINK  = 0xFFFF69B4;
constexpr std::uint32_t RGBA_PINK2    = 0xFFFFB6C1;
constexpr std::uint32_t RGBA_ROSE     = 0xFFFF007F;
constexpr std::uint32_t RGBA_BROWN2   = 0xFFA52A2A;
constexpr std::uint32_t RGBA_CHOCO    = 0xFFD2691E;
constexpr std::uint32_t RGBA_SAND     = 0xFFF4A460;
constexpr std::uint32_t RGBA_WHEAT    = 0xFFF5DEB3;
constexpr std::uint32_t RGBA_TAN      = 0xFFD2B48C;

// Teal, Turquoise & Special (79–88)
constexpr std::uint32_t RGBA_TEAL2 = 0xFF008080;
constexpr std::uint32_t RGBA_TURQ  = 0xFF40E0D0;
constexpr std::uint32_t RGBA_MINT  = 0xFF3BB2FF;
constexpr std::uint32_t RGBA_AQUA  = 0xFF00FFFF;
constexpr std::uint32_t RGBA_MINT2 = 0xFF98FF98;
constexpr std::uint32_t RGBA_SEA   = 0xFF2E8B57;
constexpr std::uint32_t RGBA_OCEAN = 0xFF0077BE;
constexpr std::uint32_t RGBA_BLUE3 = 0xFF0066CC;
constexpr std::uint32_t RGBA_BLUE4 = 0xFF003366;
constexpr std::uint32_t RGBA_NAVY2 = 0xFF001F3F;

// Neons & Pastels (89–100)
constexpr std::uint32_t RGBA_NEON     = 0xFF39FF14;
constexpr std::uint32_t RGBA_PINK3    = 0xFFFF6EC7;
constexpr std::uint32_t RGBA_BERLIN   = 0xFFE32636;
constexpr std::uint32_t RGBA_PEACH    = 0xFFFFCBA4;
constexpr std::uint32_t RGBA_IVORY    = 0xFFFFFFF0;
constexpr std::uint32_t RGBA_BEIGE    = 0xFFF5F5DC;
constexpr std::uint32_t RGBA_LAVEN    = 0xFF967BB6;
constexpr std::uint32_t RGBA_MIDNIGHT = 0xFF191970;
constexpr std::uint32_t RGBA_CHARCOAL = 0xFF36454F;
constexpr std::uint32_t RGBA_SMOKE    = 0xFF737373;
constexpr std::uint32_t RGBA_OGREN    = 0xFF7CFC00;
constexpr std::uint32_t RGBA_ORANGE2  = 0xFFFF8C00;

} // namespace Color