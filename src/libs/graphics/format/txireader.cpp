/*
 * Copyright (c) 2020-2023 The reone project contributors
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

#include "reone/graphics/format/txireader.h"

#include "reone/system/logutil.h"
#include "reone/system/stream/input.h"
#include "reone/system/textreader.h"

namespace reone {

namespace graphics {

void TxiReader::load(IInputStream &in) {
    auto reader = TextReader(in);
    while (auto line = reader.readLine()) {
        if (!line) {
            break;
        }
        auto trimmed = boost::trim_copy(*line);
        if (trimmed.empty()) {
            continue;
        }
        std::vector<std::string> tokens;
        boost::split(tokens, trimmed, boost::is_space(), boost::token_compress_on);
        processLine(tokens);
    }
}

static Texture::ProcedureType parseProcedureType(const std::string &str) {
    Texture::ProcedureType result = Texture::ProcedureType::Invalid;
    if (str == "cycle") {
        result = Texture::ProcedureType::Cycle;
    } else if (str == "arturo") {
        result = Texture::ProcedureType::Arturo;
    } else if (str == "water") {
        result = Texture::ProcedureType::Water;
    } else {
        warn("TXI: invalid procedure type: " + str);
    }
    return result;
}

static bool beginCoordBlock(int count, int &targetCount, std::vector<glm::vec3> &coords) {
    constexpr int kMaxCoordCount = 65536;
    if (count <= 0) {
        return false;
    }
    if (count > kMaxCoordCount) {
        warn("TXI: excessive coord count: " + std::to_string(count));
        return false;
    }
    coords.reserve(static_cast<size_t>(count));
    targetCount = count;
    return true;
}

static bool parseCoordLine(const std::vector<std::string> &tokens,
                           std::vector<glm::vec3> &coords,
                           int expectedCount) {
    if (tokens.size() < 3) {
        warn("TXI: malformed coordinate line");
        return false;
    }
    try {
        coords.emplace_back(
            std::stod(tokens[0]),
            std::stod(tokens[1]),
            std::stod(tokens[2]));
    } catch (const std::exception &e) {
        warn(std::string("TXI: invalid coordinate value: ") + e.what());
        return false;
    }
    return coords.size() < static_cast<size_t>(expectedCount);
}

void TxiReader::processLine(const std::vector<std::string> &tokens) {
    switch (_state) {
    case State::None: {
        if (tokens.empty()) {
            return;
        }
        auto key = boost::to_lower_copy(tokens[0]);
        using KeyHandler = void (*)(TxiReader &, const std::string &);
        static const std::unordered_map<std::string, KeyHandler> kHandlers {
            {"blending", [](TxiReader &self, const std::string &val) { self._features.blending = self.parseBlending(val); }},
            {"wateralpha", [](TxiReader &self, const std::string &val) { self._features.waterAlpha = std::stof(val); }},
            {"cube", [](TxiReader &self, const std::string &val) { self._features.cube = std::stoi(val) != 0; }},
            {"envmaptexture", [](TxiReader &self, const std::string &val) { self._features.envmapTexture = val; }},
            {"bumpyshinytexture", [](TxiReader &self, const std::string &val) { self._features.bumpyShinyTexture = val; }},
            {"bumpmaptexture", [](TxiReader &self, const std::string &val) { self._features.bumpmapTexture = val; }},
            {"bumpmapscaling", [](TxiReader &self, const std::string &val) { self._features.bumpMapScaling = std::stof(val); }},
            {"numchars", [](TxiReader &self, const std::string &val) { self._features.numChars = std::stoi(val); }},
            {"fontheight", [](TxiReader &self, const std::string &val) { self._features.fontHeight = std::stof(val); }},
            {"spacingr", [](TxiReader &self, const std::string &val) { self._features.spacingR = std::stof(val); }},
            {"spacingb", [](TxiReader &self, const std::string &val) { self._features.spacingB = std::stof(val); }},
            {"upperleftcoords", [](TxiReader &self, const std::string &val) {
                if (beginCoordBlock(std::stoi(val), self._upperLeftCoordCount, self._features.upperLeftCoords)) {
                    self._state = State::UpperLeftCoords;
                }
            }},
            {"lowerrightcoords", [](TxiReader &self, const std::string &val) {
                if (beginCoordBlock(std::stoi(val), self._lowerRightCoordCount, self._features.lowerRightCoords)) {
                    self._state = State::LowerRightCoords;
                }
            }},
            {"proceduretype", [](TxiReader &self, const std::string &val) { self._features.procedureType = parseProcedureType(val); }},
            {"numx", [](TxiReader &self, const std::string &val) { self._features.numX = std::stoi(val); }},
            {"numy", [](TxiReader &self, const std::string &val) { self._features.numY = std::stoi(val); }},
            {"fps", [](TxiReader &self, const std::string &val) { self._features.fps = std::stoi(val); }},
            {"decal", [](TxiReader &self, const std::string &val) { self._features.decal = std::stoi(val) != 0; }},
        };
        auto it = kHandlers.find(key);
        if (it == kHandlers.end()) {
            return;
        }
        if (tokens.size() < 2) {
            warn("TXI: missing value for '" + key + "'");
            return;
        }
        try {
            it->second(*this, tokens[1]);
        } catch (const std::exception &e) {
            warn("TXI: invalid value '" + tokens[1] + "' for '" + key + "': " + e.what());
        }
        break;
    }

    case State::UpperLeftCoords:
        if (!parseCoordLine(tokens, _features.upperLeftCoords, _upperLeftCoordCount)) {
            _state = State::None;
        }
        break;

    case State::LowerRightCoords:
        if (!parseCoordLine(tokens, _features.lowerRightCoords, _lowerRightCoordCount)) {
            _state = State::None;
        }
        break;
    }
}

Texture::Blending TxiReader::parseBlending(const std::string &s) const {
    auto lc = boost::to_lower_copy(s);
    if (lc == "default") {
        return Texture::Blending::Default;
    } else if (lc == "additive") {
        return Texture::Blending::Additive;
    } else if (lc == "punchthrough") {
        return Texture::Blending::PunchThrough;
    } else {
        warn("TXI: unsupported blending: " + lc);
        return Texture::Blending::None;
    }
}

} // namespace graphics

} // namespace reone
