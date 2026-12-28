/*
 * bsnes-jg - Super Nintendo emulator
 *
 * Copyright (C) 2004-2020 byuu
 * Copyright (C) 2020-2026 Rupert Carmichael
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

//what a cartridge is, from the database or from its header
struct Game {
  struct Memory;

  bool memory(Game::Memory&, const Game::Memory&);

  //fill in a game known by its sha256; false if it is not
  static bool superFamicom(const std::string&, Game&);
  static bool knownInput(const std::string&, Game&);
  static bool bsMemory(const std::string&, Game&);
  static bool sufamiTurbo(const std::string&, Game&);

  struct Memory {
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
    unsigned frequency;
  };

  std::string title;
  std::string region;
  std::string revision;
  std::string board;
  std::vector<uint8_t> prgrom;
  std::vector<uint8_t> datarom;
  std::vector<uint8_t> exprom;
  std::vector<Game::Memory> memoryList;
  std::vector<Game::Oscillator> oscillatorList;

  //how the game is known to be played; zero where nothing is known
  struct Input {
    unsigned device[2] = {0, 0};  //ID::Device in each controller port
    unsigned players = 0;         //through a multitap
    int x = 0;                    //pixels to add to a light gun's aim
    int y = 0;
  } input;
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
  std::vector<Slot> slots;  //on the board itself; see Processor::mcu for the rest
  std::vector<RTC> rtc;
  bool dip = false;

  //the board of this name, whether printed on it or given by the heuristics
  static bool find(const std::string&, Board&);
};

}

//describes a game the database does not list, from the header in its ROM
namespace Heuristics {

struct BSMemory {
  BSMemory(std::vector<uint8_t>&);
  explicit operator bool() const;
  void game(::SuperFamicom::Game&) const;

private:
  std::vector<uint8_t>& data;
};

struct SufamiTurbo {
  SufamiTurbo(std::vector<uint8_t>&);
  explicit operator bool() const;
  void game(::SuperFamicom::Game&) const;

private:
  std::vector<uint8_t>& data;
};

struct SuperFamicom {
  SuperFamicom(std::vector<uint8_t>&);
  explicit operator bool() const;

  void game(::SuperFamicom::Game&) const;
  std::string region() const;
  std::string revision() const;
  std::string board() const;
  std::string title() const;
  std::string serial() const;
  unsigned romSize() const;
  unsigned programRomSize() const;
  unsigned dataRomSize() const;
  unsigned expansionRomSize() const;
  unsigned firmwareRomSize() const;
  unsigned ramSize() const;
  unsigned expansionRamSize() const;
  bool nonVolatile() const;

private:
  unsigned size() const;
  unsigned scoreHeader(unsigned);
  std::string firmwareARM() const;
  std::string firmwareEXNEC() const;
  std::string firmwareGB() const;
  std::string firmwareHITACHI() const;
  std::string firmwareNEC() const;

  std::vector<uint8_t>& data;
  unsigned headerAddress = 0;
};
}
