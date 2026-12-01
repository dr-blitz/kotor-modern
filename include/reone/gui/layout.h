/*
 * Copyright (c) 2026 The reone project contributors
 * Copyright (c) 2026 dr-blitz
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

namespace reone {

namespace gui {

/**
 * How the authored 4:3 interface meets a screen of another shape.
 *
 * The authored layout keeps its own aspect unless Stretch says otherwise; the
 * interface's box is what the anchors place.
 */
enum class GuiAspectPolicy {
    /** The whole layout fits the screen, as large as it can without cropping. The default. */
    Fit = 0,
    /** The layout takes the screen's shape, its axes scaling independently. */
    Stretch = 1,
    /** The layout covers the screen, as small as it can without leaving a bar. */
    Fill = 2,
};

/** Where the interface's box sits in a screen larger than it. */
enum class GuiAnchor {
    Center = 0,
    Left,
    Right,
    Top,
    Bottom,
    TopLeft,
    TopRight,
    BottomLeft,
    BottomRight,
};

/// Where the interface's box sits, in whole screen pixels.
struct GuiLayout {
    float scaleX {1.0f};
    float scaleY {1.0f};
    int left {0};
    int top {0};
    int width {0};
    int height {0};

    /// The screen position of the box's centre, which the anchor may move off the screen's.
    int centerX() const { return left + width / 2; }
    int centerY() const { return top + height / 2; }

    bool operator==(const GuiLayout &other) const {
        return scaleX == other.scaleX && scaleY == other.scaleY &&
               left == other.left && top == other.top &&
               width == other.width && height == other.height;
    }
};

struct HudEdges {
    int left;
    int top;
    int right;
    int bottom;
};

inline HudEdges hudEdges(const GuiLayout &layout, bool atScreenEdges, int screenWidth, int screenHeight) {
    if (atScreenEdges) {
        return {0, 0, screenWidth, screenHeight};
    }
    return {layout.left, layout.top, layout.left + layout.width, layout.top + layout.height};
}

inline bool isLeftAnchored(GuiAnchor anchor) {
    return anchor == GuiAnchor::Left || anchor == GuiAnchor::TopLeft || anchor == GuiAnchor::BottomLeft;
}

inline bool isRightAnchored(GuiAnchor anchor) {
    return anchor == GuiAnchor::Right || anchor == GuiAnchor::TopRight || anchor == GuiAnchor::BottomRight;
}

inline bool isTopAnchored(GuiAnchor anchor) {
    return anchor == GuiAnchor::Top || anchor == GuiAnchor::TopLeft || anchor == GuiAnchor::TopRight;
}

inline bool isBottomAnchored(GuiAnchor anchor) {
    return anchor == GuiAnchor::Bottom || anchor == GuiAnchor::BottomLeft || anchor == GuiAnchor::BottomRight;
}

/**
 * The interface's box on a screen.
 *
 * The design size is the authored 4:3 layout; guiScale grows or shrinks the box
 * on top of the policy. A box smaller than the screen is placed by the anchor:
 * against the named edges, or centred along an axis the anchor does not name.
 * A box larger than the screen keeps that placement too, so Fill crops evenly
 * unless an anchor says otherwise.
 */
inline GuiLayout computeGuiLayout(
    GuiAspectPolicy policy,
    GuiAnchor anchor,
    int screenWidth,
    int screenHeight,
    int designWidth,
    int designHeight,
    float guiScale) {

    GuiLayout layout;
    if (screenWidth <= 0 || screenHeight <= 0 || designWidth <= 0 || designHeight <= 0 || !(guiScale > 0.0f)) {
        return layout;
    }
    const float designW = static_cast<float>(designWidth);
    const float designH = static_cast<float>(designHeight);
    const float screenW = static_cast<float>(screenWidth);
    const float screenH = static_cast<float>(screenHeight);

    switch (policy) {
    case GuiAspectPolicy::Stretch:
        layout.scaleX = screenW / designW * guiScale;
        layout.scaleY = screenH / designH * guiScale;
        break;
    case GuiAspectPolicy::Fill: {
        const float scale = std::max(screenW / designW, screenH / designH) * guiScale;
        layout.scaleX = scale;
        layout.scaleY = scale;
        break;
    }
    case GuiAspectPolicy::Fit:
    default: {
        const float scale = std::min(screenW / designW, screenH / designH) * guiScale;
        layout.scaleX = scale;
        layout.scaleY = scale;
        break;
    }
    }

    layout.width = static_cast<int>(std::lround(designW * layout.scaleX));
    layout.height = static_cast<int>(std::lround(designH * layout.scaleY));

    const int spareX = screenWidth - layout.width;
    const int spareY = screenHeight - layout.height;
    layout.left = isLeftAnchored(anchor) ? 0 : (isRightAnchored(anchor) ? spareX : spareX / 2);
    layout.top = isTopAnchored(anchor) ? 0 : (isBottomAnchored(anchor) ? spareY : spareY / 2);
    return layout;
}

inline std::optional<GuiAspectPolicy> parseGuiAspect(const std::string &text) {
    if (text == "fit" || text == "0") {
        return GuiAspectPolicy::Fit;
    }
    if (text == "stretch" || text == "1") {
        return GuiAspectPolicy::Stretch;
    }
    if (text == "fill" || text == "2") {
        return GuiAspectPolicy::Fill;
    }
    return std::nullopt;
}

inline const char *guiAspectName(GuiAspectPolicy policy) {
    switch (policy) {
    case GuiAspectPolicy::Stretch:
        return "stretch";
    case GuiAspectPolicy::Fill:
        return "fill";
    case GuiAspectPolicy::Fit:
    default:
        return "fit";
    }
}

inline std::optional<GuiAnchor> parseGuiAnchor(const std::string &text) {
    if (text == "center" || text == "centre") {
        return GuiAnchor::Center;
    }
    if (text == "left") {
        return GuiAnchor::Left;
    }
    if (text == "right") {
        return GuiAnchor::Right;
    }
    if (text == "top") {
        return GuiAnchor::Top;
    }
    if (text == "bottom") {
        return GuiAnchor::Bottom;
    }
    if (text == "topleft") {
        return GuiAnchor::TopLeft;
    }
    if (text == "topright") {
        return GuiAnchor::TopRight;
    }
    if (text == "bottomleft") {
        return GuiAnchor::BottomLeft;
    }
    if (text == "bottomright") {
        return GuiAnchor::BottomRight;
    }
    // The settings file stores the enum's number, as guiaspect does.
    if (text.size() == 1 && text[0] >= '0' && text[0] <= '8') {
        return static_cast<GuiAnchor>(text[0] - '0');
    }
    return std::nullopt;
}

inline const char *guiAnchorName(GuiAnchor anchor) {
    switch (anchor) {
    case GuiAnchor::Left:
        return "left";
    case GuiAnchor::Right:
        return "right";
    case GuiAnchor::Top:
        return "top";
    case GuiAnchor::Bottom:
        return "bottom";
    case GuiAnchor::TopLeft:
        return "topleft";
    case GuiAnchor::TopRight:
        return "topright";
    case GuiAnchor::BottomLeft:
        return "bottomleft";
    case GuiAnchor::BottomRight:
        return "bottomright";
    case GuiAnchor::Center:
    default:
        return "center";
    }
}

} // namespace gui

} // namespace reone
