// pandaX: shared look (graphite dark theme, one blue accent) and icon helper.
// New file (not part of upstream QtScrcpy). Colours match the approved mockup.
#ifndef PXSTYLE_H
#define PXSTYLE_H

#include <QColor>
#include <QIcon>
#include <QString>

namespace px {

// Palette
constexpr const char *kBg = "#0F1114";        // window ground
constexpr const char *kRail = "#14171B";      // rail, top bar, drawer, footer
constexpr const char *kSurface = "#1A1E23";   // inputs, chips, cards
constexpr const char *kSurface2 = "#22272E";  // buttons
constexpr const char *kLine = "#262B32";      // borders
constexpr const char *kText = "#E6E8EB";
constexpr const char *kMuted = "#A1A8B3";
constexpr const char *kAccent = "#3B6FE0";    // filled buttons (white text passes 4.5:1)
constexpr const char *kAccentLine = "#6E9BFF"; // selection frame, links
constexpr const char *kOk = "#3FB971";
constexpr const char *kWarn = "#E0A33A";
constexpr const char *kDanger = "#F08A80";

// FontAwesome 4 glyphs used by pandaX.
namespace fa {
constexpr ushort Grid = 0xf009, Tags = 0xf02c, Download = 0xf019, Bolt = 0xf0e7, Cog = 0xf013, Search = 0xf002,
                 Plus = 0xf067, Times = 0xf00d, Back = 0xf0d9, Home = 0xf10c, Recents = 0xf096, Power = 0xf011,
                 VolDown = 0xf027, VolUp = 0xf028, Unlink = 0xf127, Refresh = 0xf021, Send = 0xf1d8,
                 Drag = 0xf142;
}

// An icon drawn from the FontAwesome font bundled with QtScrcpy.
QIcon icon(ushort glyph, int px, const QColor &color);
QString iconFamily();

// Style sheet for the grid window and everything inside it.
QString windowStyleSheet();

} // namespace px

#endif // PXSTYLE_H
