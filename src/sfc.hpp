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

#pragma once

#include "serializer.hpp"

namespace SuperFamicom {

//a chip the CPU runs: run() does one unit of work and returns. clock is how
//far the chip is ahead of the CPU
struct Thread {
  void attach(void (*run)(), unsigned);
  void destroy();
  void serialize(serializer&);

  void (*run)() = nullptr;
  uint32_t frequency = 0;
  int64_t clock = 0;
};

}
