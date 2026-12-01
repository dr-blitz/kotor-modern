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

#include <gtest/gtest.h>

#include "reone/gui/layout.h"

using namespace reone::gui;

namespace {

// 16:9 at 1920 wide against a 4:3 design of 640x480: fit leaves a 480 px bar
// at the centre, fill crops 180 px top and bottom, stretch distorts.
constexpr int kW = 1920;
constexpr int kH = 1080;
constexpr int kDesignW = 640;
constexpr int kDesignH = 480;

GuiLayout fit(GuiAnchor anchor) {
    return computeGuiLayout(GuiAspectPolicy::Fit, anchor, kW, kH, kDesignW, kDesignH, 1.0f);
}

} // namespace

TEST(GuiLayout, fit_keeps_the_design_aspect_and_centres) {
    const GuiLayout layout = fit(GuiAnchor::Center);
    EXPECT_FLOAT_EQ(2.25f, layout.scaleX);
    EXPECT_FLOAT_EQ(2.25f, layout.scaleY);
    EXPECT_EQ(1440, layout.width);
    EXPECT_EQ(1080, layout.height);
    EXPECT_EQ(240, layout.left);
    EXPECT_EQ(0, layout.top);
    EXPECT_EQ(960, layout.centerX());
}

TEST(GuiLayout, fill_covers_and_crops_evenly) {
    const GuiLayout layout = computeGuiLayout(GuiAspectPolicy::Fill, GuiAnchor::Center, kW, kH, kDesignW, kDesignH, 1.0f);
    EXPECT_FLOAT_EQ(3.0f, layout.scaleX);
    EXPECT_FLOAT_EQ(3.0f, layout.scaleY);
    EXPECT_EQ(1920, layout.width);
    EXPECT_EQ(1440, layout.height);
    EXPECT_EQ(0, layout.left);
    EXPECT_EQ(-180, layout.top);
}

TEST(GuiLayout, stretch_takes_the_screen_shape) {
    const GuiLayout layout = computeGuiLayout(GuiAspectPolicy::Stretch, GuiAnchor::Center, kW, kH, kDesignW, kDesignH, 1.0f);
    EXPECT_FLOAT_EQ(3.0f, layout.scaleX);
    EXPECT_FLOAT_EQ(2.25f, layout.scaleY);
    EXPECT_EQ(1920, layout.width);
    EXPECT_EQ(1080, layout.height);
    EXPECT_EQ(0, layout.left);
    EXPECT_EQ(0, layout.top);
}

TEST(GuiLayout, anchors_place_the_box_against_their_edges) {
    EXPECT_EQ(0, fit(GuiAnchor::Left).left);
    EXPECT_EQ(480, fit(GuiAnchor::Right).left);
    EXPECT_EQ(0, fit(GuiAnchor::Top).top);
    EXPECT_EQ(0, fit(GuiAnchor::Bottom).top); // the box is as high as the screen
    EXPECT_EQ(240, fit(GuiAnchor::Top).left);
    EXPECT_EQ(0, fit(GuiAnchor::TopLeft).left);
    EXPECT_EQ(0, fit(GuiAnchor::TopLeft).top);
    EXPECT_EQ(480, fit(GuiAnchor::BottomRight).left);
    EXPECT_EQ(240, fit(GuiAnchor::Bottom).left);
}

TEST(GuiLayout, hud_edges_include_the_safe_box_origin) {
    const GuiLayout layout = fit(GuiAnchor::Center);
    const HudEdges edges = hudEdges(layout, false, kW, kH);
    const HudEdges screen = hudEdges(layout, true, kW, kH);

    EXPECT_EQ(240, edges.left);
    EXPECT_EQ(0, edges.top);
    EXPECT_EQ(1680, edges.right);
    EXPECT_EQ(1080, edges.bottom);
    EXPECT_EQ(0, screen.left);
    EXPECT_EQ(0, screen.top);
    EXPECT_EQ(kW, screen.right);
    EXPECT_EQ(kH, screen.bottom);
}

