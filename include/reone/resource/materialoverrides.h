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

#include <filesystem>
#include <string_view>

namespace reone {

namespace graphics {

class MaterialOverrides;

} // namespace graphics

namespace resource {

/**
 * Parses \p jsonText and merges valid entries from its `"materials"` object
 * into \p overrides. Malformed JSON or invalid fields are logged and ignored.
 */
bool mergeMaterialOverridesFromJson(graphics::MaterialOverrides &overrides, std::string_view jsonText);

/**
 * Reads \p path and merges its `"materials"` entries into \p overrides.
 * Returns false quietly if the file does not exist; logs a warning and returns
 * false on I/O or JSON parse errors.
 */
bool mergeMaterialOverridesFromFile(graphics::MaterialOverrides &overrides, const std::filesystem::path &path);

} // namespace resource

} // namespace reone
