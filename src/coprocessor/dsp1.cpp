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

#include "serializer.hpp"

#include "dsp1emu.hpp"

#include "dsp1.hpp"

namespace SuperFamicom {

DSP1 dsp1;
static Dsp1 dsp1emu;

void DSP1::serialize(serializer& s) {
  dsp1emu.serialize(s);
}

void DSP1::power() {
  dsp1emu.reset();
}

uint8_t DSP1::read(unsigned addr, uint8_t data) {
  if (data) {}
  if(addr & 1) {
    return dsp1emu.getSr();
  } else {
    return dsp1emu.getDr();
  }
}

void DSP1::write(unsigned addr, uint8_t data) {
  if(addr & 1) {
  } else {
    return dsp1emu.setDr(data);
  }
}

}
