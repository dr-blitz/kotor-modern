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

#include <array>
#include <future>
#include <string>

#include "reone/graphics/options.h"
#include "reone/resource/modpatcher.h"

namespace reone {

namespace game {

class Game;

/**
 * The kotor-modern panel: the display, graphics and performance options of the
 * running engine in one window, with a badge that stays up while it is closed.
 *
 * The panel only edits GraphicsOptions, which the engine reads as it goes, so a
 * change applies on the next frame; the ones that need the render pipeline or
 * the texture packs rebuilt say so and wait for a restart. Saving writes the
 * same configuration file the game's own options write.
 */
class ModernPanel {
public:
    ModernPanel() = default;
    ~ModernPanel();

    /** Frames the performance tab averages over. */
    static constexpr int kMaxFrames = 240;

    /** Draws the badge, and the panel when it is open; F1 toggles it. */
    void draw(Game &game, float dt);

    bool isOpen() const { return _open; }
    void setOpen(bool open) { _open = open; }
    void toggle() { _open = !_open; }

    /**
     * Opens the panel on a tab, by position in the tab bar from the left. The
     * `modern open` console command uses it so a capture can show the tab it is
     * about without a click.
     */
    void openTab(int tab) {
        _tab = tab;
        _open = true;
    }

    /**
     * Applies a window mode now, as the Display tab does: the option and the
     * window change together. The `modern mode` console command takes the
     * same path, so a script and the panel do the same thing.
     */
    static void applyWindowMode(Game &game, graphics::WindowMode mode);
    /** Applies a size now, as the Display tab does. */
    static void applyResolution(Game &game, int width, int height);
    /** Writes the options to the configuration, as the Save button does. */
    void save(Game &game);

private:
    bool _open {false};
    /** Whether the panel was open on the last frame, to focus it as it opens. */
    bool _wasOpen {false};
    /** The tab to select on the next frame, or -1. */
    int _tab {-1};

    /** Frame times in milliseconds, newest at _nextFrame - 1, wrapping. */
    std::array<float, kMaxFrames> _frameTimes {};
    int _nextFrame {0};
    int _frameCount {0};
    float _fps {0.0f};
    float _savedSeconds {0.0f};

    void drawDisplayTab(Game &game);
    void drawGraphicsTab(Game &game);
    void drawOutfitterTab(Game &game);
    void drawModsTab(Game &game);
    void drawConsoleTab(Game &game);
    void drawCheatsTab(Game &game);
    void drawCameraTab(Game &game);
    void drawPerformanceTab();
    /** Draws the badge in the modern pill or the plain box. */
    void drawWatermark(bool modern);

    /** The modern style scope the panel draws in; pushed and popped around it. */
    void pushTheme();
    void popTheme();

    /** The party member the Outfitter tab shows. */
    int _outfitMember {0};
    /// What the Mods tab last did, shown under the list.
    std::string _modsMessage;
    /// Tier C isolated patcher runner inputs and last run output.
    char _patcherExe[512] {};
    char _patcherSourceDir[512] {};
    char _patcherModName[128] {};
    std::future<resource::ModPatchResult> _patcherFuture;
    bool _patcherRunning {false};
    std::string _patcherStatus;
    std::string _patcherLog;
    /// The Console tab's input line, and whether its output follows the tail.
    std::array<char, 512> _consoleInput {};
    bool _scrollConsole {true};
    /// The Cheats tab's free-text fields.
    char _cheatItem[64] {};
    char _cheatWarp[64] {};
    char _cheatScript[64] {};
    int _cheatXp {1000};

    void recordFrame(float dt);
    float averageFrameTimeMs() const;
    float onePercentLowMs() const;
};

} // namespace game

} // namespace reone