TEST(GuiLayout, a_shorter_screen_anchors_top_and_bottom) {
    // 640x480 design in a 640x1000 screen: fit leaves a bar above and below.
    const GuiLayout top = computeGuiLayout(GuiAspectPolicy::Fit, GuiAnchor::Top, 640, 1000, kDesignW, kDesignH, 1.0f);
    const GuiLayout bottom = computeGuiLayout(GuiAspectPolicy::Fit, GuiAnchor::Bottom, 640, 1000, kDesignW, kDesignH, 1.0f);
    const GuiLayout middle = computeGuiLayout(GuiAspectPolicy::Fit, GuiAnchor::Center, 640, 1000, kDesignW, kDesignH, 1.0f);
    EXPECT_EQ(0, top.top);
    EXPECT_EQ(520, bottom.top);
    EXPECT_EQ(260, middle.top);
}

TEST(GuiLayout, gui_scale_grows_the_box_around_its_anchor) {
    const GuiLayout layout = computeGuiLayout(GuiAspectPolicy::Fit, GuiAnchor::Center, kW, kH, kDesignW, kDesignH, 0.5f);
    EXPECT_FLOAT_EQ(1.125f, layout.scaleX);
    EXPECT_EQ(720, layout.width);
    EXPECT_EQ(540, layout.height);
    EXPECT_EQ(600, layout.left);
    EXPECT_EQ(270, layout.top);
}

TEST(GuiLayout, odd_spare_pixels_round_towards_the_lower_edge) {
    const GuiLayout layout = computeGuiLayout(GuiAspectPolicy::Fit, GuiAnchor::Center, 1001, 1000, 1000, 1000, 1.0f);
    EXPECT_EQ(0, layout.left); // (1001 - 1000) / 2
    EXPECT_EQ(0, layout.top);
}

TEST(GuiLayout, degenerate_inputs_give_an_empty_box) {
    const GuiLayout layout = computeGuiLayout(GuiAspectPolicy::Fit, GuiAnchor::Center, 0, 1080, kDesignW, kDesignH, 1.0f);
    EXPECT_EQ(0, layout.width);
    EXPECT_EQ(0, layout.height);
    EXPECT_FALSE(computeGuiLayout(GuiAspectPolicy::Fit, GuiAnchor::Center, kW, kH, 0, 0, 1.0f).width);
    EXPECT_FALSE(computeGuiLayout(GuiAspectPolicy::Fit, GuiAnchor::Center, kW, kH, kDesignW, kDesignH, 0.0f).width);
}

TEST(GuiLayout, aspect_parses_and_names_round_trip) {
    EXPECT_EQ(GuiAspectPolicy::Fit, *parseGuiAspect("fit"));
    EXPECT_EQ(GuiAspectPolicy::Stretch, *parseGuiAspect("1"));
    EXPECT_EQ(GuiAspectPolicy::Fill, *parseGuiAspect("fill"));
    EXPECT_FALSE(parseGuiAspect("cover"));
    for (auto policy : {GuiAspectPolicy::Fit, GuiAspectPolicy::Stretch, GuiAspectPolicy::Fill}) {
        EXPECT_EQ(policy, *parseGuiAspect(guiAspectName(policy)));
    }
}

TEST(GuiLayout, anchor_parses_and_names_round_trip) {
    EXPECT_EQ(GuiAnchor::Center, *parseGuiAnchor("centre"));
    EXPECT_EQ(GuiAnchor::BottomLeft, *parseGuiAnchor("bottomleft"));
    EXPECT_FALSE(parseGuiAnchor("middle"));
    // The settings file saves the number, so the number must parse back.
    EXPECT_EQ(GuiAnchor::Center, *parseGuiAnchor("0"));
    EXPECT_EQ(GuiAnchor::BottomRight, *parseGuiAnchor("8"));
    EXPECT_FALSE(parseGuiAnchor("9"));
    for (auto anchor : {GuiAnchor::Center, GuiAnchor::Left, GuiAnchor::Right, GuiAnchor::Top, GuiAnchor::Bottom,
                        GuiAnchor::TopLeft, GuiAnchor::TopRight, GuiAnchor::BottomLeft, GuiAnchor::BottomRight}) {
        EXPECT_EQ(anchor, *parseGuiAnchor(guiAnchorName(anchor)));
    }
}
