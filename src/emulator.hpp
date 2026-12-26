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

#include <cstdint>
#include <string>
#include <vector>

#include "memory.hpp"

namespace SuperFamicom {

//incremented only when serialization format changes
static const std::string SerializerVersion = "115";

struct Game {
  struct Memory;
  struct Oscillator;

  void load(std::string);
  bool memory(Game::Memory&, const Game::Memory&);

  struct Memory {
    Memory() = default;
    Memory(std::string);
    explicit operator bool() const;
    std::string name() const;

    std::string type;
    unsigned size = 0;
    std::string content;
    std::string manufacturer;
    std::string architecture;
    std::string identifier;
    bool nonVolatile = true;
  };

  struct Oscillator {
    Oscillator() = default;
    Oscillator(std::string);
    explicit operator bool() const;

    unsigned frequency;
  };

  std::string document;
  std::string sha256;
  std::string label;
  std::string name;
  std::string title;
  std::string region;
  std::string revision;
  std::string board;
  std::vector<uint8_t> prgrom;
  std::vector<uint8_t> datarom;
  std::vector<uint8_t> exprom;
  std::vector<Game::Memory> memoryList;
  std::vector<Game::Oscillator> oscillatorList;
};

//what is on a cartridge's circuit board, and where each part is on the bus
struct Board {
  struct Map {
    std::vector<Bus::Range> banks;
    std::vector<Bus::Range> addresses;
    unsigned size = 0;
    unsigned base = 0;
    unsigned mask = 0;
  };

  //matched against the game's memory by whichever of its fields are set
  struct Memory : Game::Memory {
    std::vector<Map> maps;
  };

  struct Slot {
    std::string type;
    std::vector<Map> maps;
    std::vector<Map> rom;  //Sufami Turbo
    std::vector<Map> ram;
  };

  struct Processor {
    std::string architecture;
    std::string identifier;
    std::vector<Map> maps;
    std::vector<Memory> memory;

    struct {
      std::vector<Map> maps;
      std::vector<Memory> memory;
      std::vector<Slot> slots;
    } mcu;
  };

  struct RTC {
    std::string manufacturer;
    std::vector<Map> maps;
    std::vector<Memory> memory;
  };

  std::vector<Memory> memory;
  std::vector<Processor> processors;
  std::vector<Slot> slots;  //every slot, including those behind a processor
  std::vector<RTC> rtc;
  bool dip = false;
};

}
