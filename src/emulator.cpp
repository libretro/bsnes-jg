/*
 * bsnes-jg - Super Nintendo emulator
 *
 * Copyright (C) 2004-2020 byuu
 * Copyright (C) 2020-2022 Rupert Carmichael
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, specifically version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include <algorithm>
#include <string>
#include <vector>

#include "emulator.hpp"

namespace SuperFamicom {

bool Game::memory(Game::Memory& mem, const Game::Memory& node) {
  for (Game::Memory& m : memoryList) {
    if((!node.type.empty() && node.type != m.type)
        || (node.size && node.size != m.size)
        || (!node.content.empty() && node.content != m.content)
        || (!node.manufacturer.empty() && node.manufacturer != m.manufacturer)
        || (!node.architecture.empty() && node.architecture != m.architecture)
        || (!node.identifier.empty() && node.identifier != m.identifier))
      continue;
    mem = m;
    return true;
  }
  return false;
}

Game::Memory::operator bool() const {
  return (bool)!type.empty();
}

std::string Game::Memory::name() const {
  std::string ret;
  if(!architecture.empty()) {
    ret = architecture + "." + content + "." + type;
  }
  else {
    ret = content + "." + type;
  }

  std::transform(ret.begin(), ret.end(), ret.begin(), ::tolower);
  return ret;
}

}
