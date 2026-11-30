/*
 * Copyright (c) 2025 The reone project contributors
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

#include <string>

#include <glm/glm.hpp>

namespace reone {

namespace graphics {

/**
 * DLAA (DLSS super resolution at the display size) through the optional NVIDIA Streamline runtime.
 *
 * The bridge exists only in a build configured with REONE_STREAMLINE_SDK; without it every query
 * answers "unavailable" and nothing else happens. The runtime DLLs (sl.interposer.dll and the
 * plugins) are loaded from the engine's own folder, never shipped, and any failure turns DLAA off
 * for the session with one log line.
 *
 * Frame order, render thread only: beginFrame (jitter for the camera), the pipeline draws with the
 * jittered projection, then bindInputs + a draw fills the shared inputs, evaluate runs Streamline
 * on a D3D12 device on the same adapter, resolve copies the result back, endFrame.
 */
class Dlaa {
public:
    static Dlaa &instance();

    /** Whether the bridge can run here; the first call starts it. Needs the GL context. */
    bool available();

    /** Why available() is false, for the user; empty while it is true. */
    const std::string &unavailableReason() const { return _reason; }

    /**
     * Starts a frame of the world scene \p scene at \p size and returns the sub-pixel jitter
     * in pixels to apply to the projection. The matrices are the camera's, without jitter.
     * Resets the temporal history on a new scene, a new size and a camera cut.
     */
    bool beginFrame(const void *scene, const glm::ivec2 &size, const glm::mat4 &view, const glm::mat4 &projection, float zNear, float zFar, glm::vec2 &jitterPixels);

    /** Whether beginFrame ran for this frame at \p size and nothing has failed since. */
    bool frameActive(const glm::ivec2 &size) const { return _frame && _size == size && !_failed; }

    /** Binds the shared colour, depth and motion vector inputs as the three draw targets. */
    void bindInputs();

    /** Runs the upscaler over the inputs; false on failure, which also switches DLAA off. */
    bool evaluate();

    /** Copies the result into the first colour attachment of the bound draw framebuffer. */
    void resolve();

    void endFrame() { _frame = false; }

private:
    Dlaa() = default;

    struct Impl;
    Impl *_impl {nullptr};

    bool _started {false};
    bool _failed {false};
    bool _frame {false};
    std::string _reason;
    glm::ivec2 _size {0};

    void fail(const std::string &message);
    bool start();
    bool ensureSize(const glm::ivec2 &size);
};

} // namespace graphics

} // namespace reone
