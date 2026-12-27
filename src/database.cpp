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

//What is known of cartridges without reading them: the circuit boards they
//were made on, the games recognised by the sha256 of their contents, and the
//controllers some of those games are played with. Then, for a game which is
//not recognised, what can be made out from its header.

#include <iterator>
#include <sstream>

#include "emulator.hpp"
#include "heuristics.hpp"
#include "logger.hpp"
#include "settings.hpp"

namespace SuperFamicom {

//The boards: what each carries, and where the CPU sees it.
//
//Each range of banks and of addresses includes both of its ends.

static Board::Map map(
  const std::vector<Bus::Range>& banks, const std::vector<Bus::Range>& addresses,
  unsigned mask = 0, unsigned base = 0, unsigned size = 0
) {
  Board::Map m;
  m.banks = banks;
  m.addresses = addresses;
  m.mask = mask;
  m.base = base;
  m.size = size;
  return m;
}

//the architecture and manufacturer are those of a coprocessor's or a clock's
//own memory, which the game lists under the same
static Board::Memory memory(
  const std::string& type, const std::string& content,
  const std::vector<Board::Map>& maps = {},
  const std::string& architecture = "", const std::string& manufacturer = ""
) {
  Board::Memory m;
  m.type = type;
  m.content = content;
  m.maps = maps;
  m.architecture = architecture;
  m.manufacturer = manufacturer;
  return m;
}

//BANDAI-PT-923, ST-LOROM
static void stLorom(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x1f}, {0x80, 0x9f}}, {{0x8000, 0xffff}}, 0x8000),
    }),
  };

  Board::Slot a;
  a.type = "SufamiTurbo";
  a.rom = {
    map({{0x20, 0x3f}, {0xa0, 0xbf}}, {{0x8000, 0xffff}}, 0x8000),
  };
  a.ram = {
    map({{0x60, 0x6f}, {0xe0, 0xef}}, {{0x0000, 0xffff}}),
  };

  Board::Slot b;
  b.type = "SufamiTurbo";
  b.rom = {
    map({{0x40, 0x5f}, {0xc0, 0xdf}}, {{0x0000, 0xffff}}, 0x8000),
  };
  b.ram = {
    map({{0x70, 0x7d}, {0xf0, 0xff}}, {{0x0000, 0xffff}}),
  };
  board.slots = {a, b};
}

//BSC-1A5B9P-01, BS-MCC-RAM
static void bsMccRam(Board& board) {
  board.memory = {
    memory("RAM", "Save", {
      map({{0x10, 0x17}}, {{0x5000, 0x5fff}}, 0xf000),
    }),
  };

  Board::Slot bsmemory;
  bsmemory.type = "BSMemory";

  Board::Processor mcc;
  mcc.identifier = "MCC";
  mcc.maps = {
    map({{0x00, 0x0f}}, {{0x5000, 0x5fff}}),
  };
  mcc.mcu.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}),
    map({{0x40, 0x7d}, {0xc0, 0xff}}, {{0x0000, 0xffff}}),
    map({{0x20, 0x3f}, {0xa0, 0xbf}}, {{0x6000, 0x7fff}}),
  };
  mcc.mcu.memory = {
    memory("ROM", "Program"),
    memory("RAM", "Download"),
  };
  mcc.mcu.slots = {bsmemory};
  board.processors.push_back(mcc);
}

//BSC-1A5M-02, BSC-1A7M-(01,10), BS-LOROM-RAM
static void bsLoromRam(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x1f}}, {{0x8000, 0xffff}}, 0xe08000),
      map({{0x20, 0x3f}}, {{0x8000, 0xffff}}, 0xe08000, 0x100000),
      map({{0x80, 0x9f}}, {{0x8000, 0xffff}}, 0xe08000, 0x200000),
      map({{0xa0, 0xbf}}, {{0x8000, 0xffff}}, 0xe08000, 0x100000),
    }),
    memory("RAM", "Save", {
      map({{0x70, 0x7d}, {0xf0, 0xff}}, {{0x0000, 0x7fff}}, 0x8000),
    }),
  };

  Board::Slot bsmemory;
  bsmemory.type = "BSMemory";
  bsmemory.maps = {
    map({{0xc0, 0xef}}, {{0x0000, 0xffff}}),
  };
  board.slots = {bsmemory};
}

//BSC-1J3M-01, BSC-1J5M-01, BS-HIROM-RAM
static void bsHiromRam(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x1f}, {0x80, 0x9f}}, {{0x8000, 0xffff}}),
      map({{0x40, 0x5f}, {0xc0, 0xdf}}, {{0x0000, 0xffff}}),
    }),
    memory("RAM", "Save", {
      map({{0x20, 0x3f}, {0xa0, 0xbf}}, {{0x6000, 0x7fff}}, 0xe000),
    }),
  };

  Board::Slot bsmemory;
  bsmemory.type = "BSMemory";
  bsmemory.maps = {
    map({{0x20, 0x3f}, {0xa0, 0xbf}}, {{0x8000, 0xffff}}),
    map({{0x60, 0x7d}, {0xe0, 0xff}}, {{0x0000, 0xffff}}),
  };
  board.slots = {bsmemory};
}

//BSC-1L3B-01, BSC-1L5B-01, BS-SA1-RAM
static void bsSa1Ram(Board& board) {
  Board::Slot bsmemory;
  bsmemory.type = "BSMemory";

  Board::Processor sa1;
  sa1.architecture = "W65C816S";
  sa1.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x2200, 0x23ff}}),
  };
  sa1.mcu.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}, 0x408000),
    map({{0xc0, 0xff}}, {{0x0000, 0xffff}}),
  };
  sa1.mcu.memory = {
    memory("ROM", "Program"),
  };
  sa1.mcu.slots = {bsmemory};
  sa1.memory = {
    memory("RAM", "Save", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x6000, 0x7fff}}, 0, 0, 0x2000),
      map({{0x40, 0x4f}}, {{0x0000, 0xffff}}),
    }),
    memory("RAM", "Internal", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x3000, 0x37ff}}, 0, 0, 0x800),
    }),
  };
  board.processors.push_back(sa1);
}

//SGB-R-10, SHVC-SGB2-01, GB-LOROM
static void gbLorom(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x7d}, {0x80, 0xff}}, {{0x8000, 0xffff}}, 0x8000),
      map({{0x40, 0x7d}, {0xc0, 0xff}}, {{0x0000, 0x7fff}}, 0x8000),
    }),
  };

  Board::Processor icd;
  icd.identifier = "ICD";
  icd.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x6000, 0x67ff}, {0x7000, 0x7fff}}),
  };
  icd.memory = {
    memory("ROM", "Boot", {}, "SM83"),
  };
  board.processors.push_back(icd);
}

//SHVC-1A0N-(01,02,10,20,30), SHVC-2A0N-(01,10,11,20), SHVC-BA0N-(01,10)
//SHVC-YA0N-01, SHVC-2P3B-01, SHVC-4PV5B-01
static void shvc1a0n(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x7d}, {0x80, 0xff}}, {{0x8000, 0xffff}}, 0x8000),
      map({{0x40, 0x7d}, {0xc0, 0xff}}, {{0x0000, 0x7fff}}, 0x8000),
    }),
  };
}

//SHVC-1A1B-(04,05,06), SHVC-1A3B-(11,12,13), SHVC-1A5B-(02,04)
static void shvc1a1b(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x1f}, {0x80, 0x9f}}, {{0x8000, 0xffff}}, 0x8000),
    }),
    memory("RAM", "Save", {
      map({{0x70, 0x7d}, {0xf0, 0xff}}, {{0x0000, 0xffff}}),
    }),
  };
}

//SHVC-1A1M-(01,10,11,20), SHVC-1A3B-20, SHVC-1A3M-(10,20,21,30)
//SHVC-1A5M-(01,11,20), SHVC-2A1M-01, SHVC-2A3M-(01,11,20), SHVC-2A5M-01
//SHVC-BA1M-01, SHVC-BA3M-(01,10), LOROM-RAM
static void loromRam(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x7d}, {0x80, 0xff}}, {{0x8000, 0xffff}}, 0x8000),
    }),
    memory("RAM", "Save", {
      map({{0x70, 0x7d}, {0xf0, 0xff}}, {{0x0000, 0x7fff}}, 0x8000),
    }),
  };
}

//SHVC-1B0N-(02,03,10), NEC-LOROM
static void necLorom(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x1f}, {0x80, 0x9f}}, {{0x8000, 0xffff}}, 0x8000),
    }),
  };

  Board::Processor necdsp;
  necdsp.architecture = "uPD7725";
  necdsp.maps = {
    map({{0x30, 0x3f}, {0xb0, 0xbf}}, {{0x8000, 0xffff}}, 0x3fff),
  };
  necdsp.memory = {
    memory("ROM", "Program", {}, "uPD7725"),
    memory("ROM", "Data", {}, "uPD7725"),
    memory("RAM", "Data", {}, "uPD7725"),
  };
  board.processors.push_back(necdsp);
}

//SHVC-1B5B-02, NEC-LOROM-RAM#A
static void necLoromRamA(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x1f}, {0x80, 0x9f}}, {{0x8000, 0xffff}}, 0x8000),
    }),
    memory("RAM", "Save", {
      map({{0x70, 0x7d}, {0xf0, 0xff}}, {{0x0000, 0xffff}}),
    }),
  };

  Board::Processor necdsp;
  necdsp.architecture = "uPD7725";
  necdsp.maps = {
    map({{0x20, 0x3f}, {0xa0, 0xbf}}, {{0x8000, 0xffff}}, 0x3fff),
  };
  necdsp.memory = {
    memory("ROM", "Program", {}, "uPD7725"),
    memory("ROM", "Data", {}, "uPD7725"),
    memory("RAM", "Data", {}, "uPD7725"),
  };
  board.processors.push_back(necdsp);
}

//SHVC-1C0N, SHVC-1C0N5S-01
static void shvc1c0n(Board& board) {
  Board::Processor superfx;
  superfx.architecture = "GSU";
  superfx.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x3000, 0x34ff}}),
  };
  superfx.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x1f}, {0x80, 0x9f}}, {{0x8000, 0xffff}}, 0x8000),
    }),
    memory("RAM", "Save", {
      map({{0x60, 0x7d}, {0xe0, 0xff}}, {{0x0000, 0xffff}}),
    }),
  };
  board.processors.push_back(superfx);
}

//SHVC-1CA0N5S-01, SHVC-1CA0N6S-01, SHVC-1CA6B-01, GSU-RAM
static void gsuRam(Board& board) {
  Board::Processor superfx;
  superfx.architecture = "GSU";
  superfx.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x3000, 0x34ff}}),
  };
  superfx.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}, 0x8000),
      map({{0x40, 0x5f}, {0xc0, 0xdf}}, {{0x0000, 0xffff}}),
    }),
    memory("RAM", "Save", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x6000, 0x7fff}}, 0, 0, 0x2000),
      map({{0x70, 0x71}, {0xf0, 0xf1}}, {{0x0000, 0xffff}}),
    }),
  };
  board.processors.push_back(superfx);
}

//SHVC-1CB0N7S-01, SHVC-1CB5B-(01,20), SHVC-1CB7B-01
static void shvc1cb0n7s01(Board& board) {
  Board::Processor superfx;
  superfx.architecture = "GSU";
  superfx.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x3000, 0x34ff}}),
  };
  superfx.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x3f}}, {{0x8000, 0xffff}}, 0x8000),
      map({{0x40, 0x5f}}, {{0x0000, 0xffff}}),
    }),
    memory("RAM", "Save", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x6000, 0x7fff}}, 0, 0, 0x2000),
      map({{0x70, 0x71}}, {{0x0000, 0xffff}}),
    }),
  };
  board.processors.push_back(superfx);
}

//SHVC-1DC0N-01, SHVC-2DC0N-01, HITACHI-LOROM
static void hitachiLorom(Board& board) {
  Board::Processor hitachidsp;
  hitachidsp.architecture = "HG51BS169";
  hitachidsp.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x6c00, 0x6fff}, {0x7c00, 0x7fff}}),
  };
  hitachidsp.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}, 0x8000),
    }),
    memory("RAM", "Save", {
      map({{0x70, 0x77}}, {{0x0000, 0x7fff}}),
    }),
    memory("ROM", "Data", {}, "HG51BS169"),
    memory("RAM", "Data", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x6000, 0x6bff}, {0x7000, 0x7bff}}, 0xf000),
    }, "HG51BS169"),
  };
  board.processors.push_back(hitachidsp);
}

//SHVC-1DS0B-20, EXNEC-LOROM
static void exnecLorom(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x7d}, {0x80, 0xff}}, {{0x8000, 0xffff}}, 0x8000),
    }),
  };

  Board::Processor necdsp;
  necdsp.architecture = "uPD96050";
  necdsp.maps = {
    map({{0x60, 0x67}, {0xe0, 0xe7}}, {{0x0000, 0x3fff}}),
  };
  necdsp.memory = {
    memory("ROM", "Program", {}, "uPD96050"),
    memory("ROM", "Data", {}, "uPD96050"),
    memory("RAM", "Data", {
      map({{0x68, 0x6f}, {0xe8, 0xef}}, {{0x0000, 0x7fff}}, 0x8000),
    }, "uPD96050"),
  };
  board.processors.push_back(necdsp);
}

//SHVC-1J0N-(01,10,20), SHVC-2J0N-(01,10,11,20), SHVC-BJ0N-(01,20)
//SHVC-YJ0N-01, HIROM
static void hirom(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}),
      map({{0x40, 0x7d}, {0xc0, 0xff}}, {{0x0000, 0xffff}}),
    }),
  };
}

//SHVC-1J1M-(11,20), SHVC-1J3B-01, SHVC-1J3M-(01,11,20), SHVC-1J5M-(01,11,20)
//SHVC-BJ1M-(10,20), SHVC-BJ3M-(10,20), HIROM-RAM
static void hiromRam(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}),
      map({{0x40, 0x7d}, {0xc0, 0xff}}, {{0x0000, 0xffff}}),
    }),
    memory("RAM", "Save", {
      map({{0x20, 0x3f}, {0xa0, 0xbf}}, {{0x6000, 0x7fff}}, 0xe000),
    }),
  };
}

//SHVC-1K0N-01, NEC-HIROM
static void necHirom(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}),
      map({{0x40, 0x7d}, {0xc0, 0xff}}, {{0x0000, 0xffff}}),
    }),
  };

  Board::Processor necdsp;
  necdsp.architecture = "uPD7725";
  necdsp.maps = {
    map({{0x00, 0x1f}, {0x80, 0x9f}}, {{0x6000, 0x7fff}}, 0xfff),
  };
  necdsp.memory = {
    memory("ROM", "Program", {}, "uPD7725"),
    memory("ROM", "Data", {}, "uPD7725"),
    memory("RAM", "Data", {}, "uPD7725"),
  };
  board.processors.push_back(necdsp);
}

//SHVC-1K1B-01, SHVC-1K1X-10, NEC-HIROM-RAM
static void necHiromRam(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}),
      map({{0x40, 0x7d}, {0xc0, 0xff}}, {{0x0000, 0xffff}}),
    }),
    memory("RAM", "Save", {
      map({{0x20, 0x3f}, {0xa0, 0xbf}}, {{0x6000, 0x7fff}}, 0xe000),
    }),
  };

  Board::Processor necdsp;
  necdsp.architecture = "uPD7725";
  necdsp.maps = {
    map({{0x00, 0x1f}, {0x80, 0x9f}}, {{0x6000, 0x7fff}}, 0xfff),
  };
  necdsp.memory = {
    memory("ROM", "Program", {}, "uPD7725"),
    memory("ROM", "Data", {}, "uPD7725"),
    memory("RAM", "Data", {}, "uPD7725"),
  };
  board.processors.push_back(necdsp);
}

//SHVC-1L0N3S-01, SHVC-1L3B-(02,11), SHVC-1L5B-(11,20), SA1-RAM
static void sa1Ram(Board& board) {
  Board::Processor sa1;
  sa1.architecture = "W65C816S";
  sa1.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x2200, 0x23ff}}),
  };
  sa1.mcu.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}, 0x408000),
    map({{0xc0, 0xff}}, {{0x0000, 0xffff}}),
  };
  sa1.mcu.memory = {
    memory("ROM", "Program"),
  };
  sa1.memory = {
    memory("RAM", "Save", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x6000, 0x7fff}}, 0, 0, 0x2000),
      map({{0x40, 0x4f}}, {{0x0000, 0xffff}}),
    }),
    memory("RAM", "Internal", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x3000, 0x37ff}}, 0, 0, 0x800),
    }),
  };
  board.processors.push_back(sa1);
}

//SHVC-1N0N-(01,10), SDD1
static void sdd1(Board& board) {
  Board::Processor sdd1;
  sdd1.identifier = "SDD1";
  sdd1.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x4800, 0x480f}}),
  };
  sdd1.mcu.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}),
    map({{0xc0, 0xff}}, {{0x0000, 0xffff}}),
  };
  sdd1.mcu.memory = {
    memory("ROM", "Program"),
  };
  board.processors.push_back(sdd1);
}

//SHVC-2A0N-01#A
static void shvc2a0n01A(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x2f}, {0x80, 0xaf}}, {{0x8000, 0xffff}}, 0x8000),
      map({{0x40, 0x6f}, {0xc0, 0xef}}, {{0x0000, 0xffff}}, 0x8000),
    }),
  };
}

//SHVC-2A3B-01, SHVC-2A3M-01#A
static void shvc2a3b01(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}, 0x8000),
    }),
    memory("RAM", "Save", {
      map({{0x70, 0x7d}, {0xf0, 0xff}}, {{0x0000, 0x7fff}}, 0x8000),
    }),
  };
}

//SHVC-2B3B-01, NEC-LOROM-RAM
static void necLoromRam(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}, 0x8000),
    }),
    memory("RAM", "Save", {
      map({{0x70, 0x7d}, {0xf0, 0xff}}, {{0x0000, 0x7fff}}, 0x8000),
    }),
  };

  Board::Processor necdsp;
  necdsp.architecture = "uPD7725";
  necdsp.maps = {
    map({{0x60, 0x6f}, {0xe0, 0xef}}, {{0x0000, 0x7fff}}, 0x3fff),
  };
  necdsp.memory = {
    memory("ROM", "Program", {}, "uPD7725"),
    memory("ROM", "Data", {}, "uPD7725"),
    memory("RAM", "Data", {}, "uPD7725"),
  };
  board.processors.push_back(necdsp);
}

//SHVC-2E3M-01, OBC1-LOROM-RAM
static void obc1LoromRam(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}, 0x8000),
    }),
  };

  Board::Processor obc1;
  obc1.identifier = "OBC1";
  obc1.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x6000, 0x7fff}}, 0xe000),
    map({{0x70, 0x71}, {0xf0, 0xf1}}, {{0x6000, 0x7fff}, {0xe000, 0xffff}}, 0xe000),
  };
  obc1.memory = {
    memory("RAM", "Save"),
  };
  board.processors.push_back(obc1);
}

//SHVC-2J3M-(01,11,20), SHVC-2J5M-01
static void shvc2j3m(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}),
      map({{0x40, 0x7d}, {0xc0, 0xff}}, {{0x0000, 0xffff}}),
    }),
    memory("RAM", "Save", {
      map({{0x10, 0x1f}, {0x30, 0x3f}, {0x90, 0x9f}, {0xb0, 0xbf}}, {{0x6000, 0x7fff}}, 0xe000),
    }),
  };
}

//SHVC-3J0N-01
static void shvc3j0n01(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x2f}, {0x80, 0xaf}}, {{0x8000, 0xffff}}),
      map({{0x40, 0x6f}, {0xc0, 0xef}}, {{0x0000, 0xffff}}),
    }),
  };
}

//SHVC-LDH3C-01, SPC7110-RAM-EPSONRTC
static void spc7110RamEpsonrtc(Board& board) {
  Board::Processor spc7110;
  spc7110.identifier = "SPC7110";
  spc7110.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x4800, 0x483f}}),
    map({{0x50, 0x50}, {0x58, 0x58}}, {{0x0000, 0xffff}}),
  };
  spc7110.mcu.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}, 0x800000),
    map({{0xc0, 0xff}}, {{0x0000, 0xffff}}, 0xc00000),
  };
  spc7110.mcu.memory = {
    memory("ROM", "Program"),
    memory("ROM", "Data"),
  };
  spc7110.memory = {
    memory("RAM", "Save", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x6000, 0x7fff}}, 0xe000),
    }),
  };
  board.processors.push_back(spc7110);

  Board::RTC rtc;
  rtc.manufacturer = "Epson";
  rtc.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x4840, 0x4842}}),
  };
  rtc.memory = {
    memory("RTC", "Time", {}, "", "Epson"),
  };
  board.rtc = {rtc};
}

//SHVC-LJ3M-01
static void shvcLj3m01(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x3f}}, {{0x8000, 0xffff}}, 0, 0x400000),
      map({{0x40, 0x7d}}, {{0x0000, 0xffff}}, 0, 0x400000),
      map({{0x80, 0xbf}}, {{0x8000, 0xffff}}, 0xc00000),
      map({{0xc0, 0xff}}, {{0x0000, 0xffff}}, 0xc00000),
    }),
    memory("RAM", "Save", {
      map({{0x80, 0xbf}}, {{0x6000, 0x7fff}}, 0xe000),
    }),
  };
}

//SHVC-LN3B-01
static void shvcLn3b01(Board& board) {
  board.memory = {
    memory("RAM", "Save", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x6000, 0x7fff}}, 0xe000),
      map({{0x70, 0x73}}, {{0x0000, 0xffff}}),
    }),
  };

  Board::Processor sdd1;
  sdd1.identifier = "SDD1";
  sdd1.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x4800, 0x480f}}),
  };
  sdd1.mcu.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}),
    map({{0xc0, 0xff}}, {{0x0000, 0xffff}}),
  };
  sdd1.mcu.memory = {
    memory("ROM", "Program"),
  };
  board.processors.push_back(sdd1);
}

//ARM-LOROM-RAM
static void armLoromRam(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x7d}, {0x80, 0xff}}, {{0x8000, 0xffff}}, 0x8000),
      map({{0x40, 0x6f}, {0xc0, 0xef}}, {{0x0000, 0x7fff}}, 0x8000),
    }),
    memory("RAM", "Save", {
      map({{0x70, 0x7d}, {0xf0, 0xff}}, {{0x0000, 0xffff}}),
    }),
  };

  Board::Processor armdsp;
  armdsp.architecture = "ARM6";
  armdsp.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x3800, 0x38ff}}),
  };
  armdsp.memory = {
    memory("ROM", "Program", {}, "ARM6"),
    memory("ROM", "Data", {}, "ARM6"),
    memory("RAM", "Data", {}, "ARM6"),
  };
  board.processors.push_back(armdsp);
}

//EVENT-CC92
static void eventCc92(Board& board) {
  board.memory = {
    memory("RAM", "Save", {
      map({{0x70, 0x7d}, {0xf0, 0xff}}, {{0x0000, 0x7fff}}, 0x8000),
    }),
  };

  Board::Processor event;
  event.architecture = "uPD78214";
  event.identifier = "Campus Challenge '92";
  event.maps = {
    map({{0xc0, 0xc0}, {0xe0, 0xe0}}, {{0x0000, 0x0000}}),
  };
  event.mcu.maps = {
    map({{0x00, 0x1f}, {0x80, 0x9f}}, {{0x8000, 0xffff}}),
  };
  event.mcu.memory = {
    memory("ROM", "Program"),
    memory("ROM", "Level-1"),
    memory("ROM", "Level-2"),
    memory("ROM", "Level-3"),
  };
  board.processors.push_back(event);

  Board::Processor necdsp;
  necdsp.architecture = "uPD7725";
  necdsp.maps = {
    map({{0x20, 0x3f}, {0xa0, 0xbf}}, {{0x8000, 0xffff}}, 0x3fff),
  };
  necdsp.memory = {
    memory("ROM", "Program", {}, "uPD7725"),
    memory("ROM", "Data", {}, "uPD7725"),
    memory("RAM", "Data", {}, "uPD7725"),
  };
  board.processors.push_back(necdsp);

  board.dip = true;
}

//EVENT-PF94
static void eventPf94(Board& board) {
  board.memory = {
    memory("RAM", "Save", {
      map({{0x30, 0x3f}, {0xb0, 0xbf}}, {{0x6000, 0x7fff}}, 0xe000),
    }),
  };

  Board::Processor event;
  event.architecture = "uPD78214";
  event.identifier = "PowerFest '94";
  event.maps = {
    map({{0x10, 0x10}, {0x20, 0x20}}, {{0x6000, 0x6000}}),
  };
  event.mcu.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}),
    map({{0xc0, 0xff}}, {{0x0000, 0xffff}}),
  };
  event.mcu.memory = {
    memory("ROM", "Program"),
    memory("ROM", "Level-1"),
    memory("ROM", "Level-2"),
    memory("ROM", "Level-3"),
  };
  board.processors.push_back(event);

  Board::Processor necdsp;
  necdsp.architecture = "uPD7725";
  necdsp.maps = {
    map({{0x00, 0x0f}, {0x80, 0x8f}}, {{0x6000, 0x7fff}}, 0xfff),
  };
  necdsp.memory = {
    memory("ROM", "Program", {}, "uPD7725"),
    memory("ROM", "Data", {}, "uPD7725"),
    memory("RAM", "Data", {}, "uPD7725"),
  };
  board.processors.push_back(necdsp);

  board.dip = true;
}

//EXHIROM
static void exhirom(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x3f}}, {{0x8000, 0xffff}}, 0, 0x400000),
      map({{0x40, 0x7d}}, {{0x0000, 0xffff}}, 0, 0x400000),
      map({{0x80, 0xbf}}, {{0x8000, 0xffff}}, 0xc00000),
      map({{0xc0, 0xff}}, {{0x0000, 0xffff}}, 0xc00000),
    }),
  };
}

//EXHIROM-RAM
static void exhiromRam(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x3f}}, {{0x8000, 0xffff}}, 0, 0x400000),
      map({{0x40, 0x7d}}, {{0x0000, 0xffff}}, 0, 0x400000),
      map({{0x80, 0xbf}}, {{0x8000, 0xffff}}, 0xc00000),
      map({{0xc0, 0xff}}, {{0x0000, 0xffff}}, 0xc00000),
    }),
    memory("RAM", "Save", {
      map({{0x20, 0x3f}, {0xa0, 0xbf}}, {{0x6000, 0x7fff}}, 0xe000),
    }),
  };
}

//EXHIROM-RAM-SHARPRTC
static void exhiromRamSharprtc(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x3f}}, {{0x8000, 0xffff}}, 0, 0x400000),
      map({{0x40, 0x7d}}, {{0x0000, 0xffff}}, 0, 0x400000),
      map({{0x80, 0xbf}}, {{0x8000, 0xffff}}, 0xc00000),
      map({{0xc0, 0xff}}, {{0x0000, 0xffff}}, 0xc00000),
    }),
    memory("RAM", "Save", {
      map({{0x20, 0x3f}, {0xa0, 0xbf}}, {{0x6000, 0x7fff}}, 0xe000),
    }),
  };

  Board::RTC rtc;
  rtc.manufacturer = "Sharp";
  rtc.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x2800, 0x2801}}),
  };
  rtc.memory = {
    memory("RTC", "Time", {}, "", "Sharp"),
  };
  board.rtc = {rtc};
}

//EXLOROM
static void exlorom(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x7d}}, {{0x8000, 0xffff}}, 0x808000, 0x400000),
      map({{0x80, 0xff}}, {{0x8000, 0xffff}}, 0x808000),
    }),
  };
}

//EXLOROM-RAM
static void exloromRam(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x7d}}, {{0x8000, 0xffff}}, 0x808000, 0x400000),
      map({{0x80, 0xff}}, {{0x8000, 0xffff}}, 0x808000),
    }),
    memory("RAM", "Save", {
      map({{0x70, 0x7d}, {0xf0, 0xff}}, {{0x0000, 0x7fff}}, 0x8000),
    }),
  };
}

//EXSPC7110-RAM-EPSONRTC
static void exspc7110RamEpsonrtc(Board& board) {
  board.memory = {
    memory("ROM", "Expansion", {
      map({{0x40, 0x4f}}, {{0x0000, 0xffff}}),
    }),
  };

  Board::Processor spc7110;
  spc7110.identifier = "SPC7110";
  spc7110.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x4800, 0x483f}}),
    map({{0x50, 0x50}, {0x58, 0x58}}, {{0x0000, 0xffff}}),
  };
  spc7110.mcu.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}, 0x800000),
    map({{0xc0, 0xff}}, {{0x0000, 0xffff}}, 0xc00000),
  };
  spc7110.mcu.memory = {
    memory("ROM", "Program"),
    memory("ROM", "Data"),
  };
  spc7110.memory = {
    memory("RAM", "Save", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x6000, 0x7fff}}, 0xe000),
    }),
  };
  board.processors.push_back(spc7110);

  Board::RTC rtc;
  rtc.manufacturer = "Epson";
  rtc.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x4840, 0x4842}}),
  };
  rtc.memory = {
    memory("RTC", "Time", {}, "", "Epson"),
  };
  board.rtc = {rtc};
}

//HITACHI-LOROM-RAM
static void hitachiLoromRam(Board& board) {
  Board::Processor hitachidsp;
  hitachidsp.architecture = "HG51BS169";
  hitachidsp.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x6c00, 0x6fff}, {0x7c00, 0x7fff}}),
  };
  hitachidsp.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x7d}, {0x80, 0xff}}, {{0x8000, 0xffff}}, 0x8000),
    }),
    memory("RAM", "Save", {
      map({{0x70, 0x7d}, {0xf0, 0xff}}, {{0x0000, 0x7fff}}, 0x8000),
    }),
    memory("ROM", "Data", {}, "HG51BS169"),
    memory("RAM", "Data", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x6000, 0x6bff}, {0x7000, 0x7bff}}, 0xf000),
    }, "HG51BS169"),
  };
  board.processors.push_back(hitachidsp);
}

//LOROM
static void lorom(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x7d}, {0x80, 0xff}}, {{0x8000, 0xffff}}, 0x8000),
    }),
  };
}

//LOROM-RAM#A
static void loromRamA(Board& board) {
  board.memory = {
    memory("ROM", "Program", {
      map({{0x00, 0x6f}, {0x80, 0xef}}, {{0x8000, 0xffff}}, 0x8000),
    }),
    memory("RAM", "Save", {
      map({{0x70, 0x7d}, {0xf0, 0xff}}, {{0x0000, 0xffff}}, 0x8000),
    }),
  };
}

//SA1
static void sa1(Board& board) {
  Board::Processor sa1;
  sa1.architecture = "W65C816S";
  sa1.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x2200, 0x23ff}}),
  };
  sa1.mcu.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}, 0x408000),
    map({{0xc0, 0xff}}, {{0x0000, 0xffff}}),
  };
  sa1.mcu.memory = {
    memory("ROM", "Program"),
  };
  sa1.memory = {
    memory("RAM", "Internal", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x3000, 0x37ff}}, 0, 0, 0x800),
    }),
  };
  board.processors.push_back(sa1);
}

//SDD1-RAM
static void sdd1Ram(Board& board) {
  board.memory = {
    memory("RAM", "Save", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x6000, 0x7fff}}, 0xe000),
      map({{0x70, 0x73}}, {{0x0000, 0xffff}}, 0x8000),
    }),
  };

  Board::Processor sdd1;
  sdd1.identifier = "SDD1";
  sdd1.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x4800, 0x480f}}),
  };
  sdd1.mcu.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}),
    map({{0xc0, 0xff}}, {{0x0000, 0xffff}}),
  };
  sdd1.mcu.memory = {
    memory("ROM", "Program"),
  };
  board.processors.push_back(sdd1);
}

//SPC7110-RAM
static void spc7110Ram(Board& board) {
  Board::Processor spc7110;
  spc7110.identifier = "SPC7110";
  spc7110.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x4800, 0x483f}}),
    map({{0x50, 0x50}, {0x58, 0x58}}, {{0x0000, 0xffff}}),
  };
  spc7110.mcu.maps = {
    map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x8000, 0xffff}}, 0x800000),
    map({{0xc0, 0xff}}, {{0x0000, 0xffff}}, 0xc00000),
  };
  spc7110.mcu.memory = {
    memory("ROM", "Program"),
    memory("ROM", "Data"),
  };
  spc7110.memory = {
    memory("RAM", "Save", {
      map({{0x00, 0x3f}, {0x80, 0xbf}}, {{0x6000, 0x7fff}}, 0xe000),
    }),
  };
  board.processors.push_back(spc7110);
}

static const struct {
  const char* name;
  void (*build)(Board&);
} boards[] = {
  //as printed on the board
  {"BANDAI-PT-923", stLorom},
  {"BSC-1A5B9P-01", bsMccRam},
  {"BSC-1A5M-02", bsLoromRam},
  {"BSC-1A7M-01", bsLoromRam},
  {"BSC-1A7M-10", bsLoromRam},
  {"BSC-1J3M-01", bsHiromRam},
  {"BSC-1J5M-01", bsHiromRam},
  {"BSC-1L3B-01", bsSa1Ram},
  {"BSC-1L5B-01", bsSa1Ram},
  {"SGB-R-10", gbLorom},
  {"SHVC-1A0N-01", shvc1a0n},
  {"SHVC-1A0N-02", shvc1a0n},
  {"SHVC-1A0N-10", shvc1a0n},
  {"SHVC-1A0N-20", shvc1a0n},
  {"SHVC-1A0N-30", shvc1a0n},
  {"SHVC-1A1B-04", shvc1a1b},
  {"SHVC-1A1B-05", shvc1a1b},
  {"SHVC-1A1B-06", shvc1a1b},
  {"SHVC-1A1M-01", loromRam},
  {"SHVC-1A1M-10", loromRam},
  {"SHVC-1A1M-11", loromRam},
  {"SHVC-1A1M-20", loromRam},
  {"SHVC-1A3B-11", shvc1a1b},
  {"SHVC-1A3B-12", shvc1a1b},
  {"SHVC-1A3B-13", shvc1a1b},
  {"SHVC-1A3B-20", loromRam},
  {"SHVC-1A3M-10", loromRam},
  {"SHVC-1A3M-20", loromRam},
  {"SHVC-1A3M-21", loromRam},
  {"SHVC-1A3M-30", loromRam},
  {"SHVC-1A5B-02", shvc1a1b},
  {"SHVC-1A5B-04", shvc1a1b},
  {"SHVC-1A5M-01", loromRam},
  {"SHVC-1A5M-11", loromRam},
  {"SHVC-1A5M-20", loromRam},
  {"SHVC-1B0N-02", necLorom},
  {"SHVC-1B0N-03", necLorom},
  {"SHVC-1B0N-10", necLorom},
  {"SHVC-1B5B-02", necLoromRamA},
  {"SHVC-1C0N", shvc1c0n},
  {"SHVC-1C0N5S-01", shvc1c0n},
  {"SHVC-1CA0N5S-01", gsuRam},
  {"SHVC-1CA0N6S-01", gsuRam},
  {"SHVC-1CA6B-01", gsuRam},
  {"SHVC-1CB0N7S-01", shvc1cb0n7s01},
  {"SHVC-1CB5B-01", shvc1cb0n7s01},
  {"SHVC-1CB5B-20", shvc1cb0n7s01},
  {"SHVC-1CB7B-01", shvc1cb0n7s01},
  {"SHVC-1DC0N-01", hitachiLorom},
  {"SHVC-1DS0B-20", exnecLorom},
  {"SHVC-1J0N-01", hirom},
  {"SHVC-1J0N-10", hirom},
  {"SHVC-1J0N-20", hirom},
  {"SHVC-1J1M-11", hiromRam},
  {"SHVC-1J1M-20", hiromRam},
  {"SHVC-1J3B-01", hiromRam},
  {"SHVC-1J3M-01", hiromRam},
  {"SHVC-1J3M-11", hiromRam},
  {"SHVC-1J3M-20", hiromRam},
  {"SHVC-1J5M-01", hiromRam},
  {"SHVC-1J5M-11", hiromRam},
  {"SHVC-1J5M-20", hiromRam},
  {"SHVC-1K0N-01", necHirom},
  {"SHVC-1K1B-01", necHiromRam},
  {"SHVC-1K1X-10", necHiromRam},
  {"SHVC-1L0N3S-01", sa1Ram},
  {"SHVC-1L3B-02", sa1Ram},
  {"SHVC-1L3B-11", sa1Ram},
  {"SHVC-1L5B-11", sa1Ram},
  {"SHVC-1L5B-20", sa1Ram},
  {"SHVC-1N0N-01", sdd1},
  {"SHVC-1N0N-10", sdd1},
  {"SHVC-2A0N-01#A", shvc2a0n01A},
  {"SHVC-2A0N-01", shvc1a0n},
  {"SHVC-2A0N-10", shvc1a0n},
  {"SHVC-2A0N-11", shvc1a0n},
  {"SHVC-2A0N-20", shvc1a0n},
  {"SHVC-2A1M-01", loromRam},
  {"SHVC-2A3B-01", shvc2a3b01},
  {"SHVC-2A3M-01#A", shvc2a3b01},
  {"SHVC-2A3M-01", loromRam},
  {"SHVC-2A3M-11", loromRam},
  {"SHVC-2A3M-20", loromRam},
  {"SHVC-2A5M-01", loromRam},
  {"SHVC-2B3B-01", necLoromRam},
  {"SHVC-2DC0N-01", hitachiLorom},
  {"SHVC-2E3M-01", obc1LoromRam},
  {"SHVC-2J0N-01", hirom},
  {"SHVC-2J0N-10", hirom},
  {"SHVC-2J0N-11", hirom},
  {"SHVC-2J0N-20", hirom},
  {"SHVC-2J3M-01", shvc2j3m},
  {"SHVC-2J3M-11", shvc2j3m},
  {"SHVC-2J3M-20", shvc2j3m},
  {"SHVC-2J5M-01", shvc2j3m},
  {"SHVC-3J0N-01", shvc3j0n01},
  {"SHVC-BA0N-01", shvc1a0n},
  {"SHVC-BA0N-10", shvc1a0n},
  {"SHVC-BA1M-01", loromRam},
  {"SHVC-BA3M-01", loromRam},
  {"SHVC-BA3M-10", loromRam},
  {"SHVC-BJ0N-01", hirom},
  {"SHVC-BJ0N-20", hirom},
  {"SHVC-BJ1M-10", hiromRam},
  {"SHVC-BJ1M-20", hiromRam},
  {"SHVC-BJ3M-10", hiromRam},
  {"SHVC-BJ3M-20", hiromRam},
  {"SHVC-LDH3C-01", spc7110RamEpsonrtc},
  {"SHVC-LJ3M-01", shvcLj3m01},
  {"SHVC-LN3B-01", shvcLn3b01},
  {"SHVC-SGB2-01", gbLorom},
  {"SHVC-YA0N-01", shvc1a0n},
  {"SHVC-YJ0N-01", hirom},

  //prototypes
  {"SHVC-2P3B-01", shvc1a0n},
  {"SHVC-4PV5B-01", shvc1a0n},

  //as the heuristics name them
  {"ARM-LOROM-RAM", armLoromRam},
  {"BS-HIROM-RAM", bsHiromRam},
  {"BS-LOROM-RAM", bsLoromRam},
  {"BS-MCC-RAM", bsMccRam},
  {"BS-SA1-RAM", bsSa1Ram},
  {"EVENT-CC92", eventCc92},
  {"EVENT-PF94", eventPf94},
  {"EXHIROM", exhirom},
  {"EXHIROM-RAM", exhiromRam},
  {"EXHIROM-RAM-SHARPRTC", exhiromRamSharprtc},
  {"EXLOROM", exlorom},
  {"EXLOROM-RAM", exloromRam},
  {"EXNEC-LOROM", exnecLorom},
  {"EXSPC7110-RAM-EPSONRTC", exspc7110RamEpsonrtc},
  {"GB-LOROM", gbLorom},
  {"GSU-RAM", gsuRam},
  {"HIROM", hirom},
  {"HIROM-RAM", hiromRam},
  {"HITACHI-LOROM", hitachiLorom},
  {"HITACHI-LOROM-RAM", hitachiLoromRam},
  {"LOROM", lorom},
  {"LOROM-RAM", loromRam},
  {"LOROM-RAM#A", loromRamA},
  {"NEC-HIROM", necHirom},
  {"NEC-HIROM-RAM", necHiromRam},
  {"NEC-LOROM", necLorom},
  {"NEC-LOROM-RAM", necLoromRam},
  {"NEC-LOROM-RAM#A", necLoromRamA},
  {"OBC1-LOROM-RAM", obc1LoromRam},
  {"SA1", sa1},
  {"SA1-RAM", sa1Ram},
  {"SDD1", sdd1},
  {"SDD1-RAM", sdd1Ram},
  {"SPC7110-RAM", spc7110Ram},
  {"SPC7110-RAM-EPSONRTC", spc7110RamEpsonrtc},
  {"ST-LOROM", stLorom},
};

bool Board::find(const std::string& name, Board& board) {
  for (const auto& entry : boards) {
    if (name == entry.name) {
      board = Board();
      entry.build(board);
      return true;
    }
  }

  return false;
}

//The games: the board each was made on, the television standard it was sold
//for, and its memory and oscillators. A game not listed here is described
//from its header instead.

namespace {

//sizes are in bits, as on the boards
enum : uint8_t {
  End,
  Rom2Mbit,
  Rom3Mbit,
  Rom4Mbit,
  Rom7Mbit,
  Rom8Mbit,
  Rom10Mbit,
  Rom12Mbit,
  Rom15Mbit,
  Rom16Mbit,
  Rom20Mbit,
  Rom23Mbit,
  Rom24Mbit,
  Rom32Mbit,
  Rom48Mbit,
  DataRom32Mbit,
  Level1Rom4Mbit,
  Level2Rom4Mbit,
  Level3Rom4Mbit,
  Level3Rom8Mbit,
  Ram16Kbit,
  Ram64KbitVolatile,
  Ram64Kbit,
  Ram256KbitVolatile,
  Ram256Kbit,
  Ram512KbitVolatile,
  Ram512Kbit,
  DownloadRam4Mbit,
  InternalRam16KbitVolatile,
  Cx4Ram,
  Cx4Data,
  DSP1Ram,
  DSP1Program,
  DSP1Data,
  DSP1BRam,
  DSP1BProgram,
  DSP1BData,
  DSP2Ram,
  DSP2Program,
  DSP2Data,
  DSP4Ram,
  DSP4Program,
  DSP4Data,
  RTC4513Time,
  SGB1Boot,
  SGB2Boot,
  ST010Program,
  ST010Data,
  ST010Ram,
  Osc7600000,
  Osc8000000,
  Osc11000000,
  Osc20000000,
  Osc20971520,
  Osc21440000,
};

//in the order of the names above: a memory, or with no type an oscillator,
//whose size is then its frequency
const struct {
  const char* type;
  unsigned size;
  const char* content;
  const char* manufacturer;
  const char* architecture;
  const char* identifier;
  bool nonVolatile;
} parts[] = {
  {"", 0, "", "", "", "", false},  //End
  {"ROM", 0x40000, "Program", "", "", "", true},  //Rom2Mbit
  {"ROM", 0x60000, "Program", "", "", "", true},  //Rom3Mbit
  {"ROM", 0x80000, "Program", "", "", "", true},  //Rom4Mbit
  {"ROM", 0xe0000, "Program", "", "", "", true},  //Rom7Mbit
  {"ROM", 0x100000, "Program", "", "", "", true},  //Rom8Mbit
  {"ROM", 0x140000, "Program", "", "", "", true},  //Rom10Mbit
  {"ROM", 0x180000, "Program", "", "", "", true},  //Rom12Mbit
  {"ROM", 0x1e0000, "Program", "", "", "", true},  //Rom15Mbit
  {"ROM", 0x200000, "Program", "", "", "", true},  //Rom16Mbit
  {"ROM", 0x280000, "Program", "", "", "", true},  //Rom20Mbit
  {"ROM", 0x2e0000, "Program", "", "", "", true},  //Rom23Mbit
  {"ROM", 0x300000, "Program", "", "", "", true},  //Rom24Mbit
  {"ROM", 0x400000, "Program", "", "", "", true},  //Rom32Mbit
  {"ROM", 0x600000, "Program", "", "", "", true},  //Rom48Mbit
  {"ROM", 0x400000, "Data", "", "", "", true},  //DataRom32Mbit
  {"ROM", 0x80000, "Level-1", "", "", "", true},  //Level1Rom4Mbit
  {"ROM", 0x80000, "Level-2", "", "", "", true},  //Level2Rom4Mbit
  {"ROM", 0x80000, "Level-3", "", "", "", true},  //Level3Rom4Mbit
  {"ROM", 0x100000, "Level-3", "", "", "", true},  //Level3Rom8Mbit
  {"RAM", 0x800, "Save", "", "", "", true},  //Ram16Kbit
  {"RAM", 0x2000, "Save", "", "", "", false},  //Ram64KbitVolatile
  {"RAM", 0x2000, "Save", "", "", "", true},  //Ram64Kbit
  {"RAM", 0x8000, "Save", "", "", "", false},  //Ram256KbitVolatile
  {"RAM", 0x8000, "Save", "", "", "", true},  //Ram256Kbit
  {"RAM", 0x10000, "Save", "", "", "", false},  //Ram512KbitVolatile
  {"RAM", 0x10000, "Save", "", "", "", true},  //Ram512Kbit
  {"RAM", 0x80000, "Download", "", "", "", true},  //DownloadRam4Mbit
  {"RAM", 0x800, "Internal", "", "", "", false},  //InternalRam16KbitVolatile
  {"RAM", 0xc00, "Data", "Hitachi", "HG51BS169", "Cx4", false},  //Cx4Ram
  {"ROM", 0xc00, "Data", "Hitachi", "HG51BS169", "Cx4", true},  //Cx4Data
  {"RAM", 0x200, "Data", "NEC", "uPD7725", "DSP1", false},  //DSP1Ram
  {"ROM", 0x1800, "Program", "NEC", "uPD7725", "DSP1", true},  //DSP1Program
  {"ROM", 0x800, "Data", "NEC", "uPD7725", "DSP1", true},  //DSP1Data
  {"RAM", 0x200, "Data", "NEC", "uPD7725", "DSP1B", false},  //DSP1BRam
  {"ROM", 0x1800, "Program", "NEC", "uPD7725", "DSP1B", true},  //DSP1BProgram
  {"ROM", 0x800, "Data", "NEC", "uPD7725", "DSP1B", true},  //DSP1BData
  {"RAM", 0x200, "Data", "NEC", "uPD7725", "DSP2", false},  //DSP2Ram
  {"ROM", 0x1800, "Program", "NEC", "uPD7725", "DSP2", true},  //DSP2Program
  {"ROM", 0x800, "Data", "NEC", "uPD7725", "DSP2", true},  //DSP2Data
  {"RAM", 0x200, "Data", "NEC", "uPD7725", "DSP4", false},  //DSP4Ram
  {"ROM", 0x1800, "Program", "NEC", "uPD7725", "DSP4", true},  //DSP4Program
  {"ROM", 0x800, "Data", "NEC", "uPD7725", "DSP4", true},  //DSP4Data
  {"RTC", 0x10, "Time", "Epson", "", "RTC4513", true},  //RTC4513Time
  {"ROM", 0x100, "Boot", "Nintendo", "SM83", "SGB1", true},  //SGB1Boot
  {"ROM", 0x100, "Boot", "Nintendo", "SM83", "SGB2", true},  //SGB2Boot
  {"ROM", 0xc000, "Program", "NEC", "uPD96050", "ST010", true},  //ST010Program
  {"ROM", 0x1000, "Data", "NEC", "uPD96050", "ST010", true},  //ST010Data
  {"RAM", 0x1000, "Data", "NEC", "uPD96050", "ST010", true},  //ST010Ram
  {"", 7600000, "", "", "", "", false},  //Osc7600000
  {"", 8000000, "", "", "", "", false},  //Osc8000000
  {"", 11000000, "", "", "", "", false},  //Osc11000000
  {"", 20000000, "", "", "", "", false},  //Osc20000000
  {"", 20971520, "", "", "", "", false},  //Osc20971520
  {"", 21440000, "", "", "", "", false},  //Osc21440000
};

struct Entry {
  const char* sha256;
  const char* board;
  const char* region;
  uint8_t parts[9];
};

const Entry superFamicomGames[] = {
  //Prototypes (JPN)

  //From TV Animation - Slam Dunk - Shuueisha Limited (JPN, 1.0)
  {"182cd72c2ef57119b56bef1f7c18660498422a912f1bb652771d465cd183b04e",
   "SHVC-4PV5B-01", "NTSC", {Rom12Mbit}},
  //Kunio-kun no Dodgeball da yo - Zen'in Shuugou! - Tournament Special (JPN, 1.0)
  {"bcba4ca39f0279f7a52657bccbffa84564eaea455e2565597b93942ec245fdb1",
   "SHVC-2P3B-01", "NTSC", {Rom4Mbit}},
  //Super FX voxel demo (USA, 1.0)
  {"4362afe51da8a01a67a1c2d6c2545d9e7cbaf8c42fd8f319dd8b61fe328512e1",
   "GSU-RAM", "NTSC", {Rom3Mbit, Ram512Kbit, Osc21440000}},

  //Super Comboy (KOR)

  //Dragon Ball Z - Chomutujeon (SNSN-AZ4K-KOR, SNS-AZ4K-0)
  {"b820ef79c16b3f43139cc9622c685020db3e87364c3a0f3946242bff93b787c8",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Hanguk Pro Yagu (SNSN-3D-KOR, SKOR-3D-0)
  {"9170aacd61bd2f936818db901451e44c18f3e88fd8d534553c2650ccad082466",
   "SHVC-2B3B-01", "NTSC", {Rom12Mbit, Ram64Kbit, DSP1Program, DSP1Data, DSP1Ram, Osc7600000}},
  //Taekwondo (SNSN-II-KOR, SKOR-II-0)
  {"1bb9ba72dfec638ed4cc7c721e31fde2f3e08d160b266a62b6e3997f711cf7cd",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},

  //Super Famicom (HKG)

  //Super Mario World 2 - Yoshi's Island (SNSN-YI-HKG, SNS-YI-1)
  {"bd763c1a56365c244be92e6cffefd318780a2a19eda7d5baf1c6d5bd6c1b3e06",
   "SHVC-1CB5B-20", "NTSC", {Rom16Mbit, Ram256Kbit, Osc21440000}},

  //Super Famicom (Competition Carts)

  //Super Nintendo Campus Challenge 1992 (Japan) (En) (NTSC, 1.0)
  {"67c1a4917f4cd0fd704b83330a7e91763736c2d2a10a7e12318fdac54cd9c6c6",
   "EVENT-CC92", "NTSC", {Rom2Mbit, Level1Rom4Mbit, Level2Rom4Mbit, Level3Rom4Mbit, Ram64KbitVolatile, DSP1Program, DSP1Data, DSP1Ram, Osc8000000}},
  //Campus Challenge '92 (2nd Screen) (NTSC, 1.0)
  {"6c83ee132db777b306caeb2da6f2cd971735fb06805af55979d99028b33bf659",
   "EVENT-CC92", "NTSC", {Rom2Mbit, Level1Rom4Mbit, Level2Rom4Mbit, Level3Rom4Mbit, Ram64KbitVolatile, DSP1Program, DSP1Data, DSP1Ram, Osc8000000}},
  //Campus Challenge '92 (2nd Screen) (Hack) (NTSC, 1.0)
  {"efa28b9ca1c63d953dacb1f77a50e55c137ed025f2e066282fb3be6412b65489",
   "EVENT-CC92", "NTSC", {Rom2Mbit, Level1Rom4Mbit, Level2Rom4Mbit, Level3Rom4Mbit, Ram64KbitVolatile, DSP1Program, DSP1Data, DSP1Ram, Osc8000000}},
  //Campus Challenge '92 (repro) (NTSC, 1.0)
  {"8727da57fefe7fe91655a1c693892a1272a3cda6f1f57b529e06a6617de6ce39",
   "EVENT-CC92", "NTSC", {Rom2Mbit, Level1Rom4Mbit, Level2Rom4Mbit, Level3Rom4Mbit, Ram64KbitVolatile, DSP1Program, DSP1Data, DSP1Ram, Osc8000000}},
  //PowerFest 94 (USA) (NTSC, 1.0)
  {"5443a97e9c40e25821a8fb8c91b63c7bd8c3060d9ff888ee6c573b87b53935f4",
   "EVENT-PF94", "NTSC", {Rom2Mbit, Level1Rom4Mbit, Level2Rom4Mbit, Level3Rom8Mbit, Ram64KbitVolatile, DSP1Program, DSP1Data, DSP1Ram, Osc8000000}},
  //PowerFest 94 (1mpts) (NTSC, 1.0)
  {"7fa4550886acb4d56b86a848ee1fb92e1cd12b87f1e7c0c510227959c041666f",
   "EVENT-PF94", "NTSC", {Rom2Mbit, Level1Rom4Mbit, Level2Rom4Mbit, Level3Rom8Mbit, Ram64KbitVolatile, DSP1Program, DSP1Data, DSP1Ram, Osc8000000}},

  //Super Famicom (JPN)

  //Amazing Spider-Man, The - Lethal Foes (SHVC-ASPJ-JPN, SHVC-ASPJ-0)
  {"5c4e283efc338958b8dd45ebd6daf133a9eb280420a98e2e1df358ae0242c366",
   "SHVC-2J0N-11", "NTSC", {Rom12Mbit}},
  //Angelique - Premium Box (SHVC-AAZJ-JPN, SHVC-AAZJ-0)
  {"6f6bacdd73aef29ff6a015c25db4a5cd8ba31142b2cc3fe56261d23bbf8329ea",
   "SHVC-1J5M-01", "NTSC", {Rom16Mbit, Ram256Kbit}},
  //Angelique - Voice Fantasy (SHVC-AQLJ-JPN, SHVC-AQLJ-0)
  {"1f7619ea0d02f16e2b2dcbb36013bb3405eb791885f23884b583eb63768614c4",
   "SHVC-1J5M-01", "NTSC", {Rom24Mbit, Ram256Kbit}},
  //Bahamut Lagoon (SHVC-AXBJ-JPN, SHVC-AXBJ-0)
  {"a98eb5f0521746e6ce6d208591e86d366b6e0479d96474bfff43856fe8cfec12",
   "SHVC-1J3M-20", "NTSC", {Rom24Mbit, Ram64Kbit}},
  //Ball Bullet Gun (SHVC-AAGJ-JPN, SHVC-AAGJ-0)
  {"47779500c43a0c2e75d7684078489a17baea31170a123063b8ece6ce77359413",
   "SHVC-1A3M-30", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Battletoads in Battlemaniacs (SHVC-8T, SHVC-8T-0)
  {"a05f76cbceffc7b015491a1c4d4913758484d392471bca20af1dce6fd62d878b",
   "SHVC-YA0N-01", "NTSC", {Rom8Mbit}},
  //Bio Metal (SHVC-BV, SHVC-BV-0)
  {"af12d61733f120ef25cac2c095e0152345143025eb9d8ef820c7f857207d46ac",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Bomberman B-Daman (SHVC-AH9J-JPN, SHVC-AH9J-0)
  {"ecd772c4a21101d079a795e47abbe00052bef69cc1c854a328f0077016c53311",
   "SHVC-1J3M-20", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //BS-X - Sore wa Namae o Nusumareta Machi no Monogatari (SHVC-ZBSJ-JPN, SHVC-ZBSJ-1)
  {"3ce321496edc5d77038de2034eb3fb354d7724afd0bc7fd0319f3eb5d57b984d",
   "BSC-1A5B9P-01", "NTSC", {Rom8Mbit, Ram256Kbit, DownloadRam4Mbit}},
  //Captain Commando (SHVC-QM, SHVC-QM-0)
  {"6e7dcbb4df32903d6ff5da1e308342c0a72f5af3f11479cf49391dc3a17d5d7b",
   "SHVC-1J0N-20", "NTSC", {Rom16Mbit}},
  //Chrono Trigger (SHVC-ACTJ-JPN, SHVC-ACTJ-0)
  {"0938ff33f5bab359e383bb5499f4fcc2a488fe49747026db355c2d3d5c7c2fdb",
   "SHVC-BJ3M-20", "NTSC", {Rom32Mbit, Ram64Kbit}},
  //Chrono Trigger - Taikenban Sample ROM (SHVC-AC9J-JPN, SHVC-AC9J-0)
  {"0a8e5b78caf79f4710de3ccc41e2d1975cff3a6cb4146be9ed1c8767be1b0c5d",
   "SHVC-1J3M-11", "NTSC", {Rom32Mbit, Ram64KbitVolatile}},
  //Conveni Wars - Barcode Battler Senki - Super Senshi Shutsugeki seyo! (SHVC-B5, SHVC-B5-0)
  {"c195641a1b472590cb3d0be0c48d682b9fee94d7b700dd7bd3297bb995b49307",
   "SHVC-1J3B-01", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //Deae Tonosama Appare Ichiban (SHVC-ADTJ-JPN, SHVC-ADTJ-0)
  {"7fccf61a698b250f01b548fd20a7c133ef1c6dbb8172d3ee6c24657b60820a00",
   "SHVC-2A0N-20", "NTSC", {Rom12Mbit}},
  //Demon's Blazon - Makaimura Monshou Hen (SHVC-3Z, SHVC-3Z-0)
  {"248217975279bbf9db8e74da11a906a6dd867a3ec88441b0b031ecf900466618",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Der Langrisser (SHVC-ALGJ-JPN, SHVC-ALGJ-1)
  {"700e5d0a79a46d343216b822e28e6f3d0f33f68906f59b1c719735365c129553",
   "SHVC-1A3M-30", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Derby Stallion '96 (SHVC-ZDBJ-JPN, SHVC-ZDBJ-0)
  {"38a855229eab468c3ede7573db73082c66b157adfc7af787ccac50559b747f5f",
   "BSC-1A5M-02", "NTSC", {Rom24Mbit, Ram256Kbit}},
  //DoReMi Fantasy - Milon no Dokidoki Daibouken (SHVC-AM4J-JPN, SHVC-AM4J-0)
  {"b7209ec3a5a0d28724f5867343195aef7cb85aeb453aa84a6cbe201b61b0d083",
   "SHVC-1J0N-20", "NTSC", {Rom16Mbit}},
  //Emit Vol. 1 - Toki no Maigo (SHVC-AEMJ-JPN, SHVC-AEMJ-0)
  {"dcb14c95f058a32f40cc329793f5d95fd6cf1755cffe02c0594d1c583a06d356",
   "SHVC-1J3M-20", "NTSC", {Rom24Mbit, Ram64Kbit}},
  //Emit Vol. 2 - Inochigake no Tabi (SHVC-AEIJ-JPN, SHVC-AEIJ-0)
  {"dc1ecf27d9ce4fdf674c9405339016f5a812f7c4687e588cc6404e2b3b92541a",
   "SHVC-1J3M-20", "NTSC", {Rom24Mbit, Ram64Kbit}},
  //Emit Vol. 3 - Watashi ni Sayonara o (SHVC-AETJ-JPN, SHVC-AETJ-0)
  {"f49417cb8759a30e12439e846f7d581afd1519c625e6a0522876666098521fcc",
   "SHVC-1J3M-20", "NTSC", {Rom24Mbit, Ram64Kbit}},
  //Far East of Eden - Tengai Makyou Zero - Shounen Jump no Shou (SHVC-AZQJ-JPN, SHVC-AZQJ-0)
  {"69d06a3f3a4f3ba769541fe94e92b42142e423e9f0924eab97865b2d826ec82d",
   "SHVC-LDH3C-01", "NTSC", {Rom8Mbit, DataRom32Mbit, Ram64Kbit, RTC4513Time}},
  //Final Fantasy IV (SHVC-F4, SHVC-F4-0)
  {"74aa3a26b66f34819fbbdcdb2475cf9161cc2590fb1ec89fb24940ef10e44332",
   "SHVC-1A3B-11", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Final Fight Tough (SHVC-AFZJ-JPN, SHVC-AFZJ-0)
  {"32125257a20c4a6495131f5df79128d189cf6dfb6d45e5314f8b0173ac6f6ebd",
   "SHVC-1J0N-20", "NTSC", {Rom24Mbit}},
  //Fire Emblem - Thracia 776 (SHVC-BFRJ-JPN, SHVC-BFRJ-0)
  {"2d0e06e970ad7a1305db754a3a92b6e07e2eab848be196c8182b48dc416f1762",
   "SHVC-1A5M-20", "NTSC", {Rom32Mbit, Ram256Kbit}},
  //Get in the Hole (SHVC-AGHJ-JPN, SHVC-AGHJ-0)
  {"db337a2e8cf6de653d092ba3489cabc658f91c63ec8a9db4e1866400aadf913f",
   "SHVC-2J3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Ghost Chaser Densei (SHVC-ET, SHVC-ET-0)
  {"b248b2122a0caf99298ebd9a4f66ad8047dbfce1e4bbac8219ba3ea9fb7488b5",
   "SHVC-1J0N-10", "NTSC", {Rom16Mbit}},
  //Ghoul Patrol (SHVC-AGJJ-JPN, SHVC-AGJJ-0)
  {"3a59d7d8df992e9e19c3944f1e17b8a3e9500b266412f51af306e14ff543ab45",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Gokinjo Boukentai (SHVC-A3LJ-JPN, SHVC-A3LJ-0)
  {"4e790991a1dc4a9df209f68895412597b4069b42971683c3a3092a160556f305",
   "SHVC-1J1M-20", "NTSC", {Rom20Mbit, Ram16Kbit}},
  //Gourmet Sentai - Bara Yarou (SHVC-AV6J-JPN, SHVC-AV6J-0)
  {"8d4e736e1876182a5cc6d9dcc3ca4eb36b16485bc35e2f40e750d023138ada43",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Great Battle V, The (SHVC-AG5J-JPN, SHVC-AG5J-0)
  {"4a910531609abb6e0a8bab15c1c6269b608eb72cb2fbf227c0e706d0d6f6fe5b",
   "SHVC-2A0N-20", "NTSC", {Rom12Mbit}},
  //Hagane (SHVC-AHGJ-JPN, SHVC-AHGJ-0)
  {"83a9d5c7732677838fd4812071aacf04e513e43b3a52e68bd7242db23b2ecc95",
   "SHVC-1J0N-10", "NTSC", {Rom16Mbit}},
  //Iron Commando - Koutetsu no Senshi (SHVC-AICJ-JPN, SHVC-AICJ-0)
  {"8e0d620a307a225a757bbc9ef2a2a666792e5d533aa0279d3c0060a1b93ead82",
   "SHVC-2A0N-20", "NTSC", {Rom10Mbit}},
  //Itoi Shigesato no Bass Tsuri No. 1 (SHVC-ZBPJ-JPN, SHVC-ZBPJ-0)
  {"4dfba33201de6b5dec952d0f327aeb44ed784c025a72c982356dd41b52efc219",
   "BSC-1L3B-01", "NTSC", {Rom32Mbit, Ram64Kbit, InternalRam16KbitVolatile}},
  //Joushou Mahjong Tenpai (SHVC-ZTMJ-JPN, SHVC-ZTMJ-0)
  {"23b320be74b9fc20de512080be3051575ba36c3246d5c4ee224f31a2fa7808f5",
   "BSC-1J3M-01", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Kagakusha Harley no Haran Banjou (SHVC-HV, SHVC-HV-0)
  {"ff19a9c3f5a1ccb3ac6261886f54870ac910b0f25df9e46a436e4a621f8a0a59",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Karuraou (SHVC-OH, SHVC-OH-0)
  {"f9ec39546e18b15b8f6a738204d0227c1542cd8157e3e0ea16934e76f39e288c",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Kiki Kaikai - Nazo no Kuro Manto (SHVC-KK, SHVC-KK-0)
  {"1281841d3b9624e3b4cc3234f46350ce65473fba8d963b30a9f25b5385b8dd83",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Kiki Kaikai - Tsukiyo Soushi (SHVC-3N, SHVC-3N-0)
  {"374e411f64e4fd581a32296c90a5c74c0adf2936003077565e0672d0a91affdf",
   "SHVC-2A0N-11", "NTSC", {Rom12Mbit}},
  //Kirby no Kirakira Kids (SHVC-BKKJ-JPN, SHVC-BKKJ-0)
  {"1906b351d51fc0fc6d5a3cfa0fe7cb45b10d09aba256c411f5abad827bce95c6",
   "SHVC-1A1M-20", "NTSC", {Rom16Mbit, Ram16Kbit}},
  //Lennus II - Fuuin no Shito (SHVC-ALNJ-JPN, SHVC-ALNJ-0)
  {"0266520683f2df2179a2e6abf62754d0e8c7d82d12e59d3d3cbf7ae403a2625f",
   "SHVC-1J3M-20", "NTSC", {Rom32Mbit, Ram64Kbit}},
  //Lethal Enforcers (SHVC-LK, SHVC-LK-0)
  {"fe44f9d0db9f04f704764577b94e5bf2e18bc7a1c4ff1e6bdaca06d49ed6813c",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Magical Drop 2 - Bunka Housou Special Version (SHVC-AOQJ-JPN, SHVC-AOQJ-0)
  {"106c8158a10f493e0f57bd66ee3b3db36af01964bc44a48819498bf02cb1af7c",
   "SHVC-1J0N-20", "NTSC", {Rom16Mbit}},
  //Magical Pop'n (SHVC-AIAJ-JPN, SHVC-AIAJ-0)
  {"ed617ad12c865fc9c9c5c75de840d3afeded57d13ca3a3062bf8e30095629414",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Majuuou (SHVC-AOHJ-JPN, SHVC-AOHJ-0)
  {"78d0f6dd9ce0813e0532c7b25c7fa0b6b945d12a4ace21aa940e98babf4dacb1",
   "SHVC-1A0N-30", "NTSC", {Rom12Mbit}},
  //Mario & Wario (SHVC-WE, SHVC-WE-0)
  {"c51c5930b344f553415d54c3c964c050e1eb6355b10f5966deabb686e70e1750",
   "SHVC-YA0N-01", "NTSC", {Rom8Mbit}},
  //Mario Paint (SHVC-MP, SHVC-MP-0)
  {"e842cac1a4301be196f1e137fbd1a16866d5c913f24dbca313f4dd8bd7472f45",
   "SHVC-1A5B-04", "NTSC", {Rom8Mbit, Ram256Kbit}},
  //Mighty Morphin Power Rangers (SHVC-52, SHVC-52-0)
  {"dd314086a62e587bc6ad50c84a38a6ff9082b2d2d06dc50be5fa4c096bed5da3",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Mini Yonku Shining Scorpion - Let's & Go!! (SHVC-A4WJ-JPN, SHVC-A4WJ-0)
  {"2298d92acdfecc7270a6c9a57a6ddc55d7fa841fe9c0e7c0d64e33682fffa429",
   "SHVC-1L5B-20", "NTSC", {Rom32Mbit, Ram256Kbit, InternalRam16KbitVolatile}},
  //Motoko-chan no Wonder Kitchen (SHVC-WK, SHVC-WK-0)
  {"a5bfdaaf490d834917f7ac23ec115147b4c94bf4c18c62e18c64431d7cc79b01",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Ninja Ryuukenden Tomoe (SHVC-ANRJ-JPN, SHVC-ANRJ-0)
  {"97c5dcdc457fb29e6294ed93bc2a74117126c45eb399c7caf5920eca36fb63ec",
   "SHVC-1A0N-30", "NTSC", {Rom12Mbit}},
  //Ninja Warriors, The - Again (SHVC-NI, SHVC-NI-0)
  {"c48a4ca22d001eb269fd85110fbe459034bf89f14b5b2733ee70b2d10c0687c0",
   "SHVC-2A0N-11", "NTSC", {Rom12Mbit}},
  //Nomark Baku Haitou - Shijou Saikyou no Janshi-tachi (SHVC-AAPJ-JPN, SHVC-AAPJ-0)
  {"b41126e52ce1696da2efe524f7fd7467d76dcc3fbfa52ff6666671137587b089",
   "SHVC-1J3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Ongaku Tsukuuru Kanadeeru (SHVC-ZMCJ-JPN, SHVC-ZMCJ-0)
  {"d712adecbde70a74c4a580fe90a45d0d19f2641d1b4e091d507bddeec9601de1",
   "BSC-1J5M-01", "NTSC", {Rom8Mbit, Ram256Kbit}},
  //Pachinko Fan - Shouri Sengen (SHVC-APSJ-JPN, SHVC-APSJ-1)
  {"18434c35fe5196bf699494bb5dbabda23019cfea099f4ca638437fda43133b39",
   "SHVC-1A3M-30", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Pachinko Tetsujin - Nanaban Shoubu (SHVC-A77J-JPN, SHVC-A77J-0)
  {"87e8e3f8b4fc83d2e56662c8b6844b104f6b562744c090d96cdacfcb9523af39",
   "SHVC-2A3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Pitfall - Maya no Daibouken (SHVC-APAJ-JPN, SHVC-APAJ-0)
  {"e9a1f5cf088e060293b5566e7f518b0da89aeaebffb1c3f73fcc3f36fac036ae",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Plok! (SHVC-P4, SHVC-P4-0)
  {"96af51216ee7d2978265a474e382835a88b78d12b456a57f39f944a048e95574",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Pokonyan! - Henpokorin Adventure (SHVC-APOJ-JPN, SHVC-APOJ-0)
  {"e98821977389fe0ae16ec22e1f63d226698b5f869b2228885bd231a8a551c003",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Rendering Ranger R2 (SHVC-AVCJ-JPN, SHVC-AVCJ-0)
  {"82a9ee11b5640409c67772363f1148517b26127cef13aa2a8ffc2480b487d81f",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Rockman & Forte (SHVC-AR6J-JPN, SHVC-AR6J-0)
  {"4fc2832e7aa01d105ca67977b38840ec1188869b5e74d20e58613c1cd127d78f",
   "SHVC-1J1M-20", "NTSC", {Rom32Mbit, Ram16Kbit}},
  //Rockman X (SHVC-RX, SHVC-RX-0)
  {"2626625f29e451746c8762f9e313d1140457fe68b27d36ce0cbee9b5c5be9743",
   "SHVC-2A0N-01#A", "NTSC", {Rom12Mbit}},
  //Rockman X (SHVC-RX, SHVC-RX-1)
  {"76f80cdf704a0e1daf1af5bbf564e427b425a5ee42329417de6f29219fe63e5f",
   "SHVC-2A0N-11", "NTSC", {Rom12Mbit}},
  //Romancing SaGa 3 - Taikenban Sample ROM (SHVC-AL9J-JPN, SHVC-AL9J-0)
  {"6dfc016c571a16e5d42045060b1a88b6f3da5831e05b33c22035e1d990deccf3",
   "SHVC-1J0N-20", "NTSC", {Rom32Mbit}},
  //RPG Tsukuuru 2 (SHVC-ZR2J-JPN, SHVC-ZR2J-0)
  {"d1e0d1c930011d22423cb7cde8feac445a00705da8067a4e53a735b08389a19d",
   "BSC-1A7M-01", "NTSC", {Rom16Mbit, Ram512Kbit}},
  //Rushing Beat Shura (SHVC-R6, SHVC-R6-0)
  {"00e78318926e5cae79bce0535fddd3dccaa732f5c70e43acefc2769a9899eaed",
   "SHVC-1J0N-01", "NTSC", {Rom16Mbit}},
  //Same Game (SHVC-ZS5J-JPN, SHVC-ZS5J-0)
  {"3a709383208d8258dceb20a5e566903326515ba42931bf97fd389a415a13a72d",
   "BSC-1J3M-01", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //SD Gundam G Next (SHVC-ZX3J-JPN, SHVC-ZX3J-0)
  {"208f5ecb7a82b33629e67f39e96b7aa7a992cb2fcc3d1e4eb959abb0a8b7dd95",
   "BSC-1L5B-01", "NTSC", {Rom12Mbit, Ram256Kbit, InternalRam16KbitVolatile}},
  //Seiken Densetsu 3 - Taikenban Sample ROM (SHVC-A3EJ-JPN, SHVC-A3EJ-0)
  {"f1acb9fb0c73b4799b28c26d339823a8c6713106fdf1a15260e75ebb47b376f7",
   "SHVC-1J3M-20", "NTSC", {Rom32Mbit, Ram64KbitVolatile}},
  //Shounen Ninja Sasuke (SHVC-EO, SHVC-EO-0)
  {"601161a459e68824a24e635190e9e786dc93081803b4db66ac5a4744bb422841",
   "SHVC-2A3M-11", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Sonic Blast Man II (SHVC-2C, SHVC-2C-0)
  {"302ba8a084081bbdd4f1f25bb473fe072b07d1514716c5a3ffd258595e9a176d",
   "SHVC-2J0N-11", "NTSC", {Rom12Mbit}},
  //Sound Novel Tsukuuru (SHVC-ZSNJ-JPN, SHVC-ZSNJ-0)
  {"7be858fc681df6728650f460d67fe6c80d816d5fbfc530c11153f652f8b1878e",
   "BSC-1A7M-10", "NTSC", {Rom24Mbit, Ram512Kbit}},
  //Star Ocean (SHVC-ARFJ-JPN, SHVC-ARFJ-0)
  {"efae37be832d0ea1490784d57bef00761a8bf0b5bcef9c23f558e063441c3876",
   "SHVC-LN3B-01", "NTSC", {Rom48Mbit, Ram64Kbit}},
  //Stone Protectors (SHVC-ASOJ-JPN, SHVC-ASOJ-0)
  {"e722d20b9c264f81bbdb37d77338c5767f6b549af489486e75a648a0a65d5bfc",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Street Fighter Zero 2 (SHVC-AUZJ-JPN, SHVC-AUZJ-0)
  {"f15731675e22dbf3882b777b2d8cd541a637dfdf5d8880c83903cf1e0b64590e",
   "SHVC-1N0N-10", "NTSC", {Rom32Mbit}},
  //Sufami Turbo (SHVC-A9PJ-JPN, SHVC-A9PJ-0)
  {"edacb453da14f825f05d1134d6035f4bf034e55f7cfb97c70c4ee107eabc7342",
   "BANDAI-PT-923", "NTSC", {Rom2Mbit}},
  //Super Back to the Future - Part II (SHVC-B2, SHVC-B2-0)
  {"e57aa265b2fbfb7ee7f5488a3df06ae771db202d59ebbd13df8fc2db80a856f3",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Super Bomberman 2 - Taikenban (SHVC-9B, SHVC-9B-0)
  {"442397be57b3740ca236cfb37633b95f88a2c80dafc94b56a805229793563ce1",
   "SHVC-1J0N-10", "NTSC", {Rom8Mbit}},
  //Super Bomberman 5 - CoroCoro Comic (SHVC-AK8J-JPN, SHVC-AK8J-0)
  {"5f8e6894f71c62bc5e70485715dbd2e2d8f3c0383ec54211dc5fe180098d0e3f",
   "SHVC-1J3M-20", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Super Formation Soccer '95 - della Serie A - Xaqua (SHVC-ADEJ-JPN, SHVC-ADEJ-0)
  {"f73238b97807fc37911d9e94ad7b671be2746baf11200974e12aeb089b7f3c35",
   "SHVC-2J3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Super Game Boy (SHVC-SGB, SYS-SGB-2)
  {"4d7fc331a811b8dc630b469262fd6f45e289243cef83101f32038158967d1b28",
   "SGB-R-10", "NTSC", {Rom2Mbit, SGB1Boot}},
  //Super Game Boy 2 (SHVC-SGB2-JPN, SYS-SGB2-10)
  {"e1db895a9da7ce992941c1238f711437a9110c2793083bb04e0b4d49b7915916",
   "SHVC-SGB2-01", "NTSC", {Rom4Mbit, SGB2Boot, Osc20971520}},
  //Super Mahjong Taikai (SHVC-IQ, SHVC-IQ-0)
  {"f56c083e54bc94efdc46c5224b3ceebc56c8ba7a0c38ee8620b0f73cd1317677",
   "SHVC-1A3B-13", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //Super Mahjong Taikai (SHVC-IQ, SHVC-IQ-1)
  {"96c0cb3c670c36e068c36b38d1edae145f24f60159537da4988bf956eee58d59",
   "SHVC-1A3B-13", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //Super Mahjong Taikai (SHVC-IQ, SHVC-IQ-2)
  {"b3204162def67b0dc40097344074e9b660ed296e5b5e22e778f373f0b985645b",
   "SHVC-1A3B-13", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //Super Mahjong Taikai (SHVC-IQ, SHVC-IQ-3)
  {"15d1187d17fa10c77152f691197d33674e64c33a1f8ceb37e8570588be507b89",
   "SHVC-1A3B-13", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //Super Momotarou Dentetsu DX - JR Nishi Nihon Presents (SHVC-ANWJ-JPN, SHVC-ANWJ-0)
  {"68def3754ee32d6bce8f7e346e4d46dc2861c2c590835f8151c291c78f37b21b",
   "SHVC-1J3M-20", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Super Ninja-kun (SHVC-8Q, SHVC-8Q-0)
  {"3972e52c1a6641842160ed70bac59c51d0d68a234deb8b2ad3b1e5daea38446e",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Super Sangokushi II (SHVC-XL, SHVC-XL-1)
  {"ecd462c64516169cc83dd266af354fe676fcf53811863a361d78cc918619da0d",
   "SHVC-1A5M-20", "NTSC", {Rom8Mbit, Ram256Kbit}},
  //Super Scope 6 (SHVC-LR, SHVC-LR-0)
  {"fde83367c1caf6edfb41a0c609bacc90084e9808b32ba52b13d204eb59535ab5",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Super Tetris 2 + Bombliss (SHVC-T2, SHVC-T2-0)
  {"8dda3b0888a32005041f2feb9be4e14807d40291f951a4612461cf41dac9cb78",
   "SHVC-1A1B-06", "NTSC", {Rom8Mbit, Ram16Kbit}},
  //Super Turrican (SHVC-T9, SHVC-T9-0)
  {"a72b6f6722decc1c9e3f979f3d637794d3016b525822dd97f2aeba88696959aa",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Sutte Hakkun (SHVC-BSHJ-JPN, SHVC-BSHJ-0)
  {"db04fad1cfb1b8a58cb05ce62ae9e66532923699b54499344869cf8143f06098",
   "SHVC-1J3M-20", "NTSC", {Rom23Mbit, Ram64Kbit}},
  //Tales of Phantasia (SHVC-ATVJ-JPN, SHVC-ATVJ-0)
  {"77b2d5450ce3c87185f913c2584673530c13dfbe8cc433b1e9fe5e9a653bf7d5",
   "SHVC-LJ3M-01", "NTSC", {Rom48Mbit, Ram64Kbit}},
  //Tatakae Genshijin 3 - Shuyaku wa Yappari Joe & Mac (SHVC-J3, SHVC-J3-0)
  {"c9002e77bcc656e033c35e2574ee6067c4c0d070943359a850806c123a558949",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Teenage Mutant Ninja Turtles - Turtles in Time (SHVC-TM, SHVC-TM-0)
  {"b97f1bb3c7258d500660757a57c1c7e1d90a719dfcf7b3de5e8a0d06f7f8e814",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //UFO Kamen Yakisoban - Kettler no Kuroi Inbou - Keihinban (SHVC-Y7, SHVC-Y7-0)
  {"d844223275a9f8d428c73d5540c6e9ddd2781c53ba8a8d733bde5835ebfa4e25",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Undake 30 - Same Game Daisakusen - Mario Version (SHVC-ANZJ-JPN, SHVC-ANZJ-0)
  {"b66da2a23f249e525b1dd444596a3f10559cb3c30fa3c0bca83ed8f4405fcfcf",
   "SHVC-1J3M-20", "NTSC", {Rom3Mbit, Ram64Kbit}},
  //Undercover Cops (SHVC-AUCJ-JPN, SHVC-AUCJ-0)
  {"cb8073cf95eace56ba4324a2106164fa540900c2de083aff490c4afe91ae95f7",
   "SHVC-1J0N-20", "NTSC", {Rom16Mbit}},
  //Wild Guns (SHVC-4W, SHVC-4W-0)
  {"6b37c3bd79db2553bf71b79efbb131d96c40462cffac54c40dbc783f1ef44428",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Wrecking Crew '98 (SHVC-BWCJ-JPN, SHVC-BWCJ-0)
  {"491b5d20c0e00eaa7ae89e9f4cde044408258aa31042bb3ed16dff082e01a7a7",
   "SHVC-1J3M-20", "NTSC", {Rom15Mbit, Ram64Kbit}},
  //Yamaneko Bubsy no Daibouken (SHVC-UY, SHVC-UY-0)
  {"c06e3c14a2f73180a7a6ff50ee76790c4542d58e8994bb3fae06412f7303d089",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Yoshi no Cookie - Kuruppon Oven de Cookie (SHVC-YO, SHVC-YO-0)
  {"2b2fe61ac7a79c3cfaa0bc16f1b1f4da544fcc37cfdf3c18879d31b8b9f87941",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Youkai Buster - Ruka no Daibouken (SHVC-AYOJ-JPN, SHVC-AYOJ-0)
  {"64a124461cc12dd073191563729f559d0cf8911890ca7ede051e32024f6d9695",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},

  //Super Famicom (ROC)

  //Sanguozhi III (SNSN-S3-ROC, SCHN-S3-0)
  {"1cf13dac329f83a7fe5347dcc20f92c3a09b3eab1511dd461f9cec90e9258403",
   "SHVC-1J5M-20", "NTSC", {Rom12Mbit, Ram256Kbit}},

  //Super Nintendo (AUS)

  //Lufia (SNSP-ANIP-AUS, SPAL-ANIP-0)
  {"7dbaebb1007984610623cb0b571f0e7167d73d89274598bfffc845cfb2de4aac",
   "SHVC-1A3M-30", "PAL", {Rom20Mbit, Ram64Kbit}},
  //Space Invaders (SNSP-IC-AUS, SPAL-IC-0)
  {"0483780080d10bae49f62c3e4bf6954f891a29c0b1356b3a073cc894784593b8",
   "SHVC-1A0N-30", "PAL", {Rom2Mbit}},
  //Super Chase HQ (SNSP-QT-AUS, SPAL-QT-0)
  {"a1daaaaacf723ddfa4fcb406d0218a045d8f8a78674b6449a2322a0306e0af9f",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},

  //Super Nintendo (BRA)

  //FIFA - A Caminho da Copa '98 (SNS-A8FB-BRA, SNS-A8FB-0)
  {"1edcceab07d1544dcbd0fd681148b0fbefeea58b7077136fa0c3011973bf34df",
   "EA-1A3M-30", "NTSC", {Rom16Mbit, Ram64Kbit}},

  //Super Nintendo (CAN)

  //Legend of Zelda, The - A Link to the Past (SNS-ZF-CAN, SNS-ZF-0)
  {"dd499445275fca6692c0487a8bd70a23f6c8e78e766df0e3c58fbbe53f8adb06",
   "SHVC-1A3B-13", "NTSC", {Rom8Mbit, Ram64Kbit}},

  //Super Nintendo (ESP)

  //Addams Family, The - Pugsley's Scavenger Hunt (SNSP-AH-ESP, SPAL-AH-0)
  {"bd5e7a6bc08f64d39c54204b82c6c156f144c03e13c890128588c5faa560659c",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Bram Stoker's Dracula (SNSP-5D-ESP, SPAL-5D-0)
  {"7a75021fb390d04645b654a3dbd986c82cee1dbf34018e7ff7bf4b6ea125fa35",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Cool World (SNSP-CD-ESP, SPAL-CD-0)
  {"6582c8f0ebec73d9dee61c1ff95b7b8e7c753a30c7bdd5dab560025dc531a43e",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Jack Nicklaus Golf (SNSP-JN-ESP, SPAL-JN-0)
  {"4a4803056afb251b06a2e9fa68d8062b6999156535bb66ff9fb069de180f32c1",
   "SHVC-1A0N-10", "PAL", {Rom4Mbit}},
  //Jurassic Park (SNSP-J8-ESP, SESP-J8-0)
  {"929e15c8439b3beea249730e598e72cb192a3a70af0624ab7f91300f8f786a13",
   "SHVC-2A0N-01", "PAL", {Rom16Mbit}},
  //Lost Vikings, The (SNSP-LV-ESP, SESP-LV-0)
  {"bd7e98db82d6b52307be1f3e1fd171e1e7204dc1f8810a95ee2cc64757087e4a",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Lufia (SNSP-ANIS-ESP, SPAL-ANIS-0)
  {"6eecabd46305ac95d9cf3a17e1392c24a1b68a7a313173ef0c5b5a3a24cf3353",
   "SHVC-1A3M-30", "PAL", {Rom24Mbit, Ram64Kbit}},
  //MechWarrior (SNSP-WM-ESP, SESP-WM-0)
  {"d70bc7916ed5132c3b0053f2adbb5004d78ccb986210c9440fedf642cac68554",
   "SHVC-1A1M-10", "PAL", {Rom8Mbit, Ram16Kbit}},
  //Sonic Blast Man (SNSP-SK-ESP, SPAL-SK-0)
  {"d2233d6310522bbf183b6ca9bbe3e2afaf24de0cc4304bff6d0d547d678aed6f",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Super Battletank 2 (SNSP-2X-ESP, SESP-2X-0)
  {"a20d346da18ddabf70dc43f5095c4189c4a646ca8e6d4ed6c68c20e380f50332",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Super James Pond (SNSP-J5-ESP, SPAL-J5-0)
  {"9eaf1c46d8a068c910d66f582e23b1155882ddfa4b9fd0813819fc5c008167e2",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //Syvalion (SNSP-SY-ESP, SPAL-SY-0)
  {"bd9cbb4c115716ec0f5d2d438bb812d02d496c41b7677a1d9520ff454254247b",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Terranigma (SNSP-AQTS-ESP, SPAL-AQTS-0)
  {"7f731f4bb620e682132660da39641dda5762211dca4732f8192dd2411211b822",
   "SHVC-1J3M-20", "PAL", {Rom32Mbit, Ram64Kbit}},
  //Tiny Toon Adventures - Buster Busts Loose! (SNSP-TA-ESP, SESP-TA-0)
  {"981128c93f0753dec7af29ec084f13e704cc5d02414be55bb477fc4b2fef5e58",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Turn and Burn - No-Fly Zone (SNSP-ZN-ESP, SESP-ZN-0)
  {"ce2445ecd0a43f6025dc80857d91dae7c46d33f7821bf98232c2894ca1959da2",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Whirlo (SNSP-SH-ESP, SPAL-SH-0)
  {"9ed876a632aa699047e9efba8a64ab57abc55086a0aab6b5fa67d87ea4647f3f",
   "SHVC-1A0N-10", "PAL", {Rom8Mbit}},
  //World Cup USA '94 (SNSP-U4-ESP, SPAL-U4-0)
  {"ffcdce24171d9dc225a8a8b52e7d24a7832873f85135767359952537a8b9f8f1",
   "SHVC-2J3M-11", "PAL", {Rom12Mbit, Ram64Kbit}},
  //Young Merlin (SNSP-Y6-ESP, SPAL-Y6-0)
  {"d897f80465d02a92f17e1eecb727b99211ec2fb9c58cbabfa76b35c554096ea6",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},

  //Super Nintendo (EUR)

  //Aaahh!!! Real Monsters (SNSP-ANNP-EUR, SPAL-ANNP-0)
  {"ec3e81d628a293514e303b44e3b1ac03461ddd1da32764b10b7fab1e507602df",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Adventures of Batman & Robin, The (SNSP-ABTP-EUR, SPAL-ABTP-0)
  {"a0baba78c9cad02957b80ed74fc8d09fac3c77e131e47333ef42ba471dc61228",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Adventures of Mighty Max, The (SNSP-AMOP-EUR, SPAL-AMOP-0)
  {"e0c065aecfb6167cdb6dee8368b5f36d52fe55131ed4f6adbb3b2c62a39aafca",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Air Cavalry (SNSP-ACCP-EUR, SPAL-ACCP-0)
  {"ffd634dbfa9ad88a81cfc59adcc889c15e03730536c171d358bf58b37c6bca6a",
   "SHVC-1A0N-30", "PAL", {Rom8Mbit}},
  //Alien 3 (SNSP-A3-EUR, SPAL-A3-0)
  {"65feac0ff8bf834bdb3f1eade09102496e1bd021a261ca05fc3a75983c357c84",
   "SHVC-1A0N-30", "PAL", {Rom8Mbit}},
  //Animaniacs (SNSP-ANCP-EUR, SPAL-ANCP-0)
  {"79ff74b758bb5df40d9fb6f830e9370de799c7a1423c482b2cc74eee78c55127",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Archer Maclean's Super Dropzone (SNSP-ASDP-EUR, SPAL-ASDP-0)
  {"41084f83e269d46b9d589f11c802a15e84fede57d604c7986053f2858f757adc",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Ardy Lightfoot (SNSP-A9-EUR, SPAL-A9-0)
  {"ea4240989114fd2c6dbbf2bfcafb2047ab482ebc4aa276f30f3dc7b551197808",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Bass Masters Classic - Pro Edition (SNSP-A9BP-EUR, SPAL-A9BP-0)
  {"f0cfaab9a4be5b2bac0cb3dafea14cea4cf8d7cbfa562323ab3026466985c9e1",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Batman Forever (SNSP-A3BP-EUR, SPAL-A3BP-0)
  {"a10f7406d76a85e27ae340ed2dd2379897321ed388b439e247b3437fa07806cb",
   "SHVC-1J0N-20", "PAL", {Rom24Mbit}},
  //Beavis and Butt-Head (SNSP-ABUP-EUR, SPAL-ABUP-0)
  {"4d347d60795008852ec11bc8e0256a3d1f159bf48c130b9798cb2961e560f319",
   "SHVC-2A0N-20", "PAL", {Rom12Mbit}},
  //Boogerman - A Pick and Flick Adventure (SNSP-AB4P-EUR, SPAL-AB4P-0)
  {"a73c8864743dd64a61d756ebe001a1244d6ae387621a46f9da4421d061c6b7ac",
   "SHVC-1J0N-20", "PAL", {Rom24Mbit}},
  //Breath of Fire II (SNSP-AF2P-EUR, SPAL-AF2P-0)
  {"597894334926c326e332ecdea0d4ad61430ab6af03830a9beeb2c007c280c843",
   "SHVC-1J3M-20", "PAL", {Rom24Mbit, Ram64Kbit}},
  //Brutal - Paws of Fury (SNSP-ABLP-EUR, SPAL-ABLP-0)
  {"a057383e41bd5735b1c554c555b89fe0ff9b7eb7e9f9d46dbefbdd749c8d2181",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Bubsy II (SNSP-ABBP-EUR, SPAL-ABBP-0)
  {"be86b8b9c390f1a85384117ce19170567e1234ddb08b538e1361af2feee63869",
   "SHVC-1J0N-20", "PAL", {Rom16Mbit}},
  //Cannon Fodder (SNSP-ACNP-EUR, SPAL-ACNP-0)
  {"3545306505c463c627bc4ced91ff4413481c945a658860ddc1f6e8e7b4cc6144",
   "SHVC-2A0N-11", "PAL", {Rom12Mbit}},
  //Captain Commando (SNSP-QM-EUR, SPAL-QM-0)
  {"04a347e7d600c8aff435e769f72273ac1ae8160838905f325f03ef4c5aa93bbe",
   "SHVC-1J0N-20", "PAL", {Rom16Mbit}},
  //Carrier Aces (SNSP-ACAP-EUR, SPAL-ACAP-0)
  {"0f37da5beb0beb5e8f8c34443bf0734575649f8222074e3394926c3b697589cc",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Castlevania - Vampire's Kiss (SNSP-ADZP-EUR, SPAL-ADZP-0)
  {"ca99787148aac7053ae9d1a1b06c8a5f42f2bfdd70c2942282a9dd0c1c0fda4f",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Clay Fighter 2 - Judgment Clay (SNSP-ACZP-EUR, SPAL-ACZP-0)
  {"e1e2cc6b7ef58b512bb8aa6848dd67fce9e5d092ea67e6b4f31f156b060cc2b1",
   "SHVC-BJ0N-01", "PAL", {Rom24Mbit}},
  //CutThroat Island (SNSP-AC8P-EUR, SPAL-AC8P-0)
  {"b9d6cf21e7a280b83fadcf513029158be6f4dcdc51f73b699b7c215a5150be42",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Demolition Man (SNSP-AD6P-EUR, SPAL-AD6P-0)
  {"3a158e49478bd9a25b487a347c25f401cd0ed1cd1ccf72d8010752139a2143dc",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Demon's Crest (SNSP-3Z-EUR, SPAL-3Z-0)
  {"f6afe40ced7033c845df84b895230fd26ea0b48e6a58d6b6e18beee9b594ad6e",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Dino Dini's Soccer (SNSP-ADSP-EUR, SPAL-ADSP-0)
  {"a2dc5ffc82e8d055d030c3f021d8df3ae8b08571c8301cdd1d7652248d6f9b55",
   "SHVC-1A3M-21", "PAL", {Rom8Mbit, Ram64Kbit}},
  //Donkey Kong Country 3 - Dixie Kong's Double Trouble (SNSP-A3CP-EUR, SPAL-A3CP-0)
  {"574c61ab1a670a79b8dc69445b8f55aa5b4caa95ed0e1504fae8a1e3d336e7f1",
   "SHVC-1J1M-20", "PAL", {Rom32Mbit, Ram16Kbit}},
  //Dragon - The Bruce Lee Story (SNSP-4N-EUR, SPAL-4N-0)
  {"753467f4e343a563a1e4f5da43b731968a47cf3fc035f98575134e680a596f27",
   "SHVC-1J0N-10", "PAL", {Rom16Mbit}},
  //Dragon Ball Z - Hyper Dimension (SNSP-AZIF-EUR, SPAL-AZIF-0)
  {"89dddd495d29db4542d45bf4a89d387bf2465eb8d2bd5b300c5397d8b24dc4af",
   "SNSP-1L0N3S-01", "PAL", {Rom24Mbit, Ram64KbitVolatile, InternalRam16KbitVolatile}},
  //Earthworm Jim (SNSP-AEJP-EUR, SPAL-AEJP-0)
  {"4a96f3c0a7694a1d8235e2bf03b583ed2e99488d1dc0e26691db003fd23191f7",
   "SHVC-BJ0N-01", "PAL", {Rom24Mbit}},
  //Earthworm Jim 2 (SNSP-A2EP-EUR, SPAL-A2EP-0)
  {"df2b34467581f8ffdad24f59119d54a03875f355d33ab552459b60f8f0de3e78",
   "SHVC-1J0N-20", "PAL", {Rom24Mbit}},
  //Fatal Fury 2 (SNSP-DJ-EUR, SPAL-DJ-0)
  {"f4cabd80dd20b076ff90bf1f394b5dff5800900fa1fe178a42b6af967fd80c25",
   "SHVC-BJ0N-01", "PAL", {Rom20Mbit}},
  //Fatal Fury Special (SNSP-3R-EUR, SPAL-3R-0)
  {"a12391775fa9770f85f383ffaec6441a686c33b2e1800de7c01a79a0b7c93154",
   "SHVC-1J0N-20", "PAL", {Rom24Mbit}},
  //Fever Pitch Soccer (SNSP-AVSP-EUR, SPAL-AVSP-0)
  {"20af141280d75c29a0981c6a4decfa1835c3613a47636a4ae0967948a7878f7c",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //FIFA '97 (SNSP-A7IP-EUR, SPAL-A7IP-0)
  {"ea769b616ad5d6f7b0a5e42951c31096191800347dc9fd6c8c9845f2afa95f5b",
   "EA-1A3M-30", "PAL", {Rom15Mbit, Ram64Kbit}},
  //Final Fight 3 (SNSP-AFZP-EUR, SPAL-AFZP-0)
  {"14e8f7963bd71a3d8792952ae0c0def733178ac720417b954ea5cb12cc76dece",
   "SHVC-1J0N-20", "PAL", {Rom24Mbit}},
  //Firemen, The (SNSP-AFMP-EUR, SPAL-AFMP-0)
  {"a0106f9cff7abbf25e081e2531f6d4b4aedf6f0dc8d155a66506817bff267d12",
   "SHVC-1A0N-30", "PAL", {Rom8Mbit}},
  //Frank Thomas' Big Hurt Baseball (SNSP-AFKP-EUR, SPAL-AFKP-0)
  {"21d79cd5382ad5503fdee1c44416a7a425904cebe37bb531d508ef62aa4f2ed0",
   "SHVC-1A3M-30", "PAL", {Rom24Mbit, Ram64Kbit}},
  //Frantic Flea (SNSP-AF8P-EUR, SPAL-AF8P-0)
  {"6a6a95528e4c8cfdf46cade2a354f3e28f63b55bba002e10af0f60227ec4c833",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Ghoul Patrol (SNSP-AGJP-EUR, SPAL-AGJP-0)
  {"0d7a1649915d45b4c6e0752ea06ad353c2b1a590370912c18deeb42986821624",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Hagane (SNSP-AHGP-EUR, SPAL-AHGP-0)
  {"ee4ab0df49db4024b5da62d04c18c8c866830b54d286dec69440af7285ec2854",
   "SHVC-1J0N-20", "PAL", {Rom16Mbit}},
  //Hurricanes (SNSP-AHUP-EUR, SPAL-AHUP-0)
  {"d98487781da9307309eec8830c6a28c907b0f1848e351df7f5b6d005c653b4ac",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Incantation (SNSP-AIYP-EUR, SPAL-AIYP-0)
  {"21e8632a6da085cae5d4bcf7334c63fbda0028c2a37c0b0c3041ab59f307ebd3",
   "SHVC-1A0N-30", "PAL", {Rom4Mbit}},
  //Indiana Jones' Greatest Adventures (SNSP-AIJP-EUR, SPAL-AIJP-0)
  {"09d937a73595df67c473f1a4beba2f302570c1434d8093051d027ec1e440b984",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //International Superstar Soccer (SNSP-3U-EUR, SPAL-3U-0)
  {"6fe482f91a59a71992e14014a0a4e23fb866cf4e870c10d57c81b0c20ae6688e",
   "SHVC-1A0N-30", "PAL", {Rom8Mbit}},
  //Izzy's Quest for the Olympic Rings (SNSP-AIZP-EUR, SPAL-AIZP-0)
  {"686f2507e9969fd7617fc544c139e124668294d102e79a0eb34478c8deb75271",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Judge Dredd (SNSP-AJDP-EUR, SPAL-AJDP-0)
  {"02cb423199be3368fc2b40148f83b7a48900394983e04d43f94bb7d76ce44e94",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Jungle Strike (SNSP-AJGP-EUR, SPAL-AJGP-0)
  {"2516843fa405ab1aa1f242b57f19977519aefb68599474d2c7065aaef88ecb88",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Jurassic Park Part 2 - The Chaos Continues (SNSP-A2JP-EUR, SPAL-A2JP-0)
  {"9b1dbcac063b524eef533e78cf7051e3f566a49d5ac13d23474dc6afb293d6be",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Justice League Task Force (SNSP-AJLP-EUR, SPAL-AJLP-0)
  {"07386ef7dfcc70a67beb01fa7e2300249914b2ce0b010a74cbfbf0714c32fcf1",
   "SHVC-BA0N-01", "PAL", {Rom20Mbit}},
  //Lemmings 2 - The Tribes (SNSP-L2-EUR, SPAL-L2-0)
  {"51364bc86ba8f00f0eeb2dcd59c68b42f94595af5ce272e914dedb5fc4ffa191",
   "SHVC-1A1M-11", "PAL", {Rom16Mbit, Ram16Kbit}},
  //Marko's Magic Football (SNSP-AMRP-EUR, SPAL-AMRP-0)
  {"bf0d2739c2bd1aeba9cc979928e0702341cb290023dbc39bd25f18c1412fe674",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Marvel Super Heroes in War of the Gems (SNSP-AHZP-EUR, SPAL-AHZP-0)
  {"4f83fc7c1fa4fae99568ae8e049a45e6e65176761fe3ac74315bee8eff846fd4",
   "SHVC-1J0N-20", "PAL", {Rom16Mbit}},
  //MechWarrior 3050 (SNSP-A35P-EUR, SPAL-A35P-0)
  {"9da7274457995b39ae7b00387c1eaab92f1fdb0beac55372726c3a3af1cb8f7e",
   "SHVC-1J0N-20", "PAL", {Rom12Mbit}},
  //Mega Man 7 (SNSP-A7RP-EUR, SPAL-A7RP-0)
  {"81f90a36c07221546c441d67689d951864f071f3218aa96994c0c54e93998a67",
   "SHVC-1J0N-20", "PAL", {Rom16Mbit}},
  //Mega Man X2 (SNSP-ARXP-EUR, SPAL-ARXP-0)
  {"ae6fb12b5077eaa9c13c6124368343bfef076bc1e42f53f442973576266255c4",
   "SHVC-2DC0N-01", "PAL", {Rom12Mbit, Cx4Data, Cx4Ram, Osc20000000}},
  //Mega Man X3 (SNSP-AR3P-EUR, SPAL-AR3P-0)
  {"14cd1e5d7a810426c566c1c4eff16398cace6e7a4c0d7f048fdb1f4c22c1c135",
   "SHVC-1DC0N-01", "PAL", {Rom16Mbit, Cx4Data, Cx4Ram, Osc20000000}},
  //Mohawk & Headphone Jack (SNSP-AJYP-EUR, SPAL-AJYP-0)
  {"02a85c9e783add4e3d44f8f4718c014743f252585fedd9ae5583458237122b35",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Mortal Kombat 3 (SNSP-A3MP-EUR, SPAL-A3MP-0)
  {"b7fa4b79590ecdef2d0303b5cbccf1e1a3af31fca289652acbdb3d5381137f24",
   "SHVC-1J0N-20", "PAL", {Rom32Mbit}},
  //Mortal Kombat II (SNSP-28-EUR, SPAL-28-1)
  {"964f8391806bc8d674f24aa2f201b20982d2f2f3e3efb2f730c4a34a289c3007",
   "SHVC-BJ0N-01", "PAL", {Rom24Mbit}},
  //Mr. Do! (SNSP-AUNP-EUR, SPAL-AUNP-0)
  {"bfec7d5afdf0d41cfce7f4e73dc20d91981db0edc2a0f41c5737d861efd4ab2a",
   "SHVC-1A0N-30", "PAL", {Rom2Mbit}},
  //NBA Jam - Tournament Edition (SNSP-AJTP-EUR, SPAL-AJTP-0)
  {"65377b1f6dbf1b3258c0554fe54ab0fbe59d6c3f07d3cad1c69ff692e0872b9a",
   "SHVC-BA1M-01", "PAL", {Rom24Mbit, Ram16Kbit}},
  //NHL '96 (SNSP-A6HP-EUR, SPAL-A6HP-0)
  {"aa3f0608fa8723a21a4a5121f04098c53a76b5188f4dc30fcc26db9232c734d8",
   "SHVC-1J3M-20", "PAL", {Rom12Mbit, Ram64Kbit}},
  //Ninja Warriors - The New Generation (SNSP-NI-EUR, SPAL-NI-0)
  {"25d04bba3f3b12c63ae7ee4450e1d924df7aff077515d634721e22e6420c09b9",
   "SHVC-2A0N-20", "PAL", {Rom12Mbit}},
  //Olympic Summer Games (SNSP-AO9P-EUR, SPAL-AO9P-0)
  {"d9860f4f9b5e71290c5419b88c49b545f947a35cfe0549c2f32e54f05bc55815",
   "SHVC-1J0N-20", "PAL", {Rom16Mbit}},
  //Operation Starfi5h (SNSP-AOSP-EUR, SPAL-AOSP-0)
  {"2ec71aca4efc3791b6b3e65956df3eafd2a46e223d5ea71aead07d30ca48b6c9",
   "SHVC-1J0N-20", "PAL", {Rom16Mbit}},
  //Phantom 2040 (SNSP-A24P-EUR, SPAL-A24P-0)
  {"908b1b18403a1330e1af5844f8c9d11a66279ff107cf14b56e6be849fbd4a7f9",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Pinball Fantasies (SNSP-APFP-EUR, SPAL-APFP-0)
  {"166fe888ac03f88cce5759c1008021082bd81254aab8fea8203cdb13080709d7",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Primal Rage (SNSP-AR9P-EUR, SPAL-AR9P-0)
  {"1744a87d4817be07948e1b37b59c4de49c85e6aec2cf49879c7b9649d1b1fc90",
   "SHVC-BJ0N-20", "PAL", {Rom24Mbit}},
  //Realm (SNSP-ARQP-EUR, SPAL-ARQP-0)
  {"00e2c72fd82d78c5bb6f144101df6145d0a7f68dd77632f49969f13c5623c59a",
   "SHVC-1A0N-30", "PAL", {Rom8Mbit}},
  //Rise of the Robots (SNSP-AROP-EUR, SPAL-AROP-0)
  {"862a53905b9e2ed33bae8e01e755ab6ca9fe2f181567510cb0840ed9a19f20d8",
   "SHVC-BJ0N-01", "PAL", {Rom32Mbit}},
  //RoboCop vs. The Terminator (SNSP-VR-EUR, SPAL-VR-0)
  {"2d5e3091ce4912e2325dedf99b439c5b4cb6ba6899e25bf8957b19eda942de88",
   "SHVC-1A0N-30", "PAL", {Rom8Mbit}},
  //Smash Tennis (SNSP-JA-EUR, SPAL-JA-0)
  {"09fdef0c959e7275563f65d8267d95a20104f054e9438e9ac739ef7f46120a2d",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Spider-Man & Venom - Maximum Carnage (SNSP-AMCP-EUR, SPAL-AMCP-0)
  {"9638d4daa7bc63fd178b77c4487c3b080def5b808c0b7ccc959101f33e221b42",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Street Fighter Alpha 2 (SNSP-AUZP-EUR, SPAL-AUZP-0)
  {"4001418ceb26f38efbea10b7bcc8233adc7bfcaa7e11dfb401d820f3254f06ef",
   "SNSP-1N0N-01", "PAL", {Rom32Mbit}},
  //Super BC Kid (SNSP-ZH-EUR, SPAL-ZH-0)
  {"4ef0053b294be64353df47e4f7d079cb97044e18263b55d46b6e4f9adda55766",
   "SHVC-2J0N-20", "PAL", {Rom12Mbit}},
  //Super Metroid (SNSP-RI-EUR, SPAL-RI-0)
  {"640acb63dae038ad6f0ae65e103416f5a1f84d4a37ddaeeab5046122def774d5",
   "SHVC-1A3M-30", "PAL", {Rom24Mbit, Ram64Kbit}},
  //Super Soccer (SNSP-FS-EUR, SPAL-FS-0)
  {"148f6bbf0578ff6ec62e6dacb9e3d266f6d7a427baa104e8ecd3cb2df64bca14",
   "SHVC-1A0N-30", "PAL", {Rom4Mbit}},
  //Super Star Wars III - Return of the Jedi (SNSP-ARJP-EUR, SPAL-ARJP-0)
  {"92946358ee4fbc5cb1df81a26ebd323c2f4e8cc76acd038e1191b8aa31ad1c24",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Super Street Fighter II - The New Challengers (SNSP-XW-EUR, SPAL-XW-0)
  {"a52b98da8f65bf2210b7d2e931548c672838fa7e44d852f2e3c6f3cd2ba950d6",
   "SHVC-1J0N-20", "PAL", {Rom32Mbit}},
  //Super Tennis (SNSP-ST-EUR, SPAL-ST-1)
  {"299984b4148ee4503d67cba8469c5023f7ecb204949bc70c3271cc56b117bb8e",
   "SHVC-1A0N-30", "PAL", {Rom4Mbit}},
  //Terranigma (SNSP-AQTP-EUR, SPAL-AQTP-0)
  {"93ba50d853e98e1ca227a2ca72389c0e3ac18d6b50c946b3f618c16c2d3edd38",
   "SHVC-1J3M-20", "PAL", {Rom32Mbit, Ram64Kbit}},
  //Tiny Toon Adventures - Wild & Wacky Sports (SNSP-5Z-EUR, SPAL-5Z-0)
  {"41648e6d73bd1b998f5c0737a4e61cd603e574ce4a3439e579d2b74b14390159",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //True Lies (SNSP-ATLP-EUR, SPAL-ATLP-0)
  {"4ad736a9e1c7f34740afaa7777b8f1a31da4bb4a021e7ae341d1dafd74fa0acc",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Turbo Toons (SNSP-ATTP-EUR, SPAL-ATTP-0)
  {"dbf11d4c77b9aa3416f687201d57d71a23bb8fb0b8fe5e9e8212db3fac036631",
   "SHVC-1A0N-30", "PAL", {Rom4Mbit}},
  //Ultimate Mortal Kombat 3 (SNSP-A3ZP-EUR, SPAL-A3ZP-0)
  {"03540084486c21724819515d1cb967c658f7f08ec180855fa7c191ca13d8bef1",
   "SHVC-1J0N-20", "PAL", {Rom32Mbit}},
  //Urban Strike (SNSP-AUSP-EUR, SPAL-AUSP-0)
  {"fc8c611bc46c850515a933d4388e2123e20ab24a3a3d3c1ac95afdc76c82c3d4",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Val d'isere Championship (SNSP-8Z-EUR, SPAL-8Z-0)
  {"1217ddf2fe475661a54f50e111864102faf854397ce5aceea4297204ebd6cbb6",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Vortex (SNSP-4V-EUR, SPAL-4V-0)
  {"150073c04e9c0e8b283a8eb237acea8fda3268c722f922ee42642009e17dc729",
   "SHVC-1CA0N5S-01", "PAL", {Rom4Mbit, Ram256KbitVolatile, Osc21440000}},
  //Wild Guns (SNSP-4W-EUR, SPAL-4W-0)
  {"f47f1665d97d350dda8bf968543ed38b1daf63081d6f71e517867a5533ce4776",
   "SHVC-1A0N-30", "PAL", {Rom8Mbit}},
  //Winter Gold (SNSP-AXSP-EUR, SPAL-AXSP-0)
  {"aceb9ac7cfd68e6740de47ad1a19be70d4efe3974caa4aa8ec50b0a0a6672e47",
   "SHVC-1CB7B-01", "PAL", {Rom16Mbit, Ram512Kbit, Osc21440000}},
  //X-Kaliber 2097 (SNSP-X7-EUR, SPAL-X7-0)
  {"142b9b3f99811c2314a94d2c4b66aa9d434f5bdc9ccbb1574e3a6cbf2176b378",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},

  //Super Nintendo (FAH)

  //Aero the Acro-Bat 2 (SNSP-AE2P-FAH, SPAL-AE2P-0)
  {"0aafd04a43ae29266e43920a7f9954d4a49f6fe43a5abffecc9c2fd5ad7d6cea",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Alfred Chicken (SNSP-8A-FAH, SPAL-8A-0)
  {"a4b1e125b421c5a58e2fd73edc4d58b31d7a596c07dee263c565f00ee712223f",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Asterix (SNSP-XE-FAH, SPAL-XE-0)
  {"d54d2703e474d7f469766d2d095ffcbbcab893e3fe58bbbcc57e24082a44bb40",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //Asterix & Obelix (SNSP-AXOP-FAH, SPAL-AXOP-0)
  {"d9127808fb02c47dd74fd22f39582c69f19936a794a8efc153cc0e51a0d4d782",
   "SHVC-2A0N-20", "PAL", {Rom12Mbit}},
  //Cobaye, Le (SNSP-LW-FAH, SPAL-LW-0)
  {"e6adeeee287204b06300b790fe048358f54e322306806142fb4e667ae8b57378",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Donkey Kong Country (SNSP-8X-FAH, SPAL-8X-0)
  {"dde314fea056445685b97f9c8b554d2be81ea1fe6ace935934592464908d05fb",
   "SHVC-BJ1M-10", "PAL", {Rom32Mbit, Ram16Kbit}},
  //Donkey Kong Country 2 - Diddy's Kong Quest (SNSP-ADNP-FAH, SPAL-ADNP-1)
  {"259537561fc1a0ddf0beacf9169ccb5fbe8ad88a322c07fccb862a39b379ae62",
   "SHVC-1J1M-20", "PAL", {Rom32Mbit, Ram16Kbit}},
  //Eric Cantona - Football Challenge (SNSP-EC-FAH, SPAL-EC-0)
  {"826a328f401cdf5a9ee87aaa7a2784cbb21813b165a6c7ca3f702fe6ba8c0804",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //FIFA International Soccer (SNSP-84-FAH, SPAL-84-0)
  {"ce09743d44a54f64862d8c53c11c2c84f2f861ec74c778bd8b05b0a3b07708d6",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Jack Nicklaus Golf (SNSP-JN-FAH, SFRA-JN-0)
  {"5a181f25055298579d24571b4f1cd21dd81583fb41a235fc4f226fa28d9df916",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //Lost Vikings, The (SNSP-LV-FAH, SFRA-LV-0)
  {"9b52a2848b78aa7ecb7cac295bce7ae033089af6099e127c2c904f518c6d4b89",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Lucky Luke (SNSP-ALYP-FAH, SPAL-ALYP-0)
  {"8510491f99400115ccf33570269bc4e484fb56370f7ac36f12e73eec19d342da",
   "SHVC-1A0N-30", "PAL", {Rom12Mbit}},
  //Mega Man X (SNSP-RX-FAH, SPAL-RX-0)
  {"1c41bb11c9df5aa8a6ca98caa5215418f37025f7a5e88ff62188b257338af3ab",
   "SHVC-2A0N-11", "PAL", {Rom12Mbit}},
  //Nintendo Scope 6 (SNSP-LR-FAH, SPAL-LR-0)
  {"a6772914f3d0c2fda5bfde855a41f211c89d9452b7bd437b41d69b46727ed6e8",
   "SHVC-1A0N-02", "PAL", {Rom8Mbit}},
  //Parodius (SNSP-PD-FAH, SPAL-PD-0)
  {"558b437e10915c2ca79f376634fa4623c87efdb9292a5878b886c7a6fbef61e2",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Plok (SNSP-P4-FAH, SFRA-P4-0)
  {"034850392507ec2ea7219970a8be7ad4a4418a11eccbda9df7a5bbf4c74f0287",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //R-Type III - The Third Lightning (SNSP-ER-FAH, SPAL-ER-0)
  {"3a30a6aff66e1ab44b7f742eafde45710cd5a7165681649470c3f04afa579927",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Starwing (SNSP-FO-FAH, SPAL-FO-0)
  {"553940ad4b0bbcf375cf2a06f092b44fcd880db820828c8c900c4cd9d4f5753f",
   "SNSP-1C0N5S-01", "PAL", {Rom8Mbit, Ram256KbitVolatile}},
  //Street Fighter II - The World Warrior (SNSP-S2-FAH, SPAL-S2-0)
  {"35c1d6623748f66e254843cf340121e3e268a8301951f35c7ba3ef666bc293bf",
   "SHVC-1A0N-10", "PAL", {Rom16Mbit}},
  //Street Fighter II Turbo - Hyper Fighting (SNSP-TI-FAH, SPAL-TI-1)
  {"54ac1f0c99f1521e4c390f43af5da2138ec0526a97912790bdb53f9ab1b10b63",
   "SHVC-BJ0N-01", "PAL", {Rom20Mbit}},
  //Stunt Race FX (SNSP-CQ-FAH, SPAL-CQ-0)
  {"abe8db202f9bd12d845a4c7ecb97d85fb149d7f17a608b3eae015d92f52f2c04",
   "SHVC-1CA6B-01", "PAL", {Rom8Mbit, Ram512Kbit, Osc21440000}},
  //Super Hockey (SNSP-NH-FAH, SFRA-NH-0)
  {"2b097fb72be6aff2030a488df87a349667eb204c2281fb0a2bb7eeafca33d5ed",
   "SHVC-1A1M-11", "PAL", {Rom8Mbit, Ram16Kbit}},
  //Super Mario All-Stars (SNSP-4M-FAH, SPAL-4M-0)
  {"9760fb407282d91005044fb08f9c15dc3e0ae65063a02eedfbbd285566501fd0",
   "SHVC-1A3B-20", "PAL", {Rom16Mbit, Ram64Kbit}},
  //Super Mario Kart (SNSP-MK-FAH, SPAL-MK-0)
  {"12d04359329bd646fc65c62db6121b4a7e4ece68556d68252e81ced421069f4c",
   "SHVC-1K1B-01", "PAL", {Rom4Mbit, Ram16Kbit, DSP1Program, DSP1Data, DSP1Ram, Osc7600000}},
  //Super Mario World (SNSP-MW-FAH, SPAL-MW-1)
  {"5cc54b1e5c8d3c7701a5e20514145c3b36f15f26fe0a4fe6d2e43677e4b4eda9",
   "SHVC-1A1B-06", "PAL", {Rom4Mbit, Ram16Kbit}},
  //Super Mario World 2 - Yoshi's Island (SNSP-YI-FAH, SPAL-YI-1)
  {"824f07e93c9ad38fe408af561e8979e3c0211f0c6c98aeb6e6bc85cd6f9edc91",
   "SHVC-1CB5B-20", "PAL", {Rom16Mbit, Ram256Kbit, Osc21440000}},
  //Tintin - Le Temple du Soleil (SNSP-A2VP-FAH, SPAL-A2VP-0)
  {"71de4dec6a8e8be685627b6e929317f7cefb836997059bbd3b438ccc07a60044",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Tintin au Tibet (SNSP-AT6P-FAH, SPAL-AT6P-0)
  {"da8b8bccebf51b70213adecda37387d1bdb55aeb7bc0805bb1be1cd9b514daf6",
   "SHVC-1A0N-30", "PAL", {Rom12Mbit}},
  //Val d'Isere Championship (SNSP-8V-FAH, SPAL-8V-0)
  {"5a9103b04b9246f63af9018cbbd7934c6b79076dd9b0062887bd16077cd37c81",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},

  //Super Nintendo (FRA)

  //Aladdin (SNSP-RJ-FRA, SFRA-RJ-0)
  {"65df600780021f13ced52e7fbc507b7b2e6491b2c5c25fe78d0515dcbe669403",
   "SHVC-2A0N-11", "PAL", {Rom10Mbit}},
  //Blanco World Class Rugby (SNSP-WY-FRA, SFRA-WY-0)
  {"7baaa65ced8fed14e161615e1fffff971f10be4b723523b4a7302891db02ba09",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //Dragon Ball Z - La Legende Saien (SNSP-EF-FRA, SFRA-EF-0)
  {"dd920a8f29dde8712a246a56d28ac0825d15c041d7f77f97dbeb37680751ce68",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Dragon Ball Z - Super Butouden (SNSP-Z2-FRA, SFRA-Z2-0)
  {"e135511707c68c16d07b656f63e2b9dc42f436a37b0c85a949fc9e75e1111b34",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Dragon Ball Z - Ultime Menace (SNSP-AZ4F-FRA, SPAL-AZ4F-0)
  {"663116d015cad3398644608ca6f2506071ab23d38b03b4890e1a6caecb1a55aa",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Goof Troop (SNSP-G6-FRA, SFRA-G6-0)
  {"a97a5ffdef892d7574e5cb807ec657059fd65490186feae975079cd11baa2df7",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //Illusion of Time (SNSP-JG-FRA, SFRA-JG-0)
  {"b2a44f5bb49f6a033e5c82f05356246f5918cacf6f026b88cab5a0b410659b01",
   "SHVC-1J3M-20", "PAL", {Rom16Mbit, Ram64Kbit}},
  //Jimmy Connors Pro Tennis Tour (SNSP-JC-FRA, SFRA-JC-0)
  {"8dc982c6dd0dfd094b74e4af94a2b10ddc51d334f7f0fa77a9f70917fa324e84",
   "SHVC-1A0N-10", "PAL", {Rom4Mbit}},
  //Jurassic Park (SNSP-J8-FRA, SFRA-J8-0)
  {"7ba2709cffa654f73b3b1364c13d6a5b595b820629102fe3d51c10bca30d0e4e",
   "SHVC-2A0N-01", "PAL", {Rom16Mbit}},
  //Legend of Zelda, The - A Link to the Past (SNSP-ZL-FRA, SFRA-ZL-0)
  {"29a0d5812ccbb4b11bdb55d8f751a2a797b4110bf402ca8ba15eb2bf85db7b39",
   "SHVC-1A3B-13", "PAL", {Rom8Mbit, Ram64Kbit}},
  //Livre de la Jungle, Le (SNSP-7K-FRA, SPAL-7K-0)
  {"6d37b2ed794b2f3e5f3d28490ffe89a0ff3c8a0cfc0418bd2aa8e0c66d4868ff",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Mario is Missing! (SNSP-MU-FRA, SFRA-MU-0)
  {"18f5666860c36fabebc909d262e234bb0bf51a87b55945c134118a4c36b49b52",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //MechWarrior (SNSP-WM-FRA, SFRA-WM-0)
  {"600df7da79c95e14c1b9e6e54e0b3a061d079831d015ef6f31bc3772c1d0efc6",
   "SHVC-1A1M-01", "PAL", {Rom8Mbit, Ram16Kbit}},
  //Mystic Quest Legend (SNSP-MQ-FRA, SFRA-MQ-0)
  {"1432590492b63d7103caa715e10e3c3ebbc77b63b6472ee9dee0e5afda311551",
   "SHVC-1A3M-20", "PAL", {Rom4Mbit, Ram64Kbit}},
  //Pac-Man 2 - The New Adventures (SNSP-25-FRA, SFRA-25-0)
  {"a4621118ef174d2c8a9ffe934e31ff3a00f66a3aaa13340983eec43625a773f6",
   "SHVC-2A0N-20", "PAL", {Rom12Mbit}},
  //Ranma Half (SNSP-R2-FRA, SFRA-R2-0)
  {"febcb3325240293cc82b4038630b89bbd936f092cb172107eb82452a5555859e",
   "SHVC-2J0N-01", "PAL", {Rom12Mbit}},
  //Roi Lion, Le (SNSP-ALKP-FRA, SPAL-ALKP-0)
  {"896e09a0d24bfec0412aa75d121063b015153a754ed542f7db7d66366b555de4",
   "SHVC-BJ0N-01", "PAL", {Rom24Mbit}},
  //Sailor Moon (SNSP-AE-FRA, SFRA-AE-0)
  {"0aa16d6b588ba05ab00936201e68a694746fc5e1b2e4f2dbf7cda09265a81379",
   "SHVC-2J0N-11", "PAL", {Rom12Mbit}},
  //Secret of Mana (SNSP-K2-FRA, SFRA-K2-1)
  {"b730adcbb34a19f8fd1c2abe27455cc3256329a9b8a021291e3009ea33004127",
   "SHVC-1J3M-11", "PAL", {Rom16Mbit, Ram64Kbit}},
  //SimCity (SNSP-SC-FRA, SFRA-SC-0)
  {"f73e6da9e979c839c7c22ec487bea6667d3e65e7d8f9fcc97a2bcdeb4487cddf",
   "SHVC-1A5M-01", "PAL", {Rom4Mbit, Ram256Kbit}},
  //Soul Blazer (SNSP-SO-FRA, SFRA-SO-0)
  {"1f226553ba05fe738d085a88154469bbc9f9058f7dfc320a327259d84ae5f393",
   "SHVC-1J3M-20", "PAL", {Rom8Mbit, Ram64Kbit}},
  //Terranigma (SNSP-AQTF-FRA, SPAL-AQTF-0)
  {"5d0a234a2fcb343d169206d9d7d578507c44f800ead9cc9ccfa0b1d4cb1cc9e5",
   "SHVC-1J3M-20", "PAL", {Rom32Mbit, Ram64Kbit}},

  //Super Nintendo (FRG)

  //Choplifter III (SNSP-3C-FRG, SPAL-3C-0)
  {"f415cafaaac4d5fe062b61be35e64ee6b5e8b925f12b9c82777b4566d31de8f4",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //Claymates (SNSP-Y5-FRG, SPAL-Y5-0)
  {"5e1cce5ccedb20eff9d188eca445e54bd413db63570fd281f76b3ab56abffd82",
   "SHVC-1J0N-10", "PAL", {Rom8Mbit}},
  //Killer Instinct (SNSP-AKLP-FRG, SPAL-AKLP-0)
  {"ddad4a3708b8cf760e520b784f42d7085154b0699f3824b8d722512ccab687cb",
   "SHVC-1J0N-20", "PAL", {Rom32Mbit}},

  //Super Nintendo (GPS)

  //Super Hockey (SNSP-NH-GPS, SPAL-NH-0)
  {"0d4c05f75c95d5b8c0fc00e61027ce3fda2dd288fcf6695656232176fce7843e",
   "SHVC-1A1M-20", "PAL", {Rom8Mbit, Ram16Kbit}},

  //Super Nintendo (HOL)

  //Lufia (SNSP-ANIH-HOL, SPAL-ANIH-0)
  {"dc8b3144329a23459bfcce93c89e0e561d133709aca6bfc74f9e0755f1a04b91",
   "SHVC-1A3M-30", "PAL", {Rom24Mbit, Ram64Kbit}},

  //Super Nintendo (ITA)

  //MechWarrior (SNSP-WM-ITA, SITA-WM-0)
  {"deab7aad7c168423e43eae14e9e31efa29c7341ab84f936be508911ce508b372",
   "SHVC-1A1M-01", "PAL", {Rom8Mbit, Ram16Kbit}},
  //Super Strike Gunner (SNSP-SG-ITA, SPAL-SG-0)
  {"aafbae4c2a7a5a35c81a183df0470027b4b5690f836592af21c15af6b259328d",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},

  //Super Nintendo (LTN)

  //Death and Return of Superman, The (SNS-9D-LTN, SNS-9D-1)
  {"e678a29a93111cf2016c487ba9977b14de8f719040651a42c74bd74eea2d0d81",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},

  //Super Nintendo (NOE)

  //Addams Family Values (SNSP-VY-NOE, SPAL-VY-0)
  {"b342d12d71729edebc1911725ea23d58c1a397b27253a5c8cd96cfb58af242a9",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Addams Family, The (SNSP-AF-NOE, SPAL-AF-0)
  {"475c601df7384621539ebcf2586a50720cc8de5d089b71fc65ff3f605cff7c8f",
   "SHVC-1A0N-10", "PAL", {Rom8Mbit}},
  //Aero the Acro-Bat (SNSP-XB-NOE, SPAL-XB-0)
  {"12c00475e5d881c26fbdce025d05ca32d4f5534bfa441d9887624a843df74222",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Alien vs. Predator (SNSP-AP-NOE, SPAL-AP-0)
  {"b2df16101a2daa0f718853be92e3cf5d88f8e8843d04962e4b403d13769c1119",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //American Tail, An - Fievel Goes West (SNSP-9W-NOE, SPAL-9W-0)
  {"daa9a6a3872f252d74d7112094b6c97409fc166dae564e032b5158d12443b68c",
   "SHVC-1J0N-10", "PAL", {Rom8Mbit}},
  //Another World (SNSP-TW-NOE, SPAL-TW-0)
  {"85b88af9b1f2071804e27c3ff9d42da6b26417c26b6f8a9e878733b8c35724ab",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Axelay (SNSP-AX-NOE, SPAL-AX-0)
  {"bb81d1730222c518084d06c5ce456ee860d5ccb6a410f14a73e68971305bdd12",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Batman Returns (SNSP-BJ-NOE, SPAL-BJ-0)
  {"ffd6668607ee279d79ef3f2b35713b99f8b046a53c608a82df9d37ef39bb079b",
   "SHVC-1A0N-10", "PAL", {Rom8Mbit}},
  //Battletoads in Battlemaniacs (SNSP-NX-NOE, SPAL-NX-0)
  {"716214f0b17233021f8ee07500530947655c4c871cd041290adb204523984821",
   "SHVC-YA0N-01", "PAL", {Rom8Mbit}},
  //Beethoven - The Ultimate Canine Caper! (SNSP-2V-NOE, SPAL-2V-0)
  {"13cd21706cbb02536714c9f0a4d14b37d59a9161abe155e043fd74ba4d5dea15",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //Blackhawk (SNSP-6Z-NOE, SPAL-6Z-0)
  {"08e02381cf59bdb3ad4d561587c8ccd001c722c7731705a9d84b39cb0337ca53",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Blues Brothers, The (SNSP-B6-NOE, SPAL-B6-0)
  {"34221406999172e342b9442e30d12c467fbcd9afa86bedb5ec5ddb5ebc2ee8a1",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //BOB (SNSP-B4-NOE, SPAL-B4-0)
  {"5a054466ffe0694599498b9d94427b25d4f4d55ab4fc1542335f69025e817a3f",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Brawl Brothers - Rival Turf! 2 (SNSP-RE-NOE, SPAL-RE-0)
  {"6df9b702c65183ef13dd2a66d1bc95e7ec1452e088e9c19a0e3beb9ef952e939",
   "SHVC-2A0N-11", "PAL", {Rom12Mbit}},
  //Bubsy in Claws Encounters of the Furred Kind (SNSP-YN-NOE, SPAL-YN-0)
  {"0a49023824d812c64cd262db6e85ce9900c88af7ac6dab3e47078ab0dd1e546c",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Bugs Bunny - Rabbit Rampage (SNSP-R7-NOE, SPAL-R7-0)
  {"6795e22c6ddcbfa48de1e5b1b22ad72890214533a12e59763cb4b8d5b2535aef",
   "SHVC-2A0N-11", "PAL", {Rom12Mbit}},
  //California Games II (SNSP-C2-NOE, SPAL-C2-0)
  {"a20bdbdafccee20bf17eae28fdb0b79fced5b53f90a1cad259461a37903f9ad1",
   "SHVC-1A0N-10", "PAL", {Rom8Mbit}},
  //Captain America and The Avengers (SNSP-6A-NOE, SPAL-6A-0)
  {"a2e3a81f7dfbd50423bebfce8c2f6b85d58f7336810ee6c813fb74ac7d4427a3",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Championship Pool (SNSP-5P-NOE, SPAL-5P-0)
  {"a60886ea6459861bb8d149023a975c4e83c172847264756840ca0754eb9f1f15",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Chaos Engine, The (SNSP-UD-NOE, SPAL-UD-0)
  {"fd7e471b7855614f1a4782c2194e6d268406c694d0f674350317a3efed26c4aa",
   "SHVC-2J0N-11", "PAL", {Rom12Mbit}},
  //Chessmaster, The (SNSP-CH-NOE, SPAL-CH-0)
  {"9f072794e9f379e35dabd50a714e08b98deab61e3dd97ef982d7504b85b28d24",
   "SHVC-1A0N-02", "PAL", {Rom4Mbit}},
  //Chuck Rock (SNSP-CK-NOE, SPAL-CK-0)
  {"9ae517aef04a7157f9e8e13c874a9ac5f452d02ad6343e03fed9cce0aa515171",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Clay Fighter (SNSP-8C-NOE, SPAL-8C-0)
  {"f000606a504c7a51617c0e32865924a68bf899170aea2647cf403fede8491c0e",
   "SHVC-1J0N-10", "PAL", {Rom16Mbit}},
  //Cliffhanger (SNSP-6C-NOE, SPAL-6C-0)
  {"1ee967210f980b76b6c810a8b130049405183d20e4c308b17c7ef982912fc628",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Congo's Caper (SNSP-J2-NOE, SPAL-J2-0)
  {"e0c51ca00f22716531cb9138cfe8d5af4680cde1c95bfbfcd52c35f246763e65",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //Cool Spot (SNSP-C8-NOE, SPAL-C8-0)
  {"81220ffa1f167d9b5b909b0315a6734fae8957b8d708b3887fb0e9105f816edb",
   "SHVC-1A0N-10", "PAL", {Rom8Mbit}},
  //Cybernator (SNSP-AV-NOE, SPAL-AV-0)
  {"5d42cef66c529939b6038f4ecaf1aeb06acda2dabbf7bcf4e7203f3cb6b43f7a",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Daffy Duck - The Marvin Missions (SNSP-YF-NOE, SPAL-YF-0)
  {"a9ababea552f9d7f756e99bfc0f7f88b30898297c762d35d603837475e713f86",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Daze Before Christmas (SNSP-ADCP-NOE, SPAL-ADCP-0)
  {"6ce516e3d1a7068cc9732cd3517cfd1e92179f2340c63a244625a1ff49815085",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Dennis (SNSP-4D-NOE, SPAL-4D-0)
  {"3e4e16a5d47197a2f7bc724e3a6875b682f738800c7377ea655a6d7f54156a0e",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //DinoCity (SNSP-DW-NOE, SPAL-DW-0)
  {"a7612dbb5fd122090d4fcbffec81d295c0911ff5c83fa865c441c7b3996fcc92",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Dragon's Lair (SNSP-DI-NOE, SPAL-DI-0)
  {"984107f2dbccbcaec1f7e74b62af82785918438144221bd0228fa36419a11ed8",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //F-Zero (SNSP-FZ-NOE, SPAL-FZ-0)
  {"dddacae010766c1201f50810fcf15dff7c0f6d41ac1a1004c8eea4873a71db12",
   "SHVC-1A1B-06", "PAL", {Rom4Mbit, Ram16Kbit}},
  //Fatal Fury (SNSP-GN-NOE, SPAL-GN-0)
  {"450df78c9b7c92e9f8ce5c2ee0e1dbf939031c1e4f9e10c52c8d8f874364d1d6",
   "SHVC-2A0N-10", "PAL", {Rom12Mbit}},
  //Final Fight 2 (SNSP-F2-NOE, SPAL-F2-0)
  {"c7abc997e0f685a726dacd82e2734f557028490c1c9b8e575bc6cbc18de243a4",
   "SHVC-2A0N-11", "PAL", {Rom10Mbit}},
  //First Samurai (SNSP-FK-NOE, SPAL-FK-0)
  {"b7ab3afb4f63b95c2ceafcaf03fd691fe9fc53b173d7fd22a8a111b40f8713b3",
   "SHVC-1A0N-10", "PAL", {Rom4Mbit}},
  //Flashback (SNSP-5F-NOE, SPAL-5F-0)
  {"6cce3d0c8b2eec350475e3c274d7ad80c9a208ba101d9cf9ac637c5d09760ab7",
   "SHVC-2J0N-01", "PAL", {Rom16Mbit}},
  //Flintstones, The - The Treasure of Sierra Madrock (SNSP-9F-NOE, SPAL-9F-0)
  {"c7935e5e147a8c1b2646fbb7776cf73198967bd053f2a58f4f01e9a3a5c2911a",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //George Foreman's KO Boxing (SNSP-GK-NOE, SPAL-GK-0)
  {"6d0095422fe380202e62ed5b34f038681f777dcd9a943cf3534645068e118fb2",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Harley's Humongous Adventure (SNSP-HV-NOE, SPAL-HV-0)
  {"ddda02bc9fff44c702ce6b2d043c8c2dc520c568a1df221de0bde24e16e1618d",
   "SHVC-1A0N-10", "PAL", {Rom4Mbit}},
  //Home Alone (SNSP-HA-NOE, SPAL-HA-0)
  {"320c9a88c2fa3221d8e8d2dc8eaae9d6143753b0b881166b5376bcd50031e1da",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //Home Alone 2 - Lost in New York (SNSP-HN-NOE, SPAL-HN-0)
  {"ca2d67f208e3dc7aaeea88b60d7008b6e00b525bf935c259b642ad5cad783bb1",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //Hook (SNSP-HO-NOE, SPAL-HO-0)
  {"e4b315f714529a9ba593ffa16ac7456db178294405e26811313c08177969a05f",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Hyper Zone (SNSP-HZ-NOE, SPAL-HZ-0)
  {"a9dffa5d97855733f14b1b888bc478e8e0630107812b7b3df729c499e0e0734f",
   "SHVC-1A0N-10", "PAL", {Rom4Mbit}},
  //Illusion of Time (SNSP-JG-NOE, SFRG-JG-1)
  {"039beb46f81ad9e0844ecec420cc78bfdbf2b1ae940adb4fdf08dbf1b55ac7ed",
   "SHVC-1J3M-20", "PAL", {Rom16Mbit, Ram64Kbit}},
  //Incredible Crash Dummies, The (SNSP-C7-NOE, SPAL-C7-0)
  {"42bc8987dda4f8e4a1d135f3327ef89fb51b9bea97a79dba0060f6fdf9f4c0ba",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //James Bond Jr. (SNSP-JJ-NOE, SPAL-JJ-0)
  {"2c08b32ecbba97bea0fbb569186294f9ad738a301d90245d9729046ba0ecabab",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //Jimmy Connors Pro Tennis Tour (SNSP-JC-NOE, SFRG-JC-0)
  {"09299d142e485ba2fcdbd9b3a6d1a5acfbc7fc70b06cf22be28479686419a7a9",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //Joe & Mac - Caveman Ninja (SNSP-JT-NOE, SPAL-JT-0)
  {"74c55ea3c9733bf263628a260df7492fc840d7de1c3fceebb7bcf6d99a8c81d6",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Kevin Keegan's Player Manager (SNSP-PJ-NOE, SFRG-PJ-0)
  {"3fa82117fe88b0b5398995b68624f3027184259456123f2a61d55f668326c769",
   "SHVC-1A3M-10", "PAL", {Rom4Mbit, Ram64Kbit}},
  //Kid Klown in Crazy Chase (SNSP-ZI-NOE, SPAL-ZI-0)
  {"53ccf6970d4577608893f38633cc0609ba0eec1b393f891df31e2e5c2f903a9c",
   "SHVC-1A0N-30", "PAL", {Rom8Mbit}},
  //King of the Monsters (SNSP-KM-NOE, SPAL-KM-0)
  {"11a6c5de89b25836c8b66d3e3077bacdcaf52faab5a0f7fe2bc751aa85a8dd68",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Knights of the Round (SNSP-LO-NOE, SPAL-LO-0)
  {"9bc7afdb9ffaca90db4390697e80a75bf4889cd8529e21c28ad42c41171e2630",
   "SHVC-2A0N-11", "PAL", {Rom12Mbit}},
  //Last Action Hero (SNSP-L5-NOE, SPAL-L5-0)
  {"9ed408bb30b32c0a86605ea80e2b431563a33d54354a4b68e8b7d4eedde25295",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Legend of the Mystical Ninja, The (SNSP-GG-NOE, SFRG-GG-0)
  {"4a7444780a750f97943d974589586d4cf89d8957e396cc5a7ad565cd4c1b70a7",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Looney Tunes Basketball (SNSP-ALTP-NOE, SPAL-ALTP-0)
  {"5ec66298ddb579b35cc5d3df5bfeeee05bdf71347565c7c5f5f3869bf4f1e469",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Lothar Matthaus Super Soccer (SNSP-AOMD-NOE, SPAL-AOMD-0)
  {"0ecdd9d6fc78c0bdbc2f684c682ec834cda1148ed2e675cc783a95c601000d3b",
   "SHVC-1A0N-30", "PAL", {Rom8Mbit}},
  //Magic Boy (SNSP-YG-NOE, SPAL-YG-0)
  {"be9c42913fee053a8d854054a27a0fb4d1cf6c092b46c7291d2743e94204a323",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //MechWarrior (SNSP-WM-NOE, SFRG-WM-0)
  {"8f6920549b28a065a030fbdbe2ea2e9d966d42ab5ac1ef0e9dabc99875a51df2",
   "SHVC-1A1M-10", "PAL", {Rom8Mbit, Ram16Kbit}},
  //Michael Jordan - Chaos in the Windy City (SNSP-AWCP-NOE, SPAL-AWCP-0)
  {"9283ac563e3d8244fb103db13256c669063e67be5eaf6e82b94527f079c9d8a3",
   "SHVC-2J0N-11", "PAL", {Rom10Mbit}},
  //Mortal Kombat (SNSP-KX-NOE, SPAL-KX-0)
  {"4703cb071611874b0d9e9555f102278e33dd494202875dc994a232029148bf67",
   "SHVC-2A0N-01", "PAL", {Rom16Mbit}},
  //Mr. Nutz (SNSP-N8-NOE, SPAL-N8-0)
  {"41803805d28cad8873029c4b648cc6dd7503b7a33afa8ff584434a970dc9d8c1",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Phalanx - The Enforce Fighter A-144 (SNSP-PH-NOE, SPAL-PH-0)
  {"b8fcbad3c712a2ff69a5f9bb9fbe4c4284f91bbe96fe849275a8bcfcb497d204",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Pirates of Dark Water, The (SNSP-8P-NOE, SPAL-8P-0)
  {"ec6f444dcab84d251c12eb4f47aeac23ed997bf0416c5a537bac6bb9d40b725d",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Revolution X (SNSP-AXRD-NOE, SPAL-AXRD-0)
  {"9932ed1419bc606ea19337b74a8ef17adaa6b31be5fca8d2b6b266b3f6383e39",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Rival Turf (SNSP-RB-NOE, SPAL-RB-0)
  {"b2717bec03b627c4f02bd6dd77cfa790ea4eab91f0f47626ea452c50369d35d4",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Samurai Shodown (SNSP-A7SP-NOE, SPAL-A7SP-0)
  {"a0888a9c02b0ca0c9e95246c9ea60407f7f9c4dfde1ff1c15b7f6d5bd4ea5b85",
   "SHVC-BJ0N-01", "PAL", {Rom32Mbit}},
  //Secret of Evermore (SNSP-AEOD-NOE, SPAL-AEOD-0)
  {"c341668847170d36fa5cfb720568b0b1ecbb24fc426a821f665f1d3853a46a6d",
   "SHVC-1J3M-20", "PAL", {Rom24Mbit, Ram64Kbit}},
  //Secret of Mana (SNSP-K2-NOE, SFRG-K2-0)
  {"1444ab11f96f7750db992e9a4160532b27abede8a7054128c09f448300c91ebf",
   "SHVC-1J3M-11", "PAL", {Rom16Mbit, Ram64Kbit}},
  //Starwing (SNSP-FO-NOE, SFRG-FO-0)
  {"bc819454a2082f93b03ad3dc11795eb8cd4ccec72a41560462a91b6f0edd432f",
   "SHVC-1C0N", "PAL", {Rom8Mbit, Ram256KbitVolatile}},
  //Starwing Competition (SNSP-FU-NOE, SFRG-FU-0)
  {"e4df822294a12919b35cd73a1ca24105418ca2c2bc5e08f887fe1d10b3e4f200",
   "SHVC-1C0N", "PAL", {Rom8Mbit, Ram256KbitVolatile}},
  //Super Air Diver (SNSP-AZ-NOE, SPAL-AZ-0)
  {"30291b60cb7bb0bf92dc48b922daff71f6bc4b29200bef5540a522bcb0a64cee",
   "SHVC-1K0N-01", "PAL", {Rom4Mbit, DSP1Program, DSP1Data, DSP1Ram, Osc7600000}},
  //Super Battleship (SNSP-8B-NOE, SPAL-8B-0)
  {"4dcf9213cf22c9e28e58b42ca7808224399d89b9b33f1fd592be6866db42755d",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //Super Castlevania IV (SNSP-AD-NOE, SPAL-AD-0)
  {"3b8e4da1435a548927a120a827eac01fef7d3636f3f763923063e5613adad42f",
   "SHVC-1A0N-02", "PAL", {Rom8Mbit}},
  //Super Double Dragon (SNSP-WD-NOE, SPAL-WD-0)
  {"bbedc3b9263993c1294793895b5901973fbb159157db4c6d1b79ee8245007791",
   "SHVC-1A0N-10", "PAL", {Rom8Mbit}},
  //Super Ice Hockey (SNSP-OX-NOE, SPAL-OX-0)
  {"4c5b426ea5950b66098ba4377f6a86d091d7af2f4783895086a621aa98811596",
   "SHVC-1J0N-10", "PAL", {Rom8Mbit}},
  //Super Probotector - Alien Rebels (SNSP-CS-NOE, SPAL-CS-0)
  {"2b1ca521975c3010650fd2055be8c6b964ea4eff765ad03198ac71995285fee7",
   "SHVC-1A0N-02", "PAL", {Rom8Mbit}},
  //Super R-Type (SNSP-SR-NOE, SPAL-SR-0)
  {"7c7e90fb7c762769219234baf7b5fa6bf574fff7dc63b7134d49ec7c8b38ea7e",
   "SHVC-1A0N-02", "PAL", {Rom8Mbit}},
  //Super SWIV (SNSP-WV-NOE, SPAL-WV-0)
  {"70c07b2c7bdff9353d3849e2d4bde2bfa631b29e0743862635c2212ac551cb27",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Super Turrican (SNSP-TU-NOE, SPAL-TU-0)
  {"1bc2b230d6bb6091412fcc9b957192d9a729496f9f2123449d968afb088fc525",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //Super Turrican 2 (SNSP-A2TP-NOE, SPAL-A2TP-0)
  {"454dbc5383f36e1d611fcc76a23162ae03e269c76c98919b1e7505ea4c7c2402",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Syndicate (SNSP-AFYP-NOE, SPAL-AFYP-0)
  {"eea3584fe574b1e7ba6c559ef32f86a990f54c7fa36b25242656b4c6dc18e6f0",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Teenage Mutant Hero Turtles V - Tournament Fighters (SNSP-8F-NOE, SPAL-8F-0)
  {"3e26fbb8004635f4128f8e989d96f89fddc0a2cf85a8ede6b93ae6648bd6a717",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Terminator 2 - The Arcade Game (SNSP-XV-NOE, SPAL-XV-0)
  {"d6968f79ec66cec751dcf54a1fd0c7321a8e1b69722d81b10d1969a8415412a6",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Terranigma (SNSP-AQTD-NOE, SPAL-AQTD-0)
  {"2465335e0a16e65d41d42067f53d97ce0929d003ef41ec605d160cfb30c20df7",
   "SHVC-1J3M-20", "PAL", {Rom32Mbit, Ram64Kbit}},
  //Terranigma (SNSP-AQTD-NOE, SPAL-AQTD-1)
  {"613cd1a31eaded18648168bd7453a57830ca9a6f3c10de5154625436fbd49556",
   "SHVC-1J3M-20", "PAL", {Rom32Mbit, Ram64Kbit}},
  //Tiny Toon Adventures - Buster Busts Loose! (SNSP-TA-NOE, SPAL-TA-0)
  {"3c94c600fefcf34e5d251885c209d6b61b40de119589b67badec38deeffb46f9",
   "SHVC-1A0N-10", "PAL", {Rom8Mbit}},
  //True Lies (SNSP-ATLD-NOE, SPAL-ATLD-0)
  {"94e6fe78bb1a1d89ccfd74ad92e2a489f8e2e257d6dfe62404155741763f962f",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Unirally (SNSP-4L-NOE, SPAL-4L-0)
  {"a1105819d48c04d680c8292bbfa9abbce05224f1bc231afd66af43b7e0a1fd4e",
   "SHVC-1A3M-30", "PAL", {Rom16Mbit, Ram64Kbit}},
  //WeaponLord (SNSP-ADWP-NOE, SPAL-AWDP-0)
  {"847c9189580fc92e785c8124cbde4f1d72be75e1941b35021f6b159e0470c1b0",
   "SHVC-1J0N-20", "PAL", {Rom24Mbit}},
  //Winter Olympics - Lillehammer '94 (SNSP-W4-NOE, SPAL-W4-0)
  {"8315596b4fe517b970d004336c86ed2bc74e167692ffaa51c529a41e2197519e",
   "SHVC-1J0N-10", "PAL", {Rom16Mbit}},
  //World Heroes (SNSP-WZ-NOE, SPAL-WZ-0)
  {"9eb2f90cae9958ae7f387d797cb28797b5ccaf520c41d4c5ca9494c74a87c422",
   "SHVC-1J0N-01", "PAL", {Rom16Mbit}},
  //Worms (SNSP-AW3P-NOE, SPAL-AW3P-0)
  {"92dd66642e86b9b4156352a583bd479c200c342820a8b6cf906cca6bb923cf25",
   "SHVC-1A0N-30", "PAL", {Rom15Mbit}},
  //Zombies (SNSP-ZA-NOE, SPAL-ZA-0)
  {"24aad9739f8ffe9319f20d4fa1c4f58108e73843d20d65296926e00ba9c456be",
   "SHVC-1A0N-10", "PAL", {Rom8Mbit}},

  //Super Nintendo (SCN)

  //Gods (SNSP-GZ-SCN, SPAL-GZ-0)
  {"beb379ba48f63561c0f939ecd8f623ec06c1b5e06976eef9887e5c62f3df2766",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Shadowrun (SNSP-WR-SCN, SSWE-WR-0)
  {"4fb9eb8fa4d9c3a0b6c24bac5b0a0b0f079f083f5e6dfa937a161c8f4bcde853",
   "SHVC-1A3M-20", "PAL", {Rom8Mbit, Ram64Kbit}},
  //Soul Blazer (SNSP-SO-SCN, SPAL-SO-0)
  {"e15247495311e91db9431d61777a264d4b42def011291d512b273fc8acd1cbfa",
   "SHVC-1A3B-20", "PAL", {Rom8Mbit, Ram64Kbit}},
  //Tintin i Tibet (SNSP-AT6X-SCN, SPAL-AT6X-0)
  {"687c4f9a14cc16605f5e92aa0fe33bf083fe8e39ba781676259fadf932480890",
   "SHVC-2A0N-20", "PAL", {Rom12Mbit}},
  //X-Zone (SNSP-XZ-SCN, SPAL-XZ-0)
  {"a6297356fb06f1575b432fae463171f53e3b786fd77b841557547a9117fb52fe",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},

  //Super Nintendo (UKV)

  //Adventures of Dr. Franken, The (SNSP-6F-UKV, SPAL-6F-0)
  {"38e050ac3ffec01031c6dd8ead20676aacec78ebf8d890a3a00d1badaaba3d3b",
   "SHVC-1A0N-10", "PAL", {Rom8Mbit}},
  //Battletoads & Double Dragon (SNSP-UL-UKV, SPAL-UL-0)
  {"8c5f2f8d45d86b27e48313d136477ba6f30989c93748d800ad6bf82f14ecd4a1",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Desert Fighter (SNSP-OS-UKV, SPAL-OS-0)
  {"536f9c2ff7dfdc6e5b51389142151b1c9e9d73f1c2451eafe16d0224d15ad35f",
   "SHVC-1A3M-20", "PAL", {Rom8Mbit, Ram64Kbit}},
  //Doom (SNSP-AD8P-UKV, SPAL-AD8P-0)
  {"1c12660c99571692d2fba4ba871a1086b115486697e789f85fb939c55eeec7c7",
   "SHVC-1CB0N7S-01", "PAL", {Rom16Mbit, Ram512KbitVolatile, Osc21440000}},
  //Eek! The Cat (SNSP-E7-UKV, SPAL-E7-0)
  {"3d4715ce44045fbb27b72c0925020a52b748c9236db1e7782ee62f74615182fc",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Family Dog (SNSP-D8-UKV, SPAL-D8-0)
  {"b0d2439944b6ae85d4ec6f39c91e3c8b9c740a43d077f4d0675dc2c2235204df",
   "SHVC-1A0N-10", "PAL", {Rom8Mbit}},
  //Flintstones, The (SNSP-AFNP-UKV, SPAL-AFNP-0)
  {"7d423c7d5ac4fef6ae608ae87e77608294ef7e51a6f0afff1042ed66a1c639fe",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Fun & Games (SNSP-7N-UKV, SPAL-7N-0)
  {"e9e2152411fec3bd10e8cd4587b62717169a25a4cd28f491f8e477b9aae2fcee",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Incredible Hulk, The (SNSP-8U-UKV, SPAL-8U-0)
  {"94b2e68503514afe956cbc8ef4fb2cb93a323761e9b7d205e44e544049a4ae3b",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //International Sensible Soccer - World Champions (SNSP-8S-UKV, SPAL-8S-1)
  {"9d936f3b0b5bea0b7c4588e65fa147fff1108d0e630337dd75eb16133a55e317",
   "SHVC-1A3M-20", "PAL", {Rom4Mbit, Ram64Kbit}},
  //James Pond's Crazy Sports (SNSP-JX-UKV, SPAL-JX-0)
  {"975397a09ec1dfa518f1f0a2029ecb74e5b4c1113bf3376de94711672ff4e054",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //Jelly Boy (SNSP-AJBP-UKV, SPAL-AJBP-0)
  {"f5e74f09c485d58b444ef2b168d041a1d451056b5feb295901974ca73190dbdb",
   "SHVC-1A0N-30", "PAL", {Rom8Mbit}},
  //Jurassic Park (SNSP-J8-UKV, SPAL-J8-0)
  {"1be41a3a2d490be97b98f2ab8934d8e8812d7d2596598a7841e3027b23e95261",
   "SHVC-2A0N-11", "PAL", {Rom16Mbit}},
  //Legend (SNSP-6L-UKV, SPAL-6L-0)
  {"6379d7d476a29ae2655e30fc20699772af81abefc903f5816872dd46e4e88242",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Legend of Zelda, The - A Link to the Past (SNSP-ZL-UKV, SPAL-ZL-0)
  {"654183585e88abf965b19570c194f3d69ef209a7f2d32f71881eceaea6a3487e",
   "SHVC-1A3B-13", "PAL", {Rom8Mbit, Ram64Kbit}},
  //Lethal Enforcers (SNSP-LK-UKV, SPAL-LK-0)
  {"0c4038eb0ee37c0faac6a04928b37b5c2f1047ab59c5345da16de48c92db5021",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Lethal Weapon (SNSP-L3-UKV, SPAL-L3-0)
  {"528f9697cdb5b50504aa4f6d6f7882c4997e7141898f9a00a630692b964204eb",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Mighty Morphin Power Rangers - The Fighting Edition (SNSP-A3RP-UKV, SPAL-A3RP-0)
  {"d33f682605b3d6c8a162506ef333a24933ae26a32f10ff8e49fc113bcd189137",
   "SHVC-1A0N-30", "PAL", {Rom12Mbit}},
  //Pilotwings (SNSP-PW-UKV, SPAL-PW-0)
  {"d147bfe392e8c2129fb887379410804d79be426bbffdd01cec7bd2332e03f39e",
   "SHVC-1B0N-10", "PAL", {Rom4Mbit, DSP1BProgram, DSP1BData, DSP1BRam, Osc7600000}},
  //Secret of Mana (SNSP-K2-UKV, SPAL-K2-1)
  {"5702fb6978229e398075cf0d20927b47a5881b572532813557e86b8e9cf63db0",
   "SHVC-1J3M-20", "PAL", {Rom16Mbit, Ram64Kbit}},
  //Sensible Soccer - European Champions (SNSP-8S-UKV, SPAL-8S-0)
  {"e95278ec68bf983111a52e38d5e6031c41141858e87e2cb8ef92fdfe17e41a15",
   "SHVC-1A3M-20", "PAL", {Rom4Mbit, Ram64Kbit}},
  //Side Pocket (SNSP-4P-UKV, SPAL-4P-0)
  {"21f4b54ed90de7bb0f5f02d64d11f80ba9f2147197b7a3bd09fc7aa1858ba0f5",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Spectre (SNSP-7Q-UKV, SPAL-7Q-0)
  {"d02f8e6b75f9b9ede20a32b8ec93c06475f18160ced1eb069cd6a3cbbc3cba2e",
   "SHVC-1A0N-20", "PAL", {Rom7Mbit}},
  //Star Trek - The Next Generation - Future's Past (SNSP-XN-UKV, SPAL-XN-0)
  {"8c7a8aa1d16aeef31244b016ac951eab0b9ccd46daea61adbe890e5c5daa29c6",
   "SHVC-1A0N-30", "PAL", {Rom16Mbit}},
  //Starwing (SNSP-FO-UKV, SPAL-FO-1)
  {"80e7ba7c756c70eedd55ca4548c1965f84f9ef01d3a5ca91a2e5465a6930c49a",
   "SNSP-1C0N5S-01", "PAL", {Rom8Mbit, Ram256KbitVolatile}},
  //Starwing Competition (SNSP-FU-UKV, SPAL-FU-0)
  {"2a25bf4c1a4fc64f9312ddf039f5b3e8949054cbaeb4f86d1ccd9ea2bb779643",
   "SHVC-1C0N", "PAL", {Rom8Mbit, Ram256KbitVolatile}},
  //Street Fighter II Turbo - Hyper Fighting (SNSP-TI-UKV, SPAL-TI-0)
  {"b8ee1b5b9deae5c84fa209815515030109cc271b645a18de882aaf1b254cda1f",
   "SHVC-BJ0N-01", "PAL", {Rom20Mbit}},
  //Striker (SNSP-KE-UKV, SPAL-KE-0)
  {"df43b3a4f511401a4d162ee6e7e3b08485533600dc44a29ee0a829b937b144d4",
   "SHVC-1A0N-20", "PAL", {Rom4Mbit}},
  //Super Aleste (SNSP-AT-UKV, SPAL-AT-0)
  {"f1a75578e6711716340bb26ea93bf05d5762bc7da21dbc19576fc65de1e885b5",
   "SHVC-1A0N-20", "PAL", {Rom8Mbit}},
  //Super Battletank 2 (SNSP-2X-UKV, SPAL-2X-0)
  {"e8b1639acd44a536f060d6d8dbcc4ef368279e3e17e1e3862a463d3ebf07ea14",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},
  //Super International Cricket (SNSP-ACIP-UKV, SPAL-ACIP-0)
  {"8bc56d4d23638ff592715e089dfd697fe7884a388c5ac95e147973bc2ff71e72",
   "SHVC-1A0N-30", "PAL", {Rom8Mbit}},
  //Super Punch-Out!! (SNSP-4Q-UKV, SPAL-4Q-0)
  {"3438e78d35634d0ed7f58cb395c77da548fb601248725a18365edaed38a565d5",
   "SHVC-1A3M-30", "PAL", {Rom16Mbit, Ram64Kbit}},
  //Terminator 2 - Judgment Day (SNSP-TP-UKV, SPAL-TP-0)
  {"d92b74678e58360db9b47a7044cedd6c57f191570a5677b1a1bf5e476f92721d",
   "SHVC-1A0N-10", "PAL", {Rom8Mbit}},
  //Theme Park (SNSP-ATQP-UKV, SPAL-ATQP-0)
  {"c0a7e27131a7d8c9ef52a5227329e6de5846c045a9da1f3f84845e3be8e4efba",
   "SHVC-1A0N-30", "PAL", {Rom8Mbit}},
  //Total Carnage (SNSP-XC-UKV, SPAL-XC-0)
  {"f899b083b29f34bee62cc022262ab4ff6aad9b16423011faff37f2c21a45fd89",
   "SHVC-1A0N-10", "PAL", {Rom8Mbit}},
  //Tuff E Nuff (SNSP-TE-UKV, SPAL-TE-0)
  {"717fe462a79c298581423c614f62e22dbf6a33e0bf75e691d96848086869418e",
   "SHVC-1A0N-20", "PAL", {Rom16Mbit}},

  //Super Nintendo (USA)

  //3 Ninjas Kick Back (SNS-A3NE-USA, SNS-A3NE-0)
  {"2ffe8828480f943056fb1ab5c3c84d48a0bf8cbe3ed7c9960b349b59adb07f3b",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //7th Saga, The (SNS-EL-USA, SNS-EL-0)
  {"4dd631433c867ba920997fd3add2c838b62e70e06e0ef55c53884b8b68b0dd27",
   "SHVC-2J3M-01", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Aaahh!!! Real Monsters (SNS-ANNE-USA, SNS-ANNE-0)
  {"ce164872c4f5814bce04cf0565edcdb5b7969ae95a3b5cd515cfb626b5cde7b3",
   "MAXI-1A0N-30", "NTSC", {Rom16Mbit}},
  //ABC Monday Night Football (SNS-N5-USA, SNS-N5-0)
  {"bb83f982961c33b81fefc1f545e18ab572d1c43cf6c241948544f05a1a71f2ba",
   "SHVC-1A3M-10", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //ACME Animation Factory (SNS-ACME-USA, SNS-ACME-0)
  {"d07e8802a6d9c777247874e05ec08fce7e0fa1bf122cc1ab9913f7d828e4072b",
   "SHVC-1A5M-11", "NTSC", {Rom8Mbit, Ram256Kbit}},
  //ActRaiser (SNS-AR-USA, SNS-AR-0)
  {"b8055844825653210d252d29a2229f9a3e7e512004e83940620173c57d8723f0",
   "SHVC-1A3B-11", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //ActRaiser 2 (SNS-A8-USA, SNS-A8-0)
  {"71bdd448a30b88725864e55594ebb67a118b1f197a3f9e5dd39dbf23399efa15",
   "SHVC-2J0N-01", "NTSC", {Rom12Mbit}},
  //Addams Family Values (SNS-VY-USA, SNS-VY-0)
  {"f59a0a8ed11ea2ba6217b1640e74bab8d8d8161a4585f5ae4a02edd7958ad9a3",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Addams Family, The (SNS-AF-USA, SNS-AF-0)
  {"e645310d2406ace85523ed91070ee7ff6aa245217267dacb158ae9fc75109692",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //Addams Family, The - Pugsley's Scavenger Hunt (SNS-AH-USA, SNS-AH-0)
  {"b6957bae7fd97ba681afbf8962fe2138e209649fd88ed9add2d5233178680aaa",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Advanced Dungeons & Dragons - Eye of the Beholder (SNS-IB-USA, SNS-IB-0)
  {"0a8cd5101f849ccd4e40d55fdc4edce914b2825b69eb76ec31cf53b59719e79e",
   "SHVC-1A5M-01", "NTSC", {Rom8Mbit, Ram256Kbit}},
  //Adventures of Batman & Robin, The (SNS-ABTE-USA, SNS-ABTE-0)
  {"8083307f3f4b7df9e5bf53d5f25877c2e548f0f677540d4ee62d60ccca3098f8",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Adventures of Dr. Franken, The (SNS-6F-USA, SNS-6F-0)
  {"ecd964ae44e61203bc8759cfc6441365bf0c6e7bae6ad2a0fd553d4c7efab71e",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Adventures of Kid Kleets, The (SNS-YK-USA, SNS-YK-0)
  {"670d898bdcf97d7ca3aab6c2dd1641f1270fcc2a070bbd3028ab413aef2b2ecc",
   "SHVC-2A0N-11", "NTSC", {Rom10Mbit}},
  //Adventures of Mighty Max, The (SNS-AMOE-USA, SNS-AMOE-0)
  {"889beb58d2a48a05a6230cabda14555cb030e2e986c0293bdf396e85af5c6798",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Adventures of Rocky and Bullwinkle and Friends, The (SNS-RZ-USA, SNS-RZ-0)
  {"b70099186d3774355ac5db370240e370c73f9ce5341f6c805cf9f771374b43ae",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Adventures of Yogi Bear (SNS-Y8-USA, SNS-Y8-0)
  {"8049175767eddbc3e21ca5b94ee23fc225f834ccfab4ded30d2e981b0ef73ab6",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Aero Fighters (SNS-AERE-USA, SNS-AERE-0)
  {"b737de81315eef8ded7cfd5df6b37aba01d9e6e14566486db7ec83eb0c1aa85e",
   "SHVC-2A0N-11", "NTSC", {Rom10Mbit}},
  //Aero the Acro-Bat (SNS-XB-USA, SNS-XB-0)
  {"18a553dafd4980cc2869180b05f9fdf6e980bf092cc683e498ec6373c9701c6e",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Aero the Acro-Bat 2 (SNS-AE2E-USA, SNS-AE2E-0)
  {"fc5df5db0a96d39d3df651f63993adf0f5cb5a6b92a36211f3a05d460d92c72d",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Aerobiz (SNS-AL-USA, SNS-AL-0)
  {"d5f0fbeed3774bbccbd769698fc4051487a0a5eb699790a8a094451595600f60",
   "SHVC-1A3B-13", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Aerobiz Supersonic (SNS-AG-USA, SNS-AG-0)
  {"6b6921d7aba9ba353e96e39c8d79d24eef1b84eb5c7fa54edaa83d2447dcd954",
   "SHVC-1A3M-21", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Air Cavalry (SNS-ACCE-USA, SNS-ACCE-0)
  {"1f5738552c51de25ffe8aa44ff396c1ab238435296f1e8f99f8cf335483c03d5",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Air Strike Patrol (SNS-4A-USA, SNS-4A-0)
  {"69c5805ad0494703e7d636d3d40d615d33e79bebef9d2cdb4a23b73d44c7b6f9",
   "SHVC-1A3M-21", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Al Unser Jr.'s Road to the Top (SNS-AUJE-USA, SNS-AUJE-0)
  {"0099bdb56e4190f81440c8c29395ecc15d78eeabfc38a93dca4773817d6f720f",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Aladdin (SNS-RJ-USA, SNS-RJ-0)
  {"aa768b8b00123717c8d49f2c6731cdbfd80ab6a54128bae7594e93f45e38a19e",
   "MAXI-1A0N-30", "NTSC", {Rom10Mbit}},
  //Alien 3 (SNS-A3-USA, SNS-A3-0)
  {"e637b8241d55ee334a3452888df5e30d72c520dbb55c498db1a984438bab3e55",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Alien vs. Predator (SNS-AP-USA, SNS-AP-0)
  {"05eb897d7696555790591c431c9d55a43ff9a1c12162443c17c5fcddfa5eb3c5",
   "SHVC-YA0N-01", "NTSC", {Rom8Mbit}},
  //American Gladiators (SNS-AA-USA, SNS-AA-0)
  {"dc9cefb4dd50dce2e9d626ac71d4a06306516cba4bc784c90e4a30fe4e7ff4ef",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //American Tail, An - Fievel Goes West (SNS-9W-USA, SNS-9W-0)
  {"6931a3eacb7ab3c2f2fb57ba7d59c6da56fe6c7d60484cebec9332e6caca3ae9",
   "SHVC-1J0N-10", "NTSC", {Rom8Mbit}},
  //Andre Agassi Tennis (SNS-7A-USA, SNS-7A-0)
  {"9abb426bac62e03e4437f5a9a8455c3000042f339125cc60ae29382ae89d8493",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Animaniacs (SNS-ANCE-USA, SNS-ANCE-0)
  {"626f1fe52b0df0f8ede23f0062cd842321c8dabf14aefdca12e526876ecf383a",
   "MJSC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Arcade's Greatest Hits - The Atari Collection 1 (SNS-AW7E-USA, SNS-AW7E-0)
  {"31569bef662bc438194726967970bf19f504101060763cbd649350362fb6ef2f",
   "MAXI-1A0N-30", "NTSC", {Rom4Mbit}},
  //Arcana (SNS-RF-USA, SNS-RF-0)
  {"aac9d6f2b8408e4bbdc83ebbba755428caf8021fefbfac7220fb4c772abd9944",
   "SHVC-1A3B-13", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Ardy Light Foot (SNS-A9-USA, SNS-A9-0)
  {"0f474dafe5a26f3dea491d18073dd490d2f1f91313a7e91086565510d38d9a09",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Arkanoid - Doh It Again! (SNS-A6-USA, SNS-A6-0)
  {"14d3ece30898587eda20c661a4a55ec595ba6352ca1f0bfc177542aa0eef0039",
   "SHVC-1A0N-30", "NTSC", {Rom4Mbit}},
  //Art of Fighting (SNS-RW-USA, SNS-RW-0)
  {"55e57c5e012583ff0fafd1aee16b3f8269ee2b34fe10f10b93ba0dde72f2b78d",
   "SHVC-1J0N-01", "NTSC", {Rom16Mbit}},
  //Axelay (SNS-AX-USA, SNS-AX-0)
  {"2431f8dc067ba27c6c3a846929f3deac6a45aa53a9a9ac20ede8ec5ca6854ea2",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //Ballz 3D (SNS-ABZE-USA, SNS-ABZE-0)
  {"a3213e40d7abbc25a5b909642433103b06d8f90500c930bf64093ade0329da78",
   "SHVC-1K0N-01", "NTSC", {Rom8Mbit, DSP1BProgram, DSP1BData, DSP1BRam, Osc7600000}},
  //Barbie Super Model (SNS-8L-USA, SNS-8L-0)
  {"865919b25a9d241c907bcda18b380e3c704f33f4997ad44559046f0f08c4968b",
   "SHVC-YA0N-01", "NTSC", {Rom8Mbit}},
  //Barkley Shut Up and Jam! (SNS-U5-USA, SNS-U5-0)
  {"fe1ad128313b2b9a47f89cf0d95d4c0cc2cb35a817ac5d915ee6c4d98d47d675",
   "SHVC-2A0N-11", "NTSC", {Rom12Mbit}},
  //Bass Masters Classic (SNS-ABAE-USA, SNS-ABAE-0)
  {"c670e16c076f6d92ba581b78769b604e79ad567c04c647dac557f45a48c3448f",
   "SHVC-2A0N-20", "NTSC", {Rom12Mbit}},
  //Bass Masters Classic - Pro Edition (SNS-A9BE-USA, SNS-A9BE-0)
  {"db1ac03cc8b7daaa812da239029bcf999b30b2afe1c03d51f7ae849a796617ea",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Bassin's Black Bass (SNS-AB2E-USA, SNS-AB2E-0)
  {"e2be173c77bd1957787be36d13334f655e14d32dad99cacb0fd5e5fc65d96fa1",
   "SHVC-1A3M-21", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Batman Forever (SNS-A3BE-USA, SNS-A3BE-0)
  {"e36aaba64be016cabc33a2dcf88913341e2edacc722e2a1ebe04eccda2a5d6e7",
   "SHVC-1J0N-20", "NTSC", {Rom24Mbit}},
  //Batman Returns (SNS-BJ-USA, SNS-BJ-0)
  {"f8d5c51f74df33edc827fbf8df7aab70160770ab0a896db6e59438ad9208cc6e",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Battle Blaze (SNS-BZ-USA, SNS-BZ-0)
  {"983022203546e031773db0d1af7552c489187954882843f13ff123f09064c1d3",
   "SHVC-YA0N-01", "NTSC", {Rom8Mbit}},
  //Battle Cars (SNS-4B-USA, SNS-4B-0)
  {"d19113964c4d268e986018e256e9358cde9a23a05e6053b54c0f2d950dcdf395",
   "SHVC-YA0N-01", "NTSC", {Rom8Mbit}},
  //Battle Clash (SNS-BT-USA, SNS-BT-0)
  {"32f42fda0667d9435a2de84c7ce7b067bcbab1164f8f6d837992ad6cfac4f8de",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //Battle Grand Prix (SNS-BG-USA, SNS-BG-0)
  {"6e436020d967d35a0f7ce43e38e83a616b70696ae7d35b37cd56601cfb3822ba",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Battletoads & Double Dragon (SNS-UL-USA, SNS-UL-0)
  {"c7f0269498d190e4fd0f6f880a148fbe3713cd3a632083bac1e5bd18f8172371",
   "MAXI-1A0N-30", "NTSC", {Rom8Mbit}},
  //Battletoads in Battlemaniacs (SNS-NX-USA, SNS-NX-0)
  {"b0dbd4d7e5689c32234e80b0c5362ef67c425ab72d6ddb49d1cb1133ef630ef7",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Bazooka Blitzkrieg (SNS-BY-USA, SNS-BY-0)
  {"0b0f991da7ce4b3c2974d6adf62191ec554db9793c5def14cdfb62b7ae28cc98",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Beauty and the Beast (SNS-EW-USA, SNS-EW-0)
  {"d7271ca08400bbf5ae165b0aaa6e8a8a1b266f72e6e0ae10aae529732a472f7c",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Beavis and Butt-Head (SNS-ABUE-USA, SNS-ABUE-0)
  {"15d4fc90cb202a9391718cd40b9f0384165aef03018ed932540e8f7c18b397dd",
   "MAXI-1A0N-30", "NTSC", {Rom12Mbit}},
  //Bebe's Kids (SNS-6B-USA, SNS-6B-0)
  {"4958eda26f2419f473449017c64121caee5e49c480ffa205422e7dd45cd23e31",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Beethoven - The Ultimate Canine Caper! (SNS-2V-USA, SNS-2V-0)
  {"4d22279e534848012e0f1595468687742ae18cabc3fe44eeef938bc3a4dd08bf",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Best of the Best - Championship Karate (SNS-BE-USA, SNS-BE-0)
  {"e4e9beaeeb3e968af772d1c4c9e4c1b4dfdba4e47c0205b458e1ab3a62a96060",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Big Sky Trooper (SNS-AB9E-USA, SNS-AB9E-0)
  {"4cb601168c91fa0608c16a8cf2f292d991c6a5615d51861dee2f9b91c8d6bb19",
   "SHVC-1A1M-20", "NTSC", {Rom8Mbit, Ram16Kbit}},
  //Biker Mice from Mars (SNS-ABME-USA, SNS-ABME-0)
  {"91ba5691dea3cdf103177ae5779110fc372fce8229cf91f263073667e7a8b5b7",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Bill Laimbeer's Combat Basketball (SNS-CB-USA, SNS-CB-0)
  {"6fa6b8a8804ff6544bdedf94339a86ba64ce0b6dbf059605abb1cd6f102d3483",
   "SHVC-1A3B-12", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //Bill Walsh College Football (SNS-7F-USA, SNS-7F-0)
  {"ec2d91e238c26a5ddf7067d104b3b3e2eaee89255377e1eb6c4df8f301300e64",
   "SHVC-1J0N-10", "NTSC", {Rom8Mbit}},
  //Bio Metal (SNS-BV-USA, SNS-BV-0)
  {"de1de85ad549a6aaf0431cceb47cbd07e1f6e81f9e16fd62575305e2c1f06240",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Blackthorne (SNS-6Z-USA, SNS-6Z-0)
  {"328c8f57e2ea371f6fd5b8a9834c56e35eb3bfe710502dd80f370739f9ccb7e1",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //BlaZeon - The Bio-Cyborg Challenge (SNS-BL-USA, SNS-BL-0)
  {"0d4e0d134396bd1c7254cdc1da356eb944ca14910b6690f484a75a9c3a8106e7",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Blues Brothers, The (SNS-B6-USA, SNS-B6-0)
  {"99f40f06fa4dbeeea4fe67d2de5b4c1bf301bedac1958ba1c239dcaf39b0a998",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //BOB (SNS-B4-USA, SNS-B4-0)
  {"9e6ebebcf14609c2a38a5f4409d0c8c859949cded70c5b6fd16fd15d9983d9d3",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Bonkers (SNS-ABNE-USA, SNS-ABNE-0)
  {"854d2492d1cb059749bb0904ca5f92a5eeec09167abf84f7cca4023b1819e4f0",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Boogerman - A Pick and Flick Adventure (SNS-AB4E-USA, SNS-AB4E-0)
  {"8f131182b286bd87f12cf4f00453336538ce690d0e1f0972ac0be98df4d48987",
   "SHVC-1J0N-20", "NTSC", {Rom24Mbit}},
  //Boxing Legends of the Ring (SNS-LL-USA, SNS-LL-0)
  {"e67940a2106c1507f3a8d38790f263bbbf814578ebf3dbc4e3eb6007d310793c",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Brain Lord (SNS-3B-USA, SNS-3B-0)
  {"f4666355e7fea434843dc6d5119673bd6c23e69b884aac0b382ff036997e52b5",
   "SHVC-2J3M-11", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Brainies, The (SNS-B7-USA, SNS-B7-0)
  {"9885ca148d32c4df6230642bcfa153f7e51b9559415042a831db14d07b3e6c3d",
   "SHVC-1A0N-30", "NTSC", {Rom4Mbit}},
  //Bram Stoker's Dracula (SNS-5D-USA, SNS-5D-0)
  {"bbde8b46c7262f9d4a5b3926a00850cb00b4f7711f6421f0adf4e2b0c847a5d6",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Brandish (SNS-QF-USA, SNS-QF-0)
  {"130a74e76369b0ec4d6378a014550921433f1ae1ac1dddffb51f77c9f21a818f",
   "SHVC-2J5M-01", "NTSC", {Rom12Mbit, Ram256Kbit}},
  //Brawl Brothers (SNS-RE-USA, SNS-RE-0)
  {"044b61613ed66eae08abd5fa5dcd13b24aab11a942e3309cdff624d198c47440",
   "SHVC-2A0N-10", "NTSC", {Rom12Mbit}},
  //BreakThru! (SNS-ABXE-USA, SNS-ABXE-0)
  {"aad8c9be1b7a9662256b0c3d76f5b7a273bcd497aa838232d307e9f2e80cf699",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Breath of Fire (SNS-BF-USA, SNS-BF-0)
  {"cbc496a7879ba78f32c51c3df4ba1a1a42f17d78d48a39ea9c709d1ad18cb8df",
   "SHVC-2A3M-11", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Breath of Fire II (SNS-AF2E-USA, SNS-AF2E-0)
  {"fede9d4aec8c35ed11e2868c3c517bce53ee3e6af724085c92500e99e43e63de",
   "SHVC-1J3M-20", "NTSC", {Rom24Mbit, Ram64Kbit}},
  //Brett Hull Hockey (SNS-5Y-USA, SNS-5Y-0)
  {"99450b45ccc70a1ed387f968c8f863a3c7f6a4b86809e841c25a71e1e904ac61",
   "SHVC-2A0N-01", "NTSC", {Rom16Mbit}},
  //Brett Hull Hockey '95 (SNS-ABHE-USA, SNS-ABHE-0)
  {"a427db4860cb5140935f263ba872fe14949c3548db644fed46b2edf3dff3d4a8",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Bronkie the Bronchiasaurus (SNS-AB6E-USA, SNS-AB6E-0)
  {"f2bc4cb460dfc5d5288065a2f529190b72e69d4e02634246086244c20f30521c",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Brunswick World Tournament of Champions (SNS-AWUE-USA, SNS-AWUE-0)
  {"ee00c57ddfa9b967d1857acb518df039ba73055bdebe78db014de0f5da262fd9",
   "SHVC-1J0N-20", "NTSC", {Rom16Mbit}},
  //Brutal - Paws of Fury (SNS-ABLE-USA, SNS-ABLE-0)
  {"9e3ad5e521e759a2e2260ea8072eb3314b6fcf67a3b7247357a5de9bcb24eeaa",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Bubsy II (SNS-ABBE-USA, SNS-ABBE-0)
  {"2357d344af77d25dda030520ce203045fd9060f83e3b9609a228dba859d9017b",
   "SHVC-1J0N-10", "NTSC", {Rom16Mbit}},
  //Bubsy in Claws Encounters of the Furred Kind (SNS-UY-USA, SNS-UY-0)
  {"811cbc3287c0959e8eb242e817684d36de664ebebc5873a1fa9958693857c438",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Bugs Bunny - Rabbit Rampage (SNS-R7-USA, SNS-R7-0)
  {"49020695a017acc3dfadea97a60e28609e583571f69c5abeb3c6b1c2db8113fa",
   "SHVC-2A0N-11", "NTSC", {Rom12Mbit}},
  //Bulls vs. Blazers and the NBA Playoffs (SNS-BU-USA, SNS-BU-0)
  {"ba4f31353e0e1233b574391ad97a80901d7de212e2c55d7be2af11a9a57c8225",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Bulls vs. Blazers and the NBA Playoffs (SNS-BU-USA, SNS-BU-1)
  {"d8b3d9267470adb8ef2d197ade44476e504c0823f8fe9d2cf2883a03aa75bd49",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Bust-a-Move (SNS-AYKE-USA, SNS-AYKE-0)
  {"d6f6c30732dae8d00cd83628c3156acbdf26f99df701f779522e21de74dae5fe",
   "SHVC-1A0N-30", "NTSC", {Rom4Mbit}},
  //Cacoma Knight in Bizyland (SNS-CC-USA, SNS-CC-0)
  {"a8294d449bbb8370816efe0374704e8af20dbbde9c19afe969d898528bc293d0",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Cal Ripken Jr. Baseball (SNS-CJ-USA, SNS-CJ-0)
  {"75993076c8773e7c7d555ef290be10590def40ca7b83307b8dc86556b04a6565",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //California Games II (SNS-C2-USA, SNS-C2-0)
  {"19f4a1f08aa55ff3cc8ff7ae60ffe03f0e436e8d8901455f1311f2276497a492",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Cannondale Cup (SNS-ASCE-USA, SNS-ASCE-0)
  {"6cdec3cb9c91aa23feb13005f874bda580c2f548302874491a31951031c9dbbd",
   "SHVC-2A1M-01", "NTSC", {Rom12Mbit, Ram16Kbit}},
  //Capcom's MVP Football (SNS-NL-USA, SNS-NL-0)
  {"9590110a990e90f525d5c8d70fc2a3da10879378003173b6761afb8bf042ee0d",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Capcom's Soccer Shootout (SNS-JL-USA, SNS-JL-0)
  {"fd5761f9dd1f2b87ad11df6085046d0dfcdc3a79139263e47b0cff707966ba51",
   "SHVC-2A0N-11", "NTSC", {Rom12Mbit}},
  //Captain America and The Avengers (SNS-6A-USA, SNS-6A-0)
  {"2a117951adcfbc4298763673a834d502c3f7a3964db1e59650f113c07bb831fb",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Captain Commando (SNS-QM-USA, SNS-QM-0)
  {"d9b7f9356be0780f0037093a86ef8450f15e569cbd3680073d1cd345dfadb709",
   "SHVC-1J0N-20", "NTSC", {Rom16Mbit}},
  //Captain Novolin (SNS-CP-USA, SNS-CP-0)
  {"8784614896e2b3e8d98c8166613ca5d2329643795a4dc107791c58c6c51e1268",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Carrier Aces (SNS-ACAE-USA, SNS-ACAE-0)
  {"ee5fc27dd19a2ecb3c3c7c73d558a18ffd5ff365710c18b88150e277f08d587e",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Casper (SNS-AXCE-USA, SNS-AXCE-0)
  {"b9b982cd8f91c51089d49b550f11882b1ee785ebddcb7355cfc465916d61a042",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Castlevania - Dracula X (SNS-ADZE-USA, SNS-ADZE-0)
  {"367725a149a471411e4f72ad77603b61fb101c9cab4521be5647e13708cc97ba",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Champions World Class Soccer (SNS-8W-USA, SNS-8W-0)
  {"32008c429eafe7eb59aff7a89f77e1a267f02f9061ff8830ade7b99081e27f7c",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Championship Pool (SNS-5P-USA, SNS-5P-0)
  {"e6c4f468b39f2dea3436b63758db8ac9b29731357b982ec373334a36f202623f",
   "MAXI-1A0N-30", "NTSC", {Rom8Mbit}},
  //Championship Soccer '94 (SNS-67-USA, SNS-67-0)
  {"fdd763dffc6fb38975d4c6d6e3123f9738122781b7d13e1fc7f9820464cbaeb5",
   "SHVC-1A3M-20", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //Chavez (SNS-ZV-USA, SNS-ZV-0)
  {"aa69d4e19c2eb206fe88eba65994c830256c220e5506f59824aefa0a75dd44d5",
   "SHVC-1A1M-01", "NTSC", {Rom4Mbit, Ram16Kbit}},
  //Chavez II (SNS-AC2E-USA, SNS-AC2E-0)
  {"39de64101cf7f25863ce55e03a27d13422ea572ee996746578b5936fea80228b",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Chessmaster, The (SNS-CH-USA, SNS-CH-0)
  {"ee0e51d922d1cf8abe3dfc6b0d84a988a6635dc96b2a96962007c41aaa542774",
   "SHVC-1A0N-01", "NTSC", {Rom4Mbit}},
  //Chester Cheetah - Too Cool to Fool (SNS-CE-USA, SNS-CE-0)
  {"c7e7df8932bf0056aa530f3dc3c913c1171a359af4c197094c2b972946dc6051",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Chester Cheetah - Wild, Wild Quest (SNS-7C-USA, SNS-7C-0)
  {"21a2aa488cb8140ca318f7d1f513103d14e758181aa336a594097d32ba0a7587",
   "SHVC-2A0N-11", "NTSC", {Rom10Mbit}},
  //Choplifter III (SNS-3C-USA, SNS-3C-0)
  {"9a064b67f522b75b82d0857519c0e33b4dbbe494c2ef79a44fdc913d605d0b26",
   "SHVC-1A0N-30", "NTSC", {Rom4Mbit}},
  //Chrono Trigger (SNS-ACTE-USA, SNS-ACTE-0)
  {"06d1c2b06b716052c5596aaa0c2e5632a027fee1a9a28439e509f813c30829a9",
   "SHVC-1J3M-20", "NTSC", {Rom32Mbit, Ram64Kbit}},
  //Chuck Rock (SNS-CK-USA, SNS-CK-0)
  {"63ab79e86ea13e2cf9bb67aec971febb68450db9865b00b5f412610653822393",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Clay Fighter (SNS-8C-USA, SNS-8C-0)
  {"8b7525b2aa30cbea9e3deee601dd26e0100b8169c1948f19866be15cae0ac00d",
   "SHVC-1J0N-01", "NTSC", {Rom16Mbit}},
  //Clay Fighter - Tournament Edition (SNS-7E-USA, SNS-7E-0)
  {"ea52b39a8e1ea15bfad6b92883c9a5fe744cecd7c0e175aa3bd40280cf7a966e",
   "SHVC-BJ0N-01", "NTSC", {Rom24Mbit}},
  //Clay Fighter 2 - Judgment Clay (SNS-ACZE-USA, SNS-ACZE-0)
  {"2d40c86bc19d85555bf2672acf515b04dbf56a6a59b29ad503e672310b0fae3b",
   "SHVC-BJ0N-20", "NTSC", {Rom24Mbit}},
  //Claymates (SNS-Y5-USA, SNS-Y5-0)
  {"6d9cd7f0cda3c0a82ed3f6a92cbbba4fe8365438e0a7867ad1cae2044d1738eb",
   "SHVC-1J0N-10", "NTSC", {Rom8Mbit}},
  //Cliffhanger (SNS-6C-USA, SNS-6C-0)
  {"e5980b990605a9c91fa89101c440b2ec9993329296ba09a9538042d724a080fb",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Clue (SNS-CL-USA, SNS-CL-0)
  {"03f6c69aef92d36b5ea25a6023368da0e1da9fa160e8316ebd533d4f358ffacf",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //College Football USA '97 (SNS-AC7E-USA, SNS-AC7E-0)
  {"5536cea2da39f2572abe3b0fcf71f8fcd981376b470b174969772aae4a7a1845",
   "SHVC-1A3M-30", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //College Slam (SNS-ANYE-USA, SNS-ANYE-0)
  {"b0be35a0d5e500f4fffca5f2940e0ec52c81ce99dacd773c3ca9cf92f592d943",
   "SHVC-1A3M-30", "NTSC", {Rom24Mbit, Ram64Kbit}},
  //Combatribes, The (SNS-CR-USA, SNS-CR-0)
  {"c88a882ad72dfa07a9b1eb8a2183aa10057d60877a02edf90cf2cd8c78abe65e",
   "SHVC-2A0N-01", "NTSC", {Rom12Mbit}},
  //Congo's Caper (SNS-J2-USA, SNS-J2-0)
  {"26e09f5bc2bde28d57aeca0bf5be7f7fb8e3b3887af975bcbf2e6f29b07df56f",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Contra III - The Alien Wars (SNS-CS-USA, SNS-CS-0)
  {"a93ea87fc835c530b5135c5294433d15eef6dbf656144b387e89ac19cf864996",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Cool Spot (SNS-C8-USA, SNS-C8-0)
  {"c7d622391f7699fb0dc6367e141c894e700cc9bd8abca69f36785e7bc2f42a49",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Cool World (SNS-CD-USA, SNS-CD-0)
  {"9674cc269d89a52d1719a487b44acf004fb777cbd58d76b19a2cd25749728215",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //CutThroat Island (SNS-AC8E-USA, SNS-AC8E-0)
  {"7c722f9941957630467c1784d0eb3f92fbfc0a2a1da3c8f5c27f593eca2a5a04",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Cyber Spin (SNS-CF-USA, SNS-CF-0)
  {"c4ae2797fac2586b8640064be6398f2b4f2b3158a07f26c66912b29f7fd197de",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Cybernator (SNS-AV-USA, SNS-AV-0)
  {"ad31b94ce928ecff605e2b89082154671691509e95d38370ed381437f2c36698",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //D-Force (SNS-DF-USA, SNS-DF-0)
  {"337e643d3e63915de06429992f306e8d2b73aed6849b795f9c855c2d03c18180",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //Daffy Duck - The Marvin Missions (SNS-YF-USA, SNS-YF-0)
  {"4068add412571bd85adac32dff9835e4a4886077d752adb104fee3908e42b7ef",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Darius Twin (SNS-DT-USA, SNS-DT-0)
  {"ceb470157576eac3b8b8c16e8ab6b59672409681ffb4232e4ec39dd0cb37ef91",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //David Crane's Amazing Tennis (SNS-ZT-USA, SNS-ZT-0)
  {"e6efb6361af04963f22c772f879a466543f56b3b6a084204fef2dcb4659d82d9",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Death and Return of Superman, The (SNS-9D-USA, SNS-9D-0)
  {"300c1937e4b68108302e9b0f49974d1ec6b6c45dd8da69dddc19443f9562ecf4",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Demolition Man (SNS-AD6E-USA, SNS-AD6E-0)
  {"752d24fab240f4dd1dfbfea5ec83438998316806ad44488bf8c84430ca5a2cd0",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Demon's Crest (SNS-3Z-USA, SNS-3Z-0)
  {"18d40a807d5f88c5b6a1ad849eec7e0f189225d9a1586037c850f6680b5844de",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Dennis the Menace (SNS-4D-USA, SNS-4D-0)
  {"a362033d0d7e754d79202b255679186ad799b9e784719614b913ec8c9857ae33",
   "SHVC-YA0N-01", "NTSC", {Rom8Mbit}},
  //Desert Strike - Return to the Gulf (SNS-RG-USA, SNS-RG-0)
  {"606abf536440173ae36466db360c7db6b474beb7a105c8a62bc74a54cbe1c38b",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Dig & Spike Volleyball (SNS-VH-USA, SNS-VH-0)
  {"9c4721339a197185d61e0697ea0149db143a27ddb2f57ebd398f18bcf4d7724b",
   "SHVC-1A3M-20", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //DinoCity (SNS-DW-USA, SNS-DW-0)
  {"7dbfc44d28a46e6d399628e43086aa9fd0b2abeda4c108751a5ad91c102c3aaf",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //Dirt Trax FX (SNS-AF9E-USA, SNS-AF9E-0)
  {"c5474de3592e2a99aac0e5511516658f9f0b50167c754a018409842ec35bcd45",
   "SHVC-1CA0N6S-01", "NTSC", {Rom4Mbit, Ram512KbitVolatile, Osc21440000}},
  //Donkey Kong Country (SNS-8X-USA, SNS-8X-0)
  {"fa8cacf5bbfc39ee6bbaa557adf89133d60d42f6cf9e1db30d5a36a469f74d15",
   "SHVC-1J1M-11", "NTSC", {Rom32Mbit, Ram16Kbit}},
  //Donkey Kong Country (SNS-8X-USA, SNS-8X-1)
  {"df2644d435330192a13768cc1f79c5aa3084a64217a5250c6dd4ffdbe2175be4",
   "SHVC-1J1M-11", "NTSC", {Rom32Mbit, Ram16Kbit}},
  //Donkey Kong Country (SNS-8X-USA, SNS-8X-2)
  {"628147468c3539283197f58f03b94df49758a332831857481ea9cc31645f0527",
   "SHVC-1J1M-20", "NTSC", {Rom32Mbit, Ram16Kbit}},
  //Donkey Kong Country - Competition Cartridge (SNS-8E-USA, SNS-8E-0)
  {"07ff03fa8c8e31d2f8277ef2a9785022edebf7f79b694c66a00c66d8e563bce5",
   "SHVC-1J1M-20", "NTSC", {Rom32Mbit, Ram16Kbit}},
  //Donkey Kong Country 2 - Diddy's Kong Quest (SNS-ADNE-USA, SNS-ADNE-0)
  {"35421a9af9dd011b40b91f792192af9f99c93201d8d394026bdfb42cbf2d8633",
   "SHVC-1J1M-20", "NTSC", {Rom32Mbit, Ram16Kbit}},
  //Donkey Kong Country 2 - Diddy's Kong Quest (SNS-ADNE-USA, SNS-ADNE-1)
  {"b79c2bb86f6fc76e1fc61c62fc16d51c664c381e58bc2933be643bbc4d8b610c",
   "SHVC-BJ1M-20", "NTSC", {Rom32Mbit, Ram16Kbit}},
  //Donkey Kong Country 3 - Dixie Kong's Double Trouble (SNS-A3CE-USA, SNS-A3CE-0)
  {"2277a2d8dddb01fe5cb0ae9a0fa225d42b3a11adccaeafa18e3c339b3794a32b",
   "SHVC-1J1M-20", "NTSC", {Rom32Mbit, Ram16Kbit}},
  //Doom (SNS-AD8E-USA, SNS-AD8E-0)
  {"d45e26eb10c323ecd480e5f2326b223e29264c3adde67f48f0d2791128e519e8",
   "SHVC-1CB0N7S-01", "NTSC", {Rom16Mbit, Ram512KbitVolatile, Osc21440000}},
  //Doomsday Warrior (SNS-DM-USA, SNS-DM-0)
  {"bb915b286b33842e39e9022366169233a4041515c7ecc60ac428420b28e48dd5",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Double Dragon V - The Shadow Falls (SNS-5E-USA, SNS-5E-0)
  {"b32aa9cbf8f6baacc84f6418fa6fbc33b9ce71458fecc91275aafdbf6f743a99",
   "SHVC-BJ0N-01", "NTSC", {Rom24Mbit}},
  //Dragon - The Bruce Lee Story (SNS-AD5E-USA, SNS-AD5E-0)
  {"d98d7da1e7636e067563e2e480d7dfbc013b7e9bdf1329fd61c5cacac0293e1d",
   "SHVC-1J0N-20", "NTSC", {Rom16Mbit}},
  //Dragon View (SNS-ADVE-USA, SNS-ADVE-0)
  {"a3b1cae3fe55fe52c035ab122e7f850640b0935524496d45b1915ca3c8a934f4",
   "SHVC-1A3M-21", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Dragon's Lair (SNS-DI-USA, SNS-DI-0)
  {"49a1f9f5e6084b3daa1b13ab5a37ebe8bd3cf20e1c7429fbf722298092893e81",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Drakkhen (SNS-DK-USA, SNS-DK-0)
  {"74910ce01d19d25cb97a243a51f21c3d522f02fb116682f60440da3292bb14f7",
   "SHVC-1A3B-11", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Dream TV (SNS-VE-USA, SNS-VE-0)
  {"1a79d51a2ad7dd4848205a07ff8e5d873b155dc420de5e52158c9bab935e05c3",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Dungeon Master (SNS-V2-USA, SNS-V2-0)
  {"03d25227fb88899d0f3234c4a3f76f1dbe8d582cb6429454fd6f1c4cf14d5c6e",
   "SHVC-1B5B-02", "NTSC", {Rom8Mbit, Ram256Kbit, DSP2Program, DSP2Data, DSP2Ram, Osc7600000}},
  //Earth Defense Force (SNS-ED-USA, SNS-ED-0)
  {"0408e3d9f2259044344a3bfbd7a7ca3c3427f82108fbecd6e5c4c41e80cd303b",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //EarthBound (SNS-MB-USA, SNS-MB-0)
  {"a8fe2226728002786d68c27ddddf0b90a894db52e4dfe268fdf72a68cae5f02e",
   "SHVC-1J3M-20", "NTSC", {Rom24Mbit, Ram64Kbit}},
  //Earthworm Jim (SNS-AEJE-USA, SNS-AEJE-0)
  {"4579e437279f79eedd6b9cf648a814df2ab2c83d937a1bcec1578d28965fb9a0",
   "SHVC-BJ0N-01", "NTSC", {Rom24Mbit}},
  //Earthworm Jim 2 (SNS-A2EE-USA, SNS-A2EE-0)
  {"10eadaab168707829418702386e1bcedd2619d9bbefc37cf31c4118313bcf6de",
   "MJSC-1J0N-20", "NTSC", {Rom24Mbit}},
  //Eek! The Cat (SNS-E7-USA, SNS-E7-0)
  {"5d658b63d35e2e0baf48ae3bb04ea5e1553855b34bb39fc2c7ca41fbd3894d52",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Elite Soccer (SNS-L7-USA, SNS-L7-0)
  {"b296054effb1948039635044bc905fdf8ff53e7a73038fd5d8436a913ea5ad8a",
   "SHVC-1J0N-10", "NTSC", {Rom8Mbit}},
  //Emmitt Smith Football (SNS-AESE-USA, SNS-AESE-0)
  {"f14e30ee452ec930a6d08094094b287d0c40c8108f2017c418015242987649b3",
   "SHVC-1A3M-30", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Equinox (SNS-EX-USA, SNS-EX-0)
  {"cfd666f0bbabec59613d9fe189db7d0a060a78047bc084c0c365840769047bf2",
   "SHVC-1A3M-20", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //ESPN Baseball Tonight (SNS-EV-USA, SNS-EV-0)
  {"c702c3860e9dffdaa1917d013ecbcefdd2c47f89726992f7f810d879772dcc4d",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //ESPN National Hockey Night (SNS-AEHE-USA, SNS-AEHE-0)
  {"3326061160ad12c7aef5176544ec1c8ef2f534a51960ca882dbc7fcb9b1a7384",
   "SHVC-1A3M-21", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //ESPN Speed World (SNS-ASWE-USA, SNS-ASWE-0)
  {"7b2fdab972e393395f5379d7fb13e40464db152f6acf58b2d2a6a18f81cefecb",
   "SHVC-1A3M-21", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //ESPN Sunday Night NFL (SNS-ASNE-USA, SNS-ASNE-0)
  {"faf595b4671f005fa9367ba3fcd30dbff371bc7a9ca8bbfbc0ebfcc5826b60f8",
   "SHVC-1A3M-21", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //EVO - Search for Eden (SNS-46-USA, SNS-46-0)
  {"8481e47381bd98c27b9782b5727a5d5f0976fbb3aa3df25c2c42aa37e0586815",
   "SHVC-2A3M-01#A", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Exertainment Mountain Bike Rally (SNS-9X-USA, SNS-9X-0)
  {"f2455253db316b6ccd0c5c686d1f1e2d94cd5e37534e70a3a07a409120d58df6",
   "SHVC-1A1M-11", "NTSC", {Rom16Mbit, Ram16Kbit}},
  //Exertainment Mountain Bike Rally + Speed Racer (SNS-ALFE-USA, SNS-ALFE-0)
  {"a0521f50b0d0bff6666bfb712498476eb8d5974ef38caf157e2f67cbce5475bb",
   "SHVC-1A3M-30", "NTSC", {Rom32Mbit, Ram64Kbit}},
  //Extra Innings (SNS-GL-USA, SNS-GL-0)
  {"1576066e0cb771a91caf79e7d4f6dc00eb0daa47f0786f1604b32537429a7f45",
   "SHVC-1A3B-12", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //F-Zero (SNS-FZ-USA, SNS-FZ-0)
  {"bf16c3c867c58e2ab061c70de9295b6930d63f29f81cc986f5ecae03e0ad18d2",
   "SHVC-1A1B-04", "NTSC", {Rom4Mbit, Ram16Kbit}},
  //F1 Pole Position (SNS-6P-USA, SNS-6P-0)
  {"55c33efb514568c9946c4b866c160ed190fe436faee265ee2fb107f7fe94d524",
   "SHVC-1A1M-01", "NTSC", {Rom8Mbit, Ram16Kbit}},
  //F1 Race of Champions (SNS-EH-USA, SNS-EH-0)
  {"1d38e3af9e3a6409e93f4705b68c42558f558c68f3e83ef2a40e46cf560b26cc",
   "SHVC-1A3B-13", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //F1 Race of Champions II (SNS-E2-USA, SNS-E2-0)
  {"3ae7bfd38a3dc273f4d387af3b15621beefebf5056731af06e3822f5e57db5c5",
   "SHVC-1DS0B-20", "NTSC", {Rom8Mbit, ST010Program, ST010Data, ST010Ram, Osc11000000}},
  //Faceball 2000 (SNS-2F-USA, SNS-2F-0)
  {"d689392884df91c2bb84b1411a96f3919b6c9cc8a583dff901a98f0d86d31c30",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //Family Dog (SNS-D8-USA, SNS-D8-0)
  {"2891f1eab285133364ecc379a5c9e1d0026d60f425f1a458d149014f386cfa50",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Family Feud (SNS-FN-USA, SNS-FN-0)
  {"4f43ce12e1d8cd195468d7048494ad2930721e5bf9e69bfd86eeee707ffc634b",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Family Feud (SNS-FN-USA, SNS-FN-1)
  {"d5c651d726dd957b80d03ab6fdbed4cdd26a3cccf5ec9d91af67251b3ec26a3c",
   "MAXI-1A0N-30", "NTSC", {Rom4Mbit}},
  //Fatal Fury (SNS-GN-USA, SNS-GN-0)
  {"c92f389d25870aada3002775838ec9f69a988120c0238af885fd08d46bd94930",
   "SHVC-2A0N-01", "NTSC", {Rom12Mbit}},
  //Fatal Fury 2 (SNS-DJ-USA, SNS-DJ-0)
  {"a0c554d46034caef231c36dd6849828ca39703678fb7fdd15a11f292b93bcd6b",
   "SHVC-BJ0N-01", "NTSC", {Rom20Mbit}},
  //Fatal Fury Special (SNS-3R-USA, SNS-3R-0)
  {"410e90db3d38507ccc85ad3bca6b27a080123fd5160e82b5de4d914d4b6d6e61",
   "SHVC-1J0N-20", "NTSC", {Rom32Mbit}},
  //FIFA International Soccer (SNS-84-USA, SNS-84-0)
  {"1f454f2ce16fb96ba0b950ceaa098fe6eabed9e4a0e512252debad8fa6bc5ef5",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //FIFA Soccer '96 (SNS-A6SE-USA, SNS-A6SE-0)
  {"26ff143c2f1a4a16ca838cc4b5555e39bbe7208515dca8f1c4b1a00dec61cf09",
   "SHVC-1A3M-30", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //FIFA Soccer '97 (SNS-A7IE-USA, SNS-A7IE-0)
  {"c514f855ad377242582952eee95513a2152ebbf6bb5b06bdf9f031fc5ac748ab",
   "EA-1A3M-30", "NTSC", {Rom15Mbit, Ram64Kbit}},
  //Fighter's History (SNS-YH-USA, SNS-YH-1)
  {"b9594d588816ae570ea5fea14577ed47de4db9ac9a40a116c84e0ad7a2ce58f8",
   "SHVC-BJ0N-01", "NTSC", {Rom20Mbit}},
  //Final Fantasy - Mystic Quest (SNS-MQ-USA, SNS-MQ-0)
  {"6151389f33ce2e53db3cd99592440c0020f5f4668f581ce3bd615bc92077f255",
   "SHVC-1A3B-13", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //Final Fantasy II (SNS-F4-USA, SNS-F4-0)
  {"680535dc1c4196c53b40dc9c2c9bc159a77802ab8d4b474bef5dc0281c15ad06",
   "SHVC-1A3B-12", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Final Fantasy III (SNS-F6-USA, SNS-F6-0)
  {"0f51b4fca41b7fd509e4b8f9d543151f68efa5e97b08493e4b2a0c06f5d8d5e2",
   "SHVC-BJ3M-10", "NTSC", {Rom24Mbit, Ram64Kbit}},
  //Final Fight (SNS-FT-USA, SNS-FT-0)
  {"60cca2592d0756b8c4c7a0a254fafa5ac47aa752521fd1f77dcbf4b6ee1bee90",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //Final Fight 2 (SNS-F2-USA, SNS-F2-0)
  {"744d1a16c3f99970283597ae8f43b7c3621c5f995c4566ef24b8d70b0692007b",
   "SHVC-2A0N-01", "NTSC", {Rom10Mbit}},
  //Final Fight 3 (SNS-AFZE-USA, SNS-AFZE-0)
  {"f9dac709b2c2859f828103a0dd980716817e2bde3b9d7e2fdea36e9bb9bed7f2",
   "SHVC-1J0N-20", "NTSC", {Rom24Mbit}},
  //Final Fight Guy (SNS-FY-USA, SNS-FY-0)
  {"8c47f9dc79748c0ae6c648f8480614d22eaefade065612ad1fe749fc3db4d1bc",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Firepower 2000 (SNS-FW-USA, SNS-FW-0)
  {"003dba0193acc5336840307194643ca3b1f848dcfc77580b4e17c605105b27f5",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Firestriker (SNS-3S-USA, SNS-3S-0)
  {"6f32355bef68d4ad58822f50074b46bcc9a68357cd2c6a5470c96bf5344f84d8",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //First Samurai (SNS-FK-USA, SNS-FK-0)
  {"4c1354337efa788169387458fa6bdbcf4be0c98369920af2bd876ad98d29070f",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Flashback - The Quest for Identity (SNS-5F-USA, SNS-5F-0)
  {"064a880a8dfcf576f74ae8a17c3ec7b0a27e8cb0300a5e5959452fcc30422f14",
   "SHVC-1J0N-10", "NTSC", {Rom16Mbit}},
  //Flintstones, The (SNS-AFNE-USA, SNS-AFNE-0)
  {"ff09d72d6241b331dc429d1cf27c04c26546f23312a22c7a14e6a4bf41ed1069",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Flintstones, The - The Treasure of Sierra Madrock (SNS-9F-USA, SNS-9F-0)
  {"3d5bbc06e7e9797d937c803610c40b262c14c3f0a39e8048dd6b0b052a040fc1",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Football Fury (SNS-UF-USA, SNS-UF-0)
  {"40b55ee44bc6f1c83daac3e1806dcf7ecd5b35280cdb6a63c7a5e52fbd2115e6",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Foreman For Real (SNS-AFEE-USA, SNS-AFEE-0)
  {"bc6b0344a434644c391ac69a53c7720c51e2d3c5c082b8d78598ae4df100c464",
   "SHVC-1A0N-30", "NTSC", {Rom24Mbit}},
  //Frank Thomas' Big Hurt Baseball (SNS-AFKE-USA, SNS-AFKE-0)
  {"ba93721bdb0f19506e722bc580d0b4dad6e8648dddbc52e3ce45dd75ea165f72",
   "SHVC-1A3M-30", "NTSC", {Rom24Mbit, Ram64Kbit}},
  //Frantic Flea (SNS-AF8E-USA, SNS-AF8E-0)
  {"25b380f529f5a9295df7c0adcc5213d67f131f552d078a3d8f545f988047c90a",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Frogger (SNS-AF7E-USA, SNS-AF7E-0)
  {"1ce72767795f41049a1f4d2829e837a8885eb91e1c14faf1ca62d05839ebe3c9",
   "MAXI-1A0N-30", "NTSC", {Rom4Mbit}},
  //Full Throttle - All-American Racing (SNS-AFTE-USA, SNS-AFTE-0)
  {"3db8a496a49d47b1ac2a893feaf682722765b2cde63c22af3aa68212dcfa975f",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Fun & Games (SNS-7N-USA, SNS-7N-0)
  {"dcceb5be536c9b91bf34f65e7fcec4b55a78af0192323cf86f3b9555072037ee",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Gemfire (SNS-RL-USA, SNS-RL-0)
  {"78e2b8210d8dd8776ee23153eb3dce2cbf7d8ddc3e8a5d25b580428f59d98bdb",
   "SHVC-1A3B-13", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Genghis Khan II - Clan of the Gray Wolf (SNS-6G-USA, SNS-6G-0)
  {"05e9404bfe0689e484a34991f22712c9da718cf000b0f748378af5758b654a3d",
   "SHVC-1J3B-01", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //George Foreman's KO Boxing (SNS-GK-USA, SNS-GK-0)
  {"fc993c122079b94ebc9b9452b46a55d5ddcd3715a4b97af795222b264827e90f",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Ghoul Patrol (SNS-AGJE-USA, SNS-AGJE-0)
  {"a4ceb31b82ea532e6eb640fa2eda61625758e72251efa5f0ae9a984f4a98a8a0",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Goal! (SNS-SU-USA, SNS-SU-0)
  {"feff03cfa195512ad87dc876012d70520cf192e2874c518b6dbdf3d876ea60c4",
   "SHVC-1A3B-13", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Gods (SNS-GZ-USA, SNS-GZ-0)
  {"8796ca4de3aeffd3a494fe28e7d7e2aeb220ca652b43684f29e2cc94f02c20c4",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Goof Troop (SNS-G6-USA, SNS-G6-0)
  {"2bb368c47189ce813ad716eef16c01cd47685cb98e2c1cb35fa6f0173c97dd7c",
   "MAXI-1A0N-30", "NTSC", {Rom4Mbit}},
  //GP-1 (SNS-G7-USA, SNS-G7-0)
  {"342ddf438aec3f0696de8f2cd74bb7f48a956f488f1246eeccaff5ef246ca50b",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //GP-1 - Part II (SNS-AGRE-USA, SNS-AGRE-0)
  {"2e478569949c3935529c956448947ef90bae64abaf3d523bd89e7f4cf5e83702",
   "SHVC-2J0N-11", "NTSC", {Rom12Mbit}},
  //Gradius III (SNS-G3-USA, SNS-G3-0)
  {"93da752a0c76167d0907efa832367e5d14aab8e835b864f345c386071a9af718",
   "SHVC-1A0N-01", "NTSC", {Rom4Mbit}},
  //Great Circus Mystery, The - Starring Micky & Minnie (SNS-4C-USA, SNS-4C-0)
  {"b5492aea296ee4bfcd2c677fbec5153fd4c4db758c835b372ef750cf2399649b",
   "SHVC-2J0N-11", "NTSC", {Rom12Mbit}},
  //Great Waldo Search, The (SNS-GW-USA, SNS-GW-0)
  {"3ab1ca181000f10cb7c2ae8dc9fafeecd5d77314ee92960e26dff0d6a1fd11ee",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //GunForce (SNS-GU-USA, SNS-GU-0)
  {"f921297c361f16ad3f1257e91829638fc795f9323172015d7237ed648c8f7515",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Hagane (SNS-AHGE-USA, SNS-AHGE-0)
  {"5a6deb5617e86a9f4b981031e939510e30c5c8ad047f5f012e40442113fd28c2",
   "SHVC-1J0N-20", "NTSC", {Rom16Mbit}},
  //Hal's Hole in One Golf (SNS-JO-USA, SNS-JO-0)
  {"de1cf1512e48473b03adb87b7504f394e8b330b346bac24044f833d83609799a",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //Hammer Lock Wrestling (SNS-LJ-USA, SNS-LJ-0)
  {"21cd6d749674c55342f5f1a895642d4b58b9bd7eb211f5df3a35dc6c2f5d4501",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Hard Ball III (SNS-3Y-USA, SNS-3Y-0)
  {"4fb9b010e4b1dc166ab7995a6f9491114063b68aac344004b1edfc555951d959",
   "SHVC-1J0N-10", "NTSC", {Rom16Mbit}},
  //Harley's Humongous Adventure (SNS-HV-USA, SNS-HV-0)
  {"6e2a02a8944c19db3da76d2646f232fbe3ed039bc7d44cc03910814fa77a7acf",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Harvest Moon (SNS-AYWE-USA, SNS-AYWE-0)
  {"73a3aa87ddd5ce5df5ba51292316f42b6e128280179b0a1b11b4dcddc17d4163",
   "SHVC-1A3M-30", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Head-On Soccer (SNS-AVSE-USA, SNS-AVSE-0)
  {"9ff6bbcce7dc1f3bded96860a86698cab161d13ee167c57b5b114ac646eea0ea",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Hit the Ice (SNS-HC-USA, SNS-HC-0)
  {"fa418618787145291201b3d9247048b2d7dfba37f6556dcb1d40db499124dd60",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Home Alone (SNS-HA-USA, SNS-HA-0)
  {"7c34908526db2a634216fab0276c42a8e4e22d59c728cd586200142a12dd2c2c",
   "SHVC-1A0N-01", "NTSC", {Rom4Mbit}},
  //Home Alone 2 - Lost in New York (SNS-HN-USA, SNS-HN-0)
  {"27eaccb4eea93832639565a664bf3561ed5a11ac025d377a3f33262d851c1b2b",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Home Improvement (SNS-AHIE-USA, SNS-AHIE-0)
  {"48a3ac52e2c9128abc2dc60e07817a51898e8a93be0d51d6f541a8635263a089",
   "SHVC-2A0N-11", "NTSC", {Rom12Mbit}},
  //Hook (SNS-HO-USA, SNS-HO-0)
  {"acad4c594f156e0f30dec2532b35fcb3bab800e08263377634e2d96dfd055f3e",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Hunt for Red October, The (SNS-RO-USA, SNS-RO-0)
  {"a03528344d40bf800cdbde2dd240b30442cec7aea6026fbbe312a7c36bf0f74a",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Hurricanes (SNS-AHUE-USA, SNS-AHUE-0)
  {"41cc900d2461a8dc4706640e493885ddf85db04d8dffceebf7a0ed89cc983d8d",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Hyper V-Ball (SNS-HQ-USA, SNS-HQ-0)
  {"db57f45e113127b7148c1b0add2da888e16e16b3e46749f95973b3ef497ae90b",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Hyper Zone (SNS-HZ-USA, SNS-HZ-0)
  {"f57c49cc3e4c5e34929e12658db0de8794265c517e42f3c518bb1466ba46f14a",
   "SHVC-1A0N-01", "NTSC", {Rom4Mbit}},
  //Ignition Factor, The (SNS-AIFE-USA, SNS-AIFE-0)
  {"fa143784fd20721d61101920e6aae9b7f5012b8157b1ce0c7ea83ea6c875d84d",
   "SHVC-1J0N-10", "NTSC", {Rom8Mbit}},
  //Illusion of Gaia (SNS-JG-USA, SNS-JG-0)
  {"32adc048fd89228a4310c03df243e83de7d436cdb2460b4cc83ade20d359b2bd",
   "SHVC-1J3B-01", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Imperium (SNS-DN-USA, SNS-DN-0)
  {"4dc2b5de98e9109583d9b61b38d26a8216af4dba246ef71350122213630562d0",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Incantation (SNS-AIYE-USA, SNS-AIYE-0)
  {"c41150c0e84055801377fb7cb273cc51ca442b269ca6287cadf514f553e34750",
   "SHVC-1A0N-30", "NTSC", {Rom4Mbit}},
  //Incredible Crash Dummies, The (SNS-C7-USA, SNS-C7-0)
  {"0415adfe80977485f84cdffaaa79f18c91c004c7dba202b4cf9a94eb11adeada",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Incredible Hulk, The (SNS-8U-USA, SNS-8U-0)
  {"8d170628d2d2fdf142bb82ad80e908bba54c45fa33241c779b8eafaf1b21171f",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Indiana Jones' Greatest Adventures (SNS-AIJE-USA, SNS-AIJE-0)
  {"cf611b40f9570e8fcfdc21db623965da62561e8ca82ded59e432ba6fb0bfb562",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Inindo - Way of the Ninja (SNS-IN-USA, SNS-IN-0)
  {"5e5cac64fdcf09a52a9c0ab1ebc8bd309dcb1256faf1405284443569b5284fe5",
   "SHVC-1A3B-13", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Inspector Gadget (SNS-5G-USA, SNS-5G-0)
  {"c7b1706a0ee96f3e0d65cd043c05966bfe3d5c57d08bbd2df3118817424adf82",
   "SHVC-YJ0N-01", "NTSC", {Rom8Mbit}},
  //International Superstar Soccer (SNS-3U-USA, SNS-3U-0)
  {"6443fecebcdc2ff7061a40432f3ad1db6dfd354909a5f306972cf6afa122752c",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //International Superstar Soccer Deluxe (SNS-AWJE-USA, SNS-AWJE-0)
  {"d2fe66c1ce66c65ce14e478c94be2e616f9e2cad374b5783a6a64d3c1a99cfa9",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //International Tennis Tour (SNS-IT-USA, SNS-IT-0)
  {"4e8044b1e7a779685d6751351eef2391272ac8b2bd909edeecfc3d3c5a594bef",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Irem Skins Game, The (SNS-MT-USA, SNS-MT-0)
  {"8304d8bc55aa9e64bdd144d384f4b185af2426e7d64888c6c23dd41366a53981",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //Itchy & Scratchy Game, The (SNS-AISE-USA, SNS-AISE-0)
  {"39bfe828571cdb23e7c85c23cf5b175979dcc2042c5841add58f5ae6492168a9",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Izzy's Quest for the Olympic Rings (SNS-AIZE-USA, SNS-AIZE-0)
  {"183af7d642b55d52cd594786ec2f031d033cc6c8c1a2a84a834e4ada04301b26",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Jack Nicklaus Golf (SNS-JN-USA, SNS-JN-0)
  {"3ffbb6e0ccf8e9f5e4c72d9fe526a16371e562b71a91d6430e562bf358a5126b",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //James Bond Jr. (SNS-JJ-USA, SNS-JJ-0)
  {"9cf82dd9a851cdc38bf2afc286c077ff18a0a5d3bb301eba606cc52db62f8965",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //Jammit (SNS-J6-USA, SNS-J6-0)
  {"8b7b33f3d2edb844f1d43cfdd595b8c2cb6fc005d59acb899a1afda999e47638",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Jeopardy! (SNS-JY-USA, SNS-JY-0)
  {"85e5f6fedc420925557092d728e1dc6b4e2042368fb78bf93c0df447f8c9c0c0",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Jeopardy! - Deluxe Edition (SNS-7J-USA, SNS-7J-0)
  {"76d760da59aa7fc2fd4426c1d1aec57412703ab901b9df60ac2be16ede80b0e7",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Jeopardy! - Sports Edition (SNS-8Y-USA, SNS-8Y-0)
  {"d7110ddc0b34aa4ecd5e55f7b846657edb982db82cf0ba340fe0464daf0ca9be",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Jetsons, The - Invasion of the Planet Pirates (SNS-8J-USA, SNS-8J-0)
  {"ee7a29eb9c302ea2bb235ef990fd8344a6beb9817499941c40a8a94ad5f7c964",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Jim Lee's Wild Covert Action Teams (SNS-AWIE-USA, SNS-AWIE-0)
  {"a314583b11d594b8245b5177aa64a4d3b7497d096edabbea7c1842c57aa2ad2b",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Jim Power - The Lost Dimension in 3D (SNS-6J-USA, SNS-6J-0)
  {"6f0bec87ece503b0fbe108cd159ed6f5fa7711b1c4fe31e982af41ad5c638093",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Jimmy Connors' Pro Tennis Tour (SNS-JC-USA, SNS-JC-0)
  {"205890f94e27e7c1b381124cc35c866351bafa906383e507cd17ccb9d1b68ffd",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Jimmy Houston's Bass Tournament, USA (SNS-AFUE-USA, SNS-AFUE-0)
  {"6abe908b4005a68d1f6e9a54339c94a33db41801890d8c058ce974fdab3d0bcd",
   "SHVC-1A3M-30", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Joe & Mac (SNS-JT-USA, SNS-JT-0)
  {"3b2b8b813b58049a4a86ce1c42d2a651f19fd9bbab2407a494e20cf343d3c1a4",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //Joe & Mac 2 - Lost in the Tropics (SNS-J3-USA, SNS-J3-0)
  {"c9889799a9ae8558f26d66ae546db930c99acb78d921b4395afbbc38da6272aa",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //John Madden Football (SNS-JM-USA, SNS-JM-0)
  {"5a76347672ea7d27bb334b1e30bbc73e06f92373883bed499245377327a8f0cf",
   "SHVC-1A0N-01", "NTSC", {Rom4Mbit}},
  //John Madden Football '93 (SNS-MF-USA, SNS-MF-0)
  {"3e62872bf69ea90dd7093608268f8defa2c6016adb1011745dab3c2af45d69b7",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Judge Dredd (SNS-AJDE-USA, SNS-AJDE-0)
  {"67fa7115eb6bf292c024c3a8b06ce9bd457c4d46de182a06a573afff968cc0f1",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Jungle Book, The (SNS-7K-USA, SNS-7K-0)
  {"771a0322d9f5f8e13a52d01e80257a1f75cc693cf4abf74793520eb5f8b5580e",
   "MAXI-1A0N-30", "NTSC", {Rom16Mbit}},
  //Jungle Strike (SNS-AJGE-USA, SNS-AJGE-0)
  {"8d812ea4fa897274116f7f43bc689e110f1cfbd3f7eb3a1737c2a85d36369159",
   "MJSC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Jurassic Park (SNS-J8-USA, SNS-J8-0)
  {"fe91d45201753ae9655d5ce38838e352f478b26b2d933c1bcb5bd8330121f9ff",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Jurassic Park (SNS-J8-USA, SNS-J8-1)
  {"0a4e9d6fa2ac16aa51da5538d93280734de480e44c430173ed14826c84553c7d",
   "MAXI-1A0N-30", "NTSC", {Rom16Mbit}},
  //Jurassic Park 2 - The Chaos Continues (SNS-A2JE-USA, SNS-A2JE-0)
  {"5eff7c27f69b3ebc1ec1294ffcd1debf3512bc3e6c1c75fbdc5e778dcaaba1c9",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Justice League Task Force (SNS-AJLE-USA, SNS-AJLE-0)
  {"7f05959f423bc656091ea3bddfbc89c877ae243dca346f63233e27973f34e0eb",
   "SHVC-BA0N-10", "NTSC", {Rom20Mbit}},
  //Ka-Blooey (SNS-BB-USA, SNS-BB-0)
  {"05152bcf9bf086e7bcdbfa7dd8edfe2085f1339c4d7e193e0071c49a10471ef4",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //Kawasaki Caribbean Challenge (SNS-KC-USA, SNS-KC-0)
  {"7cc3693cc5e1e834d57795f04b048fab27864a898a9507e7ca383771e2035414",
   "SHVC-2A0N-10", "NTSC", {Rom12Mbit}},
  //Kawasaki Superbike Challenge (SNS-AKEE-USA, SNS-AKEE-0)
  {"fec6dd097e378e795dd164be658b10b1c60672b2351a7f4a7722d1fe5736410e",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Ken Griffey Jr. Presents Major League Baseball (SNS-JR-USA, SNS-JR-0)
  {"3104d6c06c8909c56f6adb2faecf1b4382f2490370798b605631da926c5306d8",
   "SHVC-1A3B-20", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Ken Griffey Jr. Presents Major League Baseball (SNS-JR-USA, SNS-JR-1)
  {"f9f7a2de8cbafd6f9042841dfc42529f8245d75f436bed1c23f9ba1663182e61",
   "SHVC-1A3M-21", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Ken Griffey Jr.'s Winning Run (SNS-A9GE-USA, SNS-A9GE-0)
  {"18b5276be764c06531219c1757d40214aeec06fae68f4ce3ec78b58ee750a43e",
   "SHVC-1J3M-20", "NTSC", {Rom32Mbit, Ram64Kbit}},
  //Kendo Rage (SNS-M7-USA, SNS-M7-0)
  {"b16661d5151d73cea5ac46d7c899531c7b2cdee2558092c23a5460c8092b80b8",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Kid Klown in Crazy Chase (SNS-ZI-USA, SNS-ZI-0)
  {"914652f72d6ceb83b8b43414d6c42581ec12e9b3f45259b8b2768d26b8d4f073",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Killer Instinct (SNS-AKLE-USA, SNS-AKLE-0)
  {"618a23636e07110e094277ec1d1e60c3620a6e9a5f386292808267593fa803ad",
   "SHVC-1J0N-20", "NTSC", {Rom32Mbit}},
  //King Arthur & The Knights of Justice (SNS-AAKE-USA, SNS-AAKE-0)
  {"1b58d0aed4510811c73d267244a7e915aa0b334c86e68f3fa5883f5cb534e4d7",
   "SHVC-BJ0N-20", "NTSC", {Rom20Mbit}},
  //King Arthur's World (SNS-RC-USA, SNS-RC-0)
  {"aca9eb59d6783e2cae3787c69053888fea98f5dfe4c8af8b5a6360e0afb3b5d7",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //King of Dragons (SNS-EI-USA, SNS-EI-0)
  {"6638b5541059814d4c34574e5e277ef613aebf81c91d3def557a7642fb5840e1",
   "SHVC-1J0N-10", "NTSC", {Rom16Mbit}},
  //King of the Monsters (SNS-KM-USA, SNS-KM-0)
  {"1135858a1ce686a0a163bb0e6f3a4d7cd71c0cd56efbc79677372f2624cf2306",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //King of the Monsters 2 (SNS-KT-USA, SNS-KT-0)
  {"a9729d049ce580839bbfef1836a13dc16f2fc934d203ebf7390e0b1c47ea9a2d",
   "SHVC-1J0N-10", "NTSC", {Rom16Mbit}},
  //Kirby Super Star (SNS-AKFE-USA, SNS-AKFE-0)
  {"4e095fbbdec4a16b075d7140385ff68b259870ca9e3357f076dfff7f3d1c4a62",
   "SHVC-1L3B-11", "NTSC", {Rom32Mbit, Ram64Kbit, InternalRam16KbitVolatile}},
  //Kirby's Avalanche (SNS-PQ-USA, SNS-PQ-0)
  {"67937dd7a29a93b1aaabb6df89f0748369ff47f3f6c655a402c00d5657973140",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Kirby's Dream Course (SNS-CG-USA, SNS-CG-0)
  {"0f984dc5fe8293f75e3b8fad98b0cb564706d9b1e3902b56415aa399c2d4df2b",
   "SHVC-1A3M-30", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Kirby's Dream Land 3 (SNS-AFJE-USA, SNS-AFJE-0)
  {"b50bf9d95485e8aeb7a6730e9f9f9c9c4ec23a85b336a4fb2e3b63034531e36f",
   "SHVC-1L5B-20", "NTSC", {Rom32Mbit, Ram256Kbit, InternalRam16KbitVolatile}},
  //Knights of the Round (SNS-LO-USA, SNS-LO-0)
  {"fb601ead645edce139b0483d3155b4e3d7ab245bf87a3a66cb88c0a617c0a526",
   "SHVC-2A0N-11", "NTSC", {Rom12Mbit}},
  //Krusty's Super Fun House (SNS-FH-USA, SNS-FH-0)
  {"bed18c968aee0eb0c866c1964c28135364cd6d65fff7bcb5873342c04e63750d",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //Krusty's Super Fun House (SNS-FH-USA, SNS-FH-1)
  {"e36322697c48baae6492db91e6cbf3844a420f6e0cc8a75f3a73556026ddbbb8",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //Kyle Petty's No Fear Racing (SNS-AKPE-USA, SNS-AKPE-0)
  {"daf3e45bafbec81ffa5911b94810b2cd267574de717292360f9940f41fb2a6a9",
   "SHVC-1J0N-20", "NTSC", {Rom24Mbit}},
  //Lagoon (SNS-LA-USA, SNS-LA-0)
  {"46c811f0cacffe8f20e1d63072d25d7c47e9bb3fd5124851fd05aca9884d21fb",
   "SHVC-1A3B-12", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Lamborghini American Challenge (SNS-L8-USA, SNS-L8-0)
  {"48cd9476fef1ed685b9c30dd1669b46048f7295cbbb2abcfa5b1a48699346ea3",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Last Action Hero (SNS-L5-USA, SNS-L5-0)
  {"314d53f409b66ba3f4426a6f1bb7c69f6779aeed277ce2e19535f94d7c8ca586",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Lawnmower Man, The (SNS-LW-USA, SNS-LW-0)
  {"a179a1188220b59787c49a78a0dde79b89380e3a8a8a0ab558f0102c5796f873",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Legend (SNS-6L-USA, SNS-6L-0)
  {"c7814cee0fc95d6422cf19a3dc8c9a65b60f6f56da75f09cebea02cc5f99261b",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Legend of the Mystical Ninja, The (SNS-GG-USA, SNS-GG-0)
  {"c865fb17e8c59a21d32b9a605319241fa74ec732e3f0ee58f5d7fcbd8ee57c6b",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //Legend of Zelda, The - A Link to the Past (SNS-ZL-USA, SNS-ZL-0)
  {"66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb",
   "SHVC-1A3B-12", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Lemmings (SNS-LE-USA, SNS-LE-0)
  {"4b28d2ddab405976bb56e41a40ec1ea11d7362a8f398d5f8c117d715a15719ca",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //Lemmings (SNS-LE-USA, SNS-LE-1)
  {"cd016c41c7ef9f4f243d57c2b1564b4ceb3b4c38cc165cd02ab6c8e35c93aa2e",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Lemmings 2 - The Tribes (SNS-L2-USA, SNS-L2-0)
  {"63ecdca7f89b2432ccd57bdb81c0875f6336353f5897f756ef162ab2ec2ee707",
   "SHVC-1A1M-11", "NTSC", {Rom16Mbit, Ram16Kbit}},
  //Lester the Unlikely (SNS-LY-USA, SNS-LY-0)
  {"a2c1970670e2831e47e24ced01bf4ba5aba05cac3773bf524c62d689c35687e1",
   "SHVC-1J0N-01", "NTSC", {Rom8Mbit}},
  //Lethal Enforcers (SNS-LK-USA, SNS-LK-0)
  {"3bc5f296c3dbee012e93a5cf25568f9288ce87b34d74085401a560350eaca03f",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Lethal Weapon (SNS-L3-USA, SNS-L3-0)
  {"80c22cc92d51a54de9cd9fd00db5ff58a35fff35e822169c94e445d50834fba3",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Liberty or Death (SNS-7L-USA, SNS-7L-0)
  {"8fcb9c34aea863d49ff08a0ace3f83d301b81f01e2ede28bee7e6d778878d0cc",
   "SHVC-2J3M-01", "NTSC", {Rom10Mbit, Ram64Kbit}},
  //Lion King, The (SNS-ALKE-USA, SNS-ALKE-0)
  {"457abe634e0a8be03e29513a3dca8f3e9d0ddc6bf97d8931f2316094260f3712",
   "MJSC-1J0N-20", "NTSC", {Rom24Mbit}},
  //Lock On (SNS-AZ-USA, SNS-AZ-0)
  {"0e2ba574ff73587f211c8f818d444631584832e9240548f003171c11b898ad62",
   "SHVC-1K0N-01", "NTSC", {Rom4Mbit, DSP1Program, DSP1Data, DSP1Ram, Osc7600000}},
  //Looney Tunes B-Ball (SNS-ALTE-USA, SNS-ALTE-0)
  {"76ba0fc1f5c1f39354bb3173a600f23915f1191f400f7d525d220b4b3c8d958d",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Lord of the Rings, The - Volume 1 (SNS-64-USA, SNS-64-0)
  {"62557ee2a3fc3b5a3f59431f966eb61bb380ba983ef6c7742cb55cf075f15f6c",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Lost Vikings 2 (SNS-ALVE-USA, SNS-ALVE-0)
  {"ab3d97c1a3a979e1680a428ec65df54cfb72997bbfe2173292248a4fa8c51ba1",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Lost Vikings, The (SNS-LV-USA, SNS-LV-0)
  {"9f7782a92fda789f9d119b1f0a2f7da0f35606357556a48eca9487797ee1a888",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Lufia & The Fortress of Doom (SNS-ES-USA, SNS-ES-0)
  {"73731a5a7932965de02a9e98055dcf88b4d17b8f710a6ecfde3e36a1f248773b",
   "SHVC-1A3M-20", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Lufia II - Rise of the Sinistrals (SNS-ANIE-USA, SNS-ANIE-0)
  {"7c34ecb16c10f551120ed7b86cfbc947042f479b52ee74bb3c40e92fdd192b3a",
   "SHVC-1A3M-30", "NTSC", {Rom20Mbit, Ram64Kbit}},
  //Madden NFL '94 (SNS-9M-USA, SNS-9M-0)
  {"7e77e196db47e87a5b297e60f0dfa7ce41df8d2d1fdd9152e06628d0b0e586af",
   "SHVC-1J0N-01", "NTSC", {Rom8Mbit}},
  //Madden NFL '95 (SNS-ANLE-USA, SNS-ANLE-0)
  {"0ad77ae7af231313e1369a52d1622b88e3751aa5ec774628df7071f9e4244abc",
   "SHVC-1J3M-11", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Madden NFL '96 (SNS-A6FE-USA, SNS-A6FE-0)
  {"3059d86cdc383985c564a7a891fe18e08f5222ead7ede9fa309159d60cde13a1",
   "SHVC-1J3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Madden NFL '97 (SNS-A7NE-USA, SNS-A7NE-0)
  {"6874568d985f65dd817d4b03998e71c8cbacc8d8707411fde7bffee350605a88",
   "EA-1J3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Madden NFL '98 (SNS-A8NE-USA, SNS-A8NE-0)
  {"e3c62c9fe55d2311aa6a264f41b45d6cbc7b1b069ed3aa82ee57d381c062547d",
   "EA-1J3M-20", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Magic Boy (SNS-YG-USA, SNS-YG-0)
  {"c01fb8989d391d3e343003934937f02bd8ef9aacdad68c32c3d3f56feb72f5b0",
   "SHVC-1A0N-30", "NTSC", {Rom4Mbit}},
  //Magic Sword (SNS-MD-USA, SNS-MD-0)
  {"1d3cceaa05e054b002caeb09fd5fb9e718ec446764f4169d97bc185da76fdf4d",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //Magical Quest Starring Mickey Mouse, The (SNS-MI-USA, SNS-MI-0)
  {"f301bb8ea867e530ecb64e8eff504ed5b9697cf076c70e2036ecf2ffbe6c487a",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Mario is Missing! (SNS-MU-USA, SNS-MU-0)
  {"8267e2f092c86d5a29c9a826db82c7473638e28e2507cdaf5c86981f07cd0bef",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Mario's Early Years - Fun with Letters (SNS-AMYE-USA, SNS-AMYE-0)
  {"22b21fb39d40447846f6ff77a07f7b4aba2a7473941ba50c787aae6153b1fb5e",
   "SHVC-1J0N-10", "NTSC", {Rom8Mbit}},
  //Mario's Early Years - Fun with Numbers (SNS-YR-USA, SNS-YR-0)
  {"57b94f5f576abbe8bd8f5a4eeb6cf927300ec1b5f0596610f3539ba733505c12",
   "SHVC-1J0N-10", "NTSC", {Rom8Mbit}},
  //Mario's Early Years - Preschool Fun (SNS-AMEE-USA, SNS-AMEE-0)
  {"c646b1e60e2cd5a2741915f5d3dfe3c17f45ff7283f8052e840bd4354b0990e1",
   "SHVC-1J0N-10", "NTSC", {Rom8Mbit}},
  //Mario's Time Machine (SNS-8M-USA, SNS-8M-0)
  {"4b69d4958e099c3b3f6ae45e153ced9b24755d8c161dfee06c9f67886a7c0f09",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Mark Davis' The Fishing Master (SNS-AOAE-USA, SNS-AOAE-0)
  {"908440f96fd0df14602fc6d1daee8519fc31f765ad00bf64aaba35c2c6ef0b56",
   "SHVC-1J3M-20", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Marvel Super Heroes in War of the Gems (SNS-AHZE-USA, SNS-AHZE-0)
  {"49dd77b310b476c875633335243553be59ecfb0bffae62e46f2e53ff05c20fcd",
   "SHVC-1J0N-20", "NTSC", {Rom16Mbit}},
  //Mary Shelley's Frankenstein (SNS-AFRE-USA, SNS-AFRE-0)
  {"2731f0bd1c87e75121f41d1ed5cc9fbf177f414b8bf831c76fd9c4b58c86ed08",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Mask, The (SNS-AMGE-USA, SNS-AMGE-0)
  {"44cc113ce1e7616cc737adea9e8f140436c9f1c3fba57e8e9db48025d4ace632",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Math Blaster - Episode One (SNS-AMME-USA, SNS-AMME-0)
  {"22453182d44380f08004a12c6492a0c4b2e1f584e268dcc3296a03ea03ae0909",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Maui Mallard in Cold Shadow (SNS-AZBE-USA, SNS-AZBE-0)
  {"a203a13870eaec92095daef1196a0c9fe8416e600504d55dd0dc724d4f5f5cb0",
   "SHVC-1A0N-30", "NTSC", {Rom24Mbit}},
  //Mecarobot Golf (SNS-TS-USA, SNS-TS-0)
  {"c3c4afdeb67136619c643bd9a9f3fe90337541a40745503b5d4eb9b9e6e64b67",
   "SHVC-1A3B-13", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //MechWarrior (SNS-WM-USA, SNS-WM-0)
  {"2a08704748f5ef6488348c4099729feca600412d331bda3756e51efd8b94e113",
   "SHVC-1A1B-06", "NTSC", {Rom8Mbit, Ram16Kbit}},
  //MechWarrior 3050 (SNS-A35E-USA, SNS-A35E-0)
  {"7bffa1dc31604fa3d61e06ce2c59168098cc8dd7e59998e1d5f30c49bdf8d617",
   "SHVC-1J0N-20", "NTSC", {Rom12Mbit}},
  //Mega Man 7 (SNS-A7RE-USA, SNS-A7RE-0)
  {"a255fec32453739903a1954149f19bc9658f4a415600b44badf1d4e5e13a16f9",
   "SHVC-1J0N-20", "NTSC", {Rom16Mbit}},
  //Mega Man Soccer (SNS-RQ-USA, SNS-RQ-0)
  {"cf4d603dc0a3759da571224c671a9bfd29f9e52ca8dbb61bcc8ac8be5481e9b2",
   "SHVC-2A0N-11", "NTSC", {Rom10Mbit}},
  //Mega Man X (SNS-RX-USA, SNS-RX-0)
  {"3e1209f473bff8cd4bcbf71d071e7f8df17a2d564e9a5c4c427ee8198cebb615",
   "SHVC-2A0N-01", "NTSC", {Rom12Mbit}},
  //Mega Man X (SNS-RX-USA, SNS-RX-1)
  {"b8f70a6e7fb93819f79693578887e2c11e196bdf1ac6ddc7cb924b1ad0be2d32",
   "MAXI-1A0N-30", "NTSC", {Rom12Mbit}},
  //Mega Man X2 (SNS-ARXE-USA, SNS-ARXE-0)
  {"da484f2a636b8d692840f40e5468e992c5f2af26d365c69fbc12ef2923588d23",
   "SHVC-2DC0N-01", "NTSC", {Rom12Mbit, Cx4Data, Cx4Ram, Osc20000000}},
  //Mega Man X3 (SNS-AR3E-USA, SNS-AR3E-0)
  {"b2aa2c0a621dfbed3b528de93282fc91abb16325d358680d34753d43629263cf",
   "SHVC-1DC0N-01", "NTSC", {Rom16Mbit, Cx4Data, Cx4Ram, Osc20000000}},
  //Metal Combat - Falcon's Revenge (SNS-KD-USA, SNS-KD-0)
  {"d4f2cb6b209db29f7aec62e5a23846681c14665fb007e94d7bcfc7b5611e938b",
   "SHVC-2E3M-01", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Metal Marines (SNS-6M-USA, SNS-6M-0)
  {"0a9609a505dd1555006b16f53d961b3ce50c518aa1597a77dcd46e55ecc716ff",
   "SHVC-2A0N-01", "NTSC", {Rom12Mbit}},
  //Metal Morph (SNS-AMHE-USA, SNS-AMHE-0)
  {"057484558ebd18165f98e556b994080535e31cefdd98b5edb190516f7040fc9d",
   "SHVC-2A0N-11", "NTSC", {Rom12Mbit}},
  //Metal Warriors (SNS-AWME-USA, SNS-AWME-0)
  {"0d7f875877fe856066cfb39b4ecdbbe7d48393a75770720876c94419f809bb1c",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Michael Andretti's Indy Car Challenge (SNS-AMAE-USA, SNS-AMAE-0)
  {"88545d24c60c18c695cc3fce8c4074f46ad1bac905e8a39a61d8a6ae6b608621",
   "SHVC-1K0N-01", "NTSC", {Rom8Mbit, DSP1Program, DSP1Data, DSP1Ram, Osc7600000}},
  //Michael Jordan - Chaos in the Windy City (SNS-AWCE-USA, SNS-AWCE-0)
  {"1b425ea5a883b7464637b74c2937fde699ffff52b53ad6940a66285e0663194a",
   "SHVC-2J0N-11", "NTSC", {Rom10Mbit}},
  //Mickey Mania - The Timeless Adventures of Mickey Mouse (SNS-AMIE-USA, SNS-AMIE-0)
  {"0773eb741ce28f963f767fc7dd44678eb3d37ed4dc7fc82bb9cce7d55f1cfc64",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Mickey's Ultimate Challenge (SNS-6U-USA, SNS-6U-0)
  {"add082caffe707df2c0259489c3e272d6557ab07ba3ff856cbc0adba0d7db6a5",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Micro Machines (SNS-AH3E-USA, SNS-AH3E-0)
  {"a2adeb4bf0e7cc943611ac726e5578da404373a79e91436c9bbd15480688b15c",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Might & Magic III - Isles of Terra (SNS-3H-USA, SNS-3H-0)
  {"835ded9479f0e7babae00405d85233d767e82fa247aa1a9cdc14fd1f147b62ef",
   "SHVC-2A3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Mighty Morphin Power Rangers (SNS-52-USA, SNS-52-0)
  {"624a66607caef2ca34920ea15b84b28cdd1916ee089d496cec4f1d43621fdbb3",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Mighty Morphin Power Rangers - The Fighting Edition (SNS-A3RE-USA, SNS-A3RE-0)
  {"1b85c0690aa156a255c7f79e133e453345452698fa98abf8df744c262d0cf865",
   "SHVC-1A0N-30", "NTSC", {Rom12Mbit}},
  //Mighty Morphin Power Rangers - The Movie (SNS-A2RE-USA, SNS-A2RE-0)
  {"c706b70097c679f6f0ced6f77a30620807d0b2555fc3c683c0ec2fc791176039",
   "SHVC-2A0N-20", "NTSC", {Rom12Mbit}},
  //Miracle Piano Teaching System, The (SNS-MR-USA, SNS-MR-0)
  {"8546dfc91f6256df8b21083531457e3edf0021da12fce6858e2c59ff239c31da",
   "SHVC-1A0N-01", "NTSC", {Rom4Mbit}},
  //MLBPA Baseball (SNS-XH-USA, SNS-XH-0)
  {"d32f194e27d177e64bf3bda046889b8198276fca2e8772e4b02a17152e9273e4",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Mohawk & Headphone Jack (SNS-AJYE-USA, SNS-AJYE-0)
  {"8715a641f2e4dd8b6066be7f2683d9129fff3fcccaf0a09cc8bdd2aa56460764",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Monopoly (SNS-ML-USA, SNS-ML-0)
  {"480ae7186fd5b28200cd88e136b9cd3b6600d32508e280a0bc27ea0ed8d3c0bb",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Monopoly (SNS-ML-USA, SNS-ML-1)
  {"6b0ac4d52d24536cdb7d9d0dc7d19ee30d08ac34363983290c5912ccc850fa0d",
   "MAXI-1A0N-30", "NTSC", {Rom4Mbit}},
  //Mortal Kombat (SNS-KX-USA, SNS-KX-0)
  {"3c6d3e4a9c9af160f1c1cf11ce4ead531d9500c1f58f1cbe682c90a5eaa3efb2",
   "SHVC-2A0N-10", "NTSC", {Rom16Mbit}},
  //Mortal Kombat 3 (SNS-A3ME-USA, SNS-A3ME-0)
  {"417874aa57856fe93eefdb24066fa1a9ca3f23c72c09d5247ae2b3ab4b3d09d1",
   "SHVC-1J0N-20", "NTSC", {Rom32Mbit}},
  //Mortal Kombat II (SNS-28-USA, SNS-28-0)
  {"43e36a74fb73a7efc46b380599e269b1fff8f55ecf80f5cf50c34d02ceda041a",
   "SHVC-BJ0N-01", "NTSC", {Rom24Mbit}},
  //Mortal Kombat II (SNS-28-USA, SNS-28-1)
  {"ca2f86ca77f822fcd8e86f5a287f2a76d0becbb81a7bce73ae22909beb2f834c",
   "SHVC-BJ0N-01", "NTSC", {Rom24Mbit}},
  //Mr. Do! (SNS-AUNE-USA, SNS-AUNE-0)
  {"340293c06536d7b6981ad7c681e404f4390ff6c62340f844a4558877c1b82af0",
   "SHVC-1A0N-30", "NTSC", {Rom2Mbit}},
  //Mr. Nutz (SNS-N8-USA, SNS-N8-0)
  {"3472dd574b50aed2fa998f464398db4fbb00f5a300a672c3737ee9336a008a16",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Ms. Pac-Man (SNS-AN8E-USA, SNS-AN8E-0)
  {"007735e68a91cab403f1c955d9d562e9311124e660fa5b32e5c5d0a2e052160e",
   "SHVC-1A0N-30", "NTSC", {Rom2Mbit}},
  //Musya - The Classic Japanese Tale of Horror (SNS-MY-USA, SNS-MY-0)
  {"f292598ac462fdfcd32ad9b6b35ac01d4bab020391dff92bfe94780ec604289a",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Mutant Chronicles - Doom Troopers (SNS-AM9E-USA, SNS-AM9E-0)
  {"8d4ada4f98464d176ae7f0fb8a20032056680f3241637a0f903f23f31f41ff36",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Natsume Championship Wrestling (SNS-7W-USA, SNS-7W-0)
  {"22d2260de02552b1205aac2ff5a202a4c80532ac28045ef5a058d88279ab758e",
   "SHVC-1J0N-10", "NTSC", {Rom16Mbit}},
  //NBA All-Star Challenge (SNS-NB-USA, SNS-NB-0)
  {"c70b812a9d2df7f95b279e4050e03a4b8a68588a370816e645f378296b84e5d1",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //NBA Give & Go (SNS-ANJE-USA, SNS-ANJE-0)
  {"5874b942f974bb906d8cbc33b601a1faf8f14aee8d0995124c8dc84bb4973808",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //NBA Hang Time (SNS-AXGE-USA, SNS-AXGE-0)
  {"af2fe0627de2bb2672f4f65dcbdaaee22b211275f679f123d5fa5d37fd699363",
   "SHVC-1J3M-20", "NTSC", {Rom24Mbit, Ram64Kbit}},
  //NBA Jam (SNS-8N-USA, SNS-8N-0)
  {"0f18c496426bb97fe5e8b91ad5299f0b1c3898ac17047b745c86b167c212ab7a",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //NBA Jam - Tournament Edition (SNS-AJTE-USA, SNS-AJTE-0)
  {"b257cffb3484e6be051a56268cb99ee888bd6d3e9c0e8d6d0779ff66c411f6ba",
   "SHVC-BA1M-01", "NTSC", {Rom24Mbit, Ram16Kbit}},
  //NBA Live '95 (SNS-ANBE-USA, SNS-ANBE-0)
  {"2115c39f0580ce19885b5459ad708eaa80cc80fabfe5a9325ec2280a5bcd7870",
   "SHVC-2A3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //NBA Live '96 (SNS-A6BE-USA, SNS-A6BE-0)
  {"2d6fc4214245684a8f8f9bb553de637b7c660919ec775bfe3baaf74060c9157e",
   "SHVC-2A3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //NBA Live '97 (SNS-A7LE-USA, SNS-A7LE-0)
  {"4b945493d28653d5d047a375136ec9792f27e652be4af00e2c03c40369bd6ecf",
   "EA-1A3M-30", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //NBA Live '98 (SNS-A8LE-USA, SNS-A8LE-0)
  {"1d1b257dcf859cc412d3a9521fc58dc876a5917e6a69cd1d960a8e9840454bb4",
   "EA-1A3M-30", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //NBA Showdown (SNS-6N-USA, SNS-6N-0)
  {"6a7324734004d99206439430243b51a05fa8c25ffa314dafc7f127235d1a730f",
   "SHVC-1A3M-10", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //NCAA Basketball (SNS-DU-USA, SNS-DU-0)
  {"351587366eca8aeb38236e4ad6cbd4a1b6e37b8cc592725a79249c3a054fa3a7",
   "SHVC-1A1B-06", "NTSC", {Rom8Mbit, Ram16Kbit}},
  //NCAA Basketball (SNS-DU-USA, SNS-DU-1)
  {"8ef5d5c50ffeca1e62e88e4fe2909eaf191e28fbb5a9faf98b7b10bea72c9ed9",
   "SHVC-1A1B-06", "NTSC", {Rom8Mbit, Ram16Kbit}},
  //NCAA Final Four Basketball (SNS-AFIE-USA, SNS-AFIE-0)
  {"d297c76efbcd9a528d8ee51025f8774ab2cb6bbc676c24e28592c50f47e71bfc",
   "SHVC-2A3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //NCAA Football (SNS-AFBE-USA, SNS-AFBE-0)
  {"8c43b7c2f2ef1fca9237c64c2f4c9e98d1a48940dae500ce8eac71278d34efb3",
   "SHVC-1A1M-11", "NTSC", {Rom8Mbit, Ram16Kbit}},
  //Newman-Haas IndyCar featuring Nigel Mansell (SNS-ANME-USA, SNS-ANME-0)
  {"489d6d704d3d917d9b46ce382230700419983a8d0d61a98fe07e08c935522dde",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //NFL Football (SNS-NF-USA, SNS-NF-0)
  {"f651a42bb351f7691b880827178c36fcf6c265c7833c6de1d94f7ed69bac0517",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //NFL Quarterback Club '95 (SNS-Q9-USA, SNS-Q9-0)
  {"6a59115a9958d4a9fa167095505a2ddf222ca6291209d07618319e39a2be8b61",
   "SHVC-1A1M-11", "NTSC", {Rom24Mbit, Ram16Kbit}},
  //NFL Quarterback Club '96 (SNS-AQBE-USA, SNS-AQBE-0)
  {"f43f8ec546b8060e9d191fca860c38caf5a43eda86a304f0073647c6fad7b2c9",
   "SHVC-1A1M-20", "NTSC", {Rom24Mbit, Ram16Kbit}},
  //NHL '94 (SNS-4H-USA, SNS-4H-0)
  {"5132e1c0d466963e6adc09e8a608ebd90619ab94f7fc908d626bbaf6a99dfa19",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //NHL '95 (SNS-ANHE-USA, SNS-ANHE-0)
  {"01c0b58d5fd5d5484fea988455a55a71ed9e606538d2b3ce3f216159cc6929b0",
   "SHVC-1J3M-11", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //NHL '96 (SNS-A6HE-USA, SNS-A6HE-0)
  {"d24c0175ee4eafed88e277691c5f5dafd4e197723097e2eb68aa6b40f449fff2",
   "SHVC-1J3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //NHL '97 (SNS-AH7E-USA, SNS-AH7E-0)
  {"2a2dc2ef84efd9a773d1e8231b7e3e57f0de7e4528968670963f2f1f358eef39",
   "SHVC-1J3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //NHL '97 (SNS-AH7E-USA, SNS-AH7E-1)
  {"0d933149242a2a5278b9ada9294481db5b30aaa134c660951dc340bf8ab441e8",
   "SHVC-1J3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //NHL '98 (SNS-A8HE-USA, SNS-A8HE-0)
  {"8113c2cedafc8fd5a56c8638ae340fb275f263ff5c5e18d04dc6c3ebc5cfffee",
   "SHVC-1J5M-20", "NTSC", {Rom16Mbit, Ram256Kbit}},
  //NHL Stanley Cup (SNS-NH-USA, SNS-NH-0)
  {"d44f487d84f5bb761955b7b70a5464b2f094e199875f595f312c88e04ac647ff",
   "SHVC-1A1M-01", "NTSC", {Rom8Mbit, Ram16Kbit}},
  //NHLPA Hockey '93 (SNS-HY-USA, SNS-HY-0)
  {"55f3432a130085c112d65aa6443c41eb7a8aeec59aad2c2b4b2ac536b604b449",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Nickelodeon GUTS (SNS-ANGE-USA, SNS-ANGE-0)
  {"d7ad6f67860da78fe25d9e79dd13af7ac7efaa0c8e0103898a4849ab4af9e438",
   "SHVC-2A0N-11", "NTSC", {Rom12Mbit}},
  //Nigel Mansell's World Championship Racing (SNS-M8-USA, SNS-M8-0)
  {"ce9c819d6496e58901b39d9b04558a89e09ccc3aac33690b8d02bb0406682a57",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Ninja Gaiden Trilogy (SNS-ANRE-USA, SNS-ANRE-0)
  {"fccc96af24a2463b1c53253e1c5c8ef63641355fae53c0fb410427f29743262b",
   "SHVC-1A0N-30", "NTSC", {Rom12Mbit}},
  //Ninja Warriors (SNS-NI-USA, SNS-NI-0)
  {"3c109e50b91ec6df3bb8509778ae544c99433fb40dda9b801178dfe513053618",
   "SHVC-2A0N-11", "NTSC", {Rom12Mbit}},
  //No Escape (SNS-ANOE-USA, SNS-ANOE-0)
  {"f099937ac4c8afb38c517c5d85475224985fb8f345dacb44994a617ea05bf4e5",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Nobunga's Ambition (SNS-NZ-USA, SNS-NZ-0)
  {"437ea48711d54c2275286170a17948cb57ba9d961ba475715c0dba5fbd61a2db",
   "SHVC-1J3M-01", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //Nobunga's Ambition - Lord of Darkness (SNS-IZ-USA, SNS-IZ-0)
  {"ae572a51ebe429cfc06a3b75d7db9581f2884f9adc78827dc162b4c4ddc6ce2d",
   "SHVC-1A5M-11", "NTSC", {Rom8Mbit, Ram256Kbit}},
  //Nolan Ryan's Baseball (SNS-NR-USA, SNS-NR-0)
  {"7f3d0ebac6ecfb99cfd1d5b13210e989df9e8b2f2319a63c42faef8ad115a964",
   "SHVC-1A3B-12", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //Nosferatu (SNS-NS-USA, SNS-NS-0)
  {"9712829b38f23229d4e3d65da78237659c790235f425c6b12487e4d9e9a37ae9",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Obitus (SNS-7B-USA, SNS-7B-0)
  {"31bc862ab0a8eabf23b5124e13940cb3501e7ecdd3f15e34142248ceb4aa139a",
   "SHVC-1A3M-21", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Ogre Battle - The March of the Black Queen (SNS-OB-USA, SNS-OB-0)
  {"b766c26498d0afd63f44aefdef42642d2483b54f18d2b81a4f1d67a57f641044",
   "SHVC-2A3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Olympic Summer Games (SNS-AO9E-USA, SNS-AO9E-0)
  {"a137f4fc1c635f706d10e0c7927e71f52da171ce2d27394ce0deb451b5bed8ae",
   "SHVC-1J0N-20", "NTSC", {Rom16Mbit}},
  //On the Ball (SNS-CT-USA, SNS-CT-0)
  {"e153195de7b59dd5b9854952cccca6bb93164e5fdff8292124bee6bbe5dbf16f",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Operation Europe - Path to Victory 1939-45 (SNS-YP-USA, SNS-YP-0)
  {"9e1a39aaf3585af0d6a5d79de3c35fcfe030c34bd4b09606a6fb8c7def19340b",
   "SHVC-2J5M-01", "NTSC", {Rom10Mbit, Ram256Kbit}},
  //Operation Logic Bomb (SNS-IY-USA, SNS-IY-0)
  {"190742792a950a112f893cba0e083eb787cf24293f698967defff929635ba0e7",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Operation Thunderbolt (SNS-36-USA, SNS-36-0)
  {"5cbed0401734142184166917427d24f9e5f107a7adea665e2f4b4101491ad54b",
   "SHVC-2J0N-11", "NTSC", {Rom10Mbit}},
  //Oscar (SNS-AOZE-USA, SNS-AOZE-0)
  {"0c08e6b817e4d0b333acb910a0bde3d79bd2dc188defc5df9a7c1233fa81c98d",
   "SHVC-1A0N-30", "NTSC", {Rom4Mbit}},
  //Out of This World (SNS-TW-USA, SNS-TW-0)
  {"582548dc86598a3557e9e3c27285c81964b006a954affe5c73948da5375ea11c",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Out to Lunch (SNS-P8-USA, SNS-P8-0)
  {"54b2f03393109ac7fd36d8c7752f15a44d9607ab0187a371b853191db3592c01",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Outlander (SNS-LD-USA, SNS-LD-0)
  {"db44f8b58a31b640a47aa4390101c3c6a5f613e4e49c636d44786278033dec19",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Pac-Attack (SNS-P9-USA, SNS-P9-0)
  {"10c8abce67b49f8afbe880d2f13e0fd6d5efc162df34d5941e4a94851f23b2ff",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Pac-in-Time (SNS-APTE-USA, SNS-APTE-0)
  {"7fe4cb9c294d66589ff78e225774471ecb7db80df25f2b6199ca25671358072b",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Pac-Man 2 - The New Adventures (SNS-25-USA, SNS-25-0)
  {"4cb52ba751c42d9e12ca429e5d657622a370b608002880a997f64de453f0de20",
   "SHVC-2A0N-11", "NTSC", {Rom12Mbit}},
  //Pacific Theater of Operations (SNS-TK-USA, SNS-TK-0)
  {"83727f6954bce024edac7f3fd18a6fbf63d05b580f692d96faa37e60893c91cd",
   "SHVC-2A5M-01", "NTSC", {Rom10Mbit, Ram256Kbit}},
  //Pacific Theater of Operations II (SNS-ATEE-USA, SNS-ATEE-0)
  {"2c6119fbe40d23576adde568d60ffae793bbf6b512f8fea8dcd0b1cd2623ef02",
   "SHVC-1J5M-20", "NTSC", {Rom24Mbit, Ram256Kbit}},
  //Packy & Marlon (SNS-APYE-USA, SNS-APYE-0)
  {"b1586c8ece4da9697f0602a684d7a9108027247a34652c3771831d31f82ee078",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Pagemaster, The (SNS-APME-USA, SNS-APME-0)
  {"ecaf51852e111512385c5f209d51578e65b45fcaa17b295ca06120c8d1464520",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Paladin's Quest (SNS-LN-USA, SNS-LN-0)
  {"46286d0839a4397fc4c067b39783f98d2aefeca870a468bae601a1434f1dde90",
   "SHVC-2A3M-01", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Paperboy 2 (SNS-P2-USA, SNS-P2-0)
  {"7cec4ffc3eda0441561717cf55927901b5fbbd669c254079f78ca74c67c4a17b",
   "SHVC-1A0N-01", "NTSC", {Rom4Mbit}},
  //Peace Keepers, The (SNS-R6-USA, SNS-R6-0)
  {"c414a4084b3d03aba19496d2efdd68fcf826194d8f1308f5c98e3a7af2fcc063",
   "SHVC-1J0N-10", "NTSC", {Rom16Mbit}},
  //PGA European Tour (SNS-AEPE-USA, SNS-AEPE-0)
  {"5abfb974ca0e56aabb3f4126817d14a546c57a5a5c6042d31196063d80996698",
   "SHVC-1L3B-11", "NTSC", {Rom8Mbit, Ram64Kbit, InternalRam16KbitVolatile}},
  //PGA Tour '96 (SNS-A3GE-USA, SNS-A3GE-0)
  {"571d3129350bfb7cca2285499cf31dda48d1047cf9eaef122c8c33dffa9ad296",
   "SHVC-1L3B-02", "NTSC", {Rom16Mbit, Ram64Kbit, InternalRam16KbitVolatile}},
  //PGA Tour Golf (SNS-PG-USA, SNS-PG-0)
  {"5c0b5266a191852ca593235f07180e673cb79e3f0b0dd31f65808eef83bf6e90",
   "SHVC-1A3B-12", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //Phalanx - The Enforce Fighter A-144 (SNS-PH-USA, SNS-PH-0)
  {"0663330bc061f4b768fa1806610878ef6e6cf546f36041ae087c8e55703693b8",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //Phantom 2040 (SNS-A24E-USA, SNS-A24E-0)
  {"b7291088f5c49e1fc55bf932076ec03f7b39f6e409ae06e884b57024c56cdc87",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Pieces (SNS-Z5-USA, SNS-Z5-0)
  {"a0b39d7fd7c39c5b0f41f3542fb8d2887530ded1c111b4ffb2a863845e704ecc",
   "SHVC-1J0N-10", "NTSC", {Rom8Mbit}},
  //Pilotwings (SNS-PW-USA, SNS-PW-0)
  {"724144e34990069213591b5df067dd437a613b30f669840e9098db1dce626d2d",
   "SHVC-1B0N-02", "NTSC", {Rom4Mbit, DSP1Program, DSP1Data, DSP1Ram, Osc7600000}},
  //Pinball Dreams (SNS-7D-USA, SNS-7D-0)
  {"3a52bf09850aa054dca443f7ea74d43f201dffecc40326924ecba9b0f1450e43",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Pinball Fantasies (SNS-APFE-USA, SNS-APFE-0)
  {"0888d20ab2f834c77b0a2dc2162c43890a1640adc78c6b0bb5892ca8d5008ad3",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Pink Goes to Hollywood (SNS-YW-USA, SNS-YW-0)
  {"d0f4a5040ecf96dc49aa0084160e291a38f2ee75319750db4d6687ab36828da9",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Pinocchio (SNS-ACGE-USA, SNS-ACGE-0)
  {"98c51c3bb577600fe79577c323333a791baa30904f37c695890e6e380b75e3c8",
   "SHVC-1J0N-20", "NTSC", {Rom24Mbit}},
  //Pirates of Dark Water, The (SNS-8P-USA, SNS-8P-0)
  {"447dfa710e69479159e9d407474fbf5f67d3a3330ab0c7627afd123ded3fdb3a",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Pit-Fighter (SNS-PF-USA, SNS-PF-0)
  {"c2a1a66648a0a0bfe2f201cf4f926d138e410fbf85ecf436ccb9aac70c0df3de",
   "SHVC-1A0N-01", "NTSC", {Rom4Mbit}},
  //Pitfall - The Mayan Adventure (SNS-APAE-USA, SNS-APAE-0)
  {"e03d117d8b3093b0bbad5224638f85378b254b81eb304e506a732b4338802e0f",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Plok (SNS-P4-USA, SNS-P4-0)
  {"0b3b0fd42bbe06a812053df376b183412fc0de335c4b7cb8e45f3fe47b0044e9",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Pocky & Rocky (SNS-KK-USA, SNS-KK-0)
  {"72b2b3bead3fcd27a1610ad5d4d8be3235efeaff96df2e7858911992a5892d21",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Pocky & Rocky 2 (SNS-29-USA, SNS-29-0)
  {"cc33ae02114ea18a86592de327b2b4bcc80728b11a5e4c61666dca71480d4169",
   "SHVC-2A0N-11", "NTSC", {Rom12Mbit}},
  //Populous (SNS-PO-USA, SNS-PO-0)
  {"5e580f220ed16281df8ee9a5f450b553f39f8c4078d3f3048d66bda15f98e19f",
   "SHVC-1A0N-01", "NTSC", {Rom4Mbit}},
  //Porky Pig's Haunted Holiday (SNS-APPE-USA, SNS-APPE-0)
  {"ee9759fdb590ba908f569c2bb8a63703d282b58b84bd1fe0a472ea47685acdc5",
   "MAXI-1A0N-30", "NTSC", {Rom16Mbit}},
  //Power Instinct (SNS-AGKE-USA, SNS-AGKE-0)
  {"06c8fc466805f97c9147711b2d8370d4f4d05d9fa3a916f17aa1682f73c9a63b",
   "SHVC-BJ0N-20", "NTSC", {Rom20Mbit}},
  //Power Moves (SNS-P3-USA, SNS-P3-0)
  {"42ee7829d3db0213b718168c29674879bb4532573e9fb3450a5b417174a16ed0",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Power Piggs of the Dark Age (SNS-AOTE-USA, SNS-AOTE-0)
  {"0288ec049723cd0c7f1148cdc1aef0b6922b8a756affe373c99d5690e0dfceaa",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Power Rangers Zeo - Battle Racers (SNS-A4RE-USA, SNS-A4RE-0)
  {"2e2a8c0da7f6def617077a25b222062f6988ef14b36b2edfe10d47c6a942d023",
   "SHVC-1L3B-11", "NTSC", {Rom8Mbit, Ram64Kbit, InternalRam16KbitVolatile}},
  //Prehistorik Man (SNS-APUE-USA, SNS-APUE-0)
  {"8f387d083de1399bb79e5312c31a6f1757f2a536bfa25cecf1aea77bfd77058b",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Primal Rage (SNS-AR9E-USA, SNS-AR9E-0)
  {"55376715f243b1bacd9aeecf1092bbc7837fe512592a2c1703d24b0829fc1934",
   "SHVC-1J0N-20", "NTSC", {Rom24Mbit}},
  //Prince of Persia (SNS-PR-USA, SNS-PR-0)
  {"494190cd6d7fd68882cbe255a6e237d9c4bdaf3988615ede0297a5e285ad5dd9",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Prince of Persia 2 - The Shadow and the Flame (SNS-AUPE-USA, SNS-AUPE-0)
  {"04ca1a481093c4a7e12f18b33697d6e05e50e30e0f5b1655aa265abd14719bba",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Pro Quarterback (SNS-QB-USA, SNS-QB-0)
  {"85e2e58e1f99fce366c85d49f77446395584ca4959ef772a707fe454ed46c68f",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Pro Sport Hockey (SNS-UI-USA, SNS-UI-0)
  {"00b5b3d3febd1a6f28ceb49e39cdd9476a944fe62ea3850808cdeafaaaa63040",
   "SHVC-1A3M-20", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Push-Over (SNS-PV-USA, SNS-PV-0)
  {"475c9baa1c2b76a6b3119e47d32814dc1c08e84e23250ae015bb0bccea915637",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Q-bert 3 (SNS-Q3-USA, SNS-Q3-0)
  {"89d57bf308033ef17f770a80080cbeed2d112244635d5b5f860f2016398cd2f6",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //R-Type III - The Third Lightning (SNS-ER-USA, SNS-ER-0)
  {"4d6c7d6d2693d8d43bafaff7582f9a94885362dadd9ee4012bbbdce1ba10c30e",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Race Drivin' (SNS-RV-USA, SNS-RV-0)
  {"dd0feb78e2d5d81f59241baf3bca5e2edaebbe98f0ac860a4eb6d448718f1ca5",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //Radical Psycho Machine Racing (SNS-RP-USA, SNS-RP-0)
  {"edf990e502c646a2fe83fcd1d359ca0ed5003ace06cb4c3de5a51a0c56d6ec54",
   "SHVC-1A1B-05", "NTSC", {Rom4Mbit, Ram16Kbit}},
  //Radical Rex (SNS-ARRE-USA, SNS-ARRE-0)
  {"1869c0faf93bf21b7ff965f1925fad4b2924a64b1e48f4837221eebdf741226c",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Raiden Trad (SNS-RD-USA, SNS-RD-0)
  {"5fd7666e509f9d3cf1fd6b209dc22f2f3848f74eae7b83239d1090e031fc6df2",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //Rampart (SNS-RM-USA, SNS-RM-0)
  {"e19f7d8d5c3e4cefeff5889380d8780495e01f0553d13be4182a15a5d4b615bb",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //Ranma Half - Hard Battle (SNS-R2-USA, SNS-R2-0)
  {"32d32ef56af83887cdc2c04b3da4be1cd82a473988deaa2e7dd50d38ef79c3a1",
   "SHVC-2J0N-01", "NTSC", {Rom12Mbit}},
  //Rap Jam - Volume One (SNS-ARVE-USA, SNS-ARVE-0)
  {"920bbaaf6a32cab5feabb5bc8b2b427dccd53bfd31d0da8acb7ea4e819139e4f",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Realm (SNS-ARQE-USA, SNS-ARQE-0)
  {"097cbe9720903bc14599158b80e0cc314ef2fe8a585d6d0a8962eb1626031492",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Red Line - F1 Racer (SNS-6R-USA, SNS-6R-0)
  {"549f2e5b17f685cad25ba71ce7bc6e004e7bfd09e6be12a827af9a9a26556fff",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Relief Pitcher (SNS-5R-USA, SNS-5R-0)
  {"b2221d0a59a399e437710e1191a37071d0a59c72d8e62427cd499de8d8fd7b61",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Ren & Stimpy Show, The - Buckeroo$! (SNS-ARBE-USA, SNS-ARBE-0)
  {"d322ce440076be0e3678277596acee8089098f4397b35ac8b3df88be5ce5e02f",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Ren & Stimpy Show, The - Fire Dogs (SNS-6Y-USA, SNS-6Y-0)
  {"71e7083cfcf32b738f60f5eeffd4f9d1fd9250afbde0c56e22a4b97abac377a1",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Ren & Stimpy Show, The - Time Warp (SNS-ARTE-USA, SNS-ARTE-0)
  {"ad7dd4efb8836d4009f6c76bd21865d8f5dcf9c3cbd8fa7bb32d686488847120",
   "SHVC-2A0N-11", "NTSC", {Rom10Mbit}},
  //Ren & Stimpy Show, The - Veediots! (SNS-V8-USA, SNS-V8-0)
  {"ba54d715abf100b94fee801351986fa818e4309730cefbacf9b4fad36e284c1c",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Revolution X - Music is the Weapon (SNS-AXRE-USA, SNS-AXRE-0)
  {"5fb072c3c2e9d8e7f84bea9c4bf2253e6868eb2b1f13e35a7d75fdf05896d873",
   "SHVC-2A0N-20", "NTSC", {Rom16Mbit}},
  //Rex Ronan - Experimental Surgeon (SNS-XR-USA, SNS-XR-0)
  {"f44482e2cccd9fcfd5875d84ff700f6e783f3bd8abd1ac4d939074cd6ad3fe65",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Riddick Bowe Boxing (SNS-XG-USA, SNS-XG-0)
  {"e3ea89964ee82d2ae1e5739b8503acf62732aedef28d1b3d5caa9ebae0feec06",
   "SHVC-1A1M-01", "NTSC", {Rom4Mbit, Ram16Kbit}},
  //Rise of the Phoenix (SNS-QG-USA, SNS-QG-0)
  {"cce455b7074f62ffdb41863ee8c160ea06f7acd028837666329bc1e0c3567ad0",
   "SHVC-2J3M-11", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Rise of the Robots (SNS-AROE-USA, SNS-AROE-0)
  {"38be8013bbe07b2020ba30031fb0a2c77bad8a3eb61fac8217adfe82d6c402af",
   "SHVC-BJ0N-01", "NTSC", {Rom32Mbit}},
  //Rival Turf! (SNS-RB-USA, SNS-RB-0)
  {"3f59cc687d22cd1b23cc33ae6e4518234c9da813c01f79f4c43716e12d32a12d",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //Road Riot 4WD (SNS-RR-USA, SNS-RR-0)
  {"864aa9068fb23cd20022a9ac36fb9082299278ea0cb07a20deec2b6a1c6cbc70",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Road Runner's Death Valley Rally (SNS-DV-USA, SNS-DV-0)
  {"2e8203e421f97cf165f03a5d4f69dadf0bcca18c42c6a1dfe79c8705c522cc54",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //RoboCop 3 (SNS-R3-USA, SNS-R3-0)
  {"055d9c6311a663af7c899a6f76a419c274c57baada3ef64c52fadb1c676b1446",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //RoboCop vs. The Terminator (SNS-VR-USA, SNS-VR-0)
  {"a2115e7576dec06e0de613efb89de861815a78ef72e78a3784be09fb7541928f",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Robotrek (SNS-E9-USA, SNS-E9-0)
  {"1e2ded7b1e350449b7a99b7ec414525e4b9b086c416deeee5eb3e48e032c46bd",
   "SHVC-2J3M-11", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Rock & Roll Racing (SNS-RN-USA, SNS-RN-0)
  {"9d721753301278325c851f1843d669a697aed757dcf6495a31fc31ddf664b182",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Rocketeer, The (SNS-RK-USA, SNS-RK-0)
  {"b072fd9b08042e3262446fdf418a41848251072a32bd7f8335cc03543c4ae6c8",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //Rocko's Modern Life - Spunky's Dangerous Day (SNS-8D-USA, SNS-8D-0)
  {"cde8876b99c337ff932322506ceef05519e5882b853c54bb8c650d9500cd5957",
   "SHVC-2A0N-11", "NTSC", {Rom12Mbit}},
  //Rocky Rodent (SNS-NP-USA, SNS-NP-0)
  {"7c0f915b581796e5b6dd384ecdc0dad8af4d956492fbcedec628c8845d911d7e",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Roger Clemens' MVP Baseball (SNS-VP-USA, SNS-VP-0)
  {"e21300c8c4170e084fd83ce4c842dd73f939fbd10ddfe47c9a49b6e291dcd52d",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //Roger Clemens' MVP Baseball (SNS-VP-USA, SNS-VP-1)
  {"f7e3c3012af2dbad350646b6ef3470f0b4c42e4a2873109f7aa6c81d7157c887",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Romance of the Three Kingdoms II (SNS-XL-USA, SNS-XL-0)
  {"815bfcf4fd6eb23a20c2e50dde023c210b273ffb6cd86a93909d803c3643ce46",
   "SHVC-1A5B-04", "NTSC", {Rom8Mbit, Ram256Kbit}},
  //Romance of the Three Kingdoms III - Dragon of Destiny (SNS-S3-USA, SNS-S3-0)
  {"88fa0a78ca98c6386e086c7fa9e81a2625bdecc55115dde6c6f4770b0670aa40",
   "SHVC-2J5M-01", "NTSC", {Rom12Mbit, Ram256Kbit}},
  //Romance of the Three Kingdoms IV - Wall of Fire (SNS-AS4E-USA, SNS-AS4E-0)
  {"9670c67eeeb5581fa5345025a2e2ee875179e0da9f5be4bf78641e477d785f17",
   "SHVC-1J5M-20", "NTSC", {Rom24Mbit, Ram256Kbit}},
  //Run Saber (SNS-RU-USA, SNS-RU-0)
  {"4158e3e8890a52f0b12dc9ad5a29276058a247ff41e9f1d22897ebde1eb11269",
   "SHVC-YA0N-01", "NTSC", {Rom8Mbit}},
  //Samurai Shodown (SNS-A7SE-USA, SNS-A7SE-0)
  {"5db804171fca42486485ed85e4afe45b29e6d01304bdf75d520bfc42429739e3",
   "SHVC-BJ0N-01", "NTSC", {Rom32Mbit}},
  //Saturday Night Slam Masters (SNS-ZW-USA, SNS-ZW-0)
  {"34e1af0642c85148c5a3dc3c7ab4bcbda13a9fea190934b5526c555fff035651",
   "SHVC-BJ0N-01", "NTSC", {Rom24Mbit}},
  //Scooby-Doo Mystery (SNS-AXDE-USA, SNS-AXDE-0)
  {"7fb5236d10852125f0f37c2188b907d636647400a57bccbdb2f63098ffae8b2d",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //SeaQuest DSV (SNS-ASQE-USA, SNS-ASQE-0)
  {"a4ab8cfad2f236675b1c0124f8484688e149f38e8628a3b38e9ec14d491ec07e",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Secret of Evermore (SNS-AEOE-USA, SNS-AEOE-0)
  {"17c864a76d498feb6479eee8e7d6807b951c66225033228622bb66754baab1db",
   "SHVC-1J3M-20", "NTSC", {Rom24Mbit, Ram64Kbit}},
  //Secret of Mana (SNS-K2-USA, SNS-K2-0)
  {"4c15013131351e694e05f22e38bb1b3e4031dedac77ec75abecebe8520d82d5f",
   "SHVC-1J3M-01", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Shadowrun (SNS-WR-USA, SNS-WR-0)
  {"e6bc0a595d5c7c4bc0bbb61ffe35a70288a77eb78544ed74682d489a9e6f07f4",
   "SHVC-1A3M-10", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Shanghai II - Dragon's Eye (SNS-DE-USA, SNS-DE-0)
  {"bdbcc53b266159b5a08e307e5b60fdb0cb5a1ba8f8c1c6c7f89d81eaf5133e85",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Shaq-Fu (SNS-AQFE-USA, SNS-AQFE-0)
  {"c73757eea258e169e506eaef989227a59918060f94117917f338183db14c50b6",
   "SHVC-1J0N-10", "NTSC", {Rom16Mbit}},
  //Shien's Revenge (SNS-OO-USA, SNS-OO-0)
  {"454c580498a7d317ed61cb5863b1999eff57ad440ecd30ebb76e193c9c52f3ac",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Sid Meier's Civilization (SNS-EQ-USA, SNS-EQ-0)
  {"de2d5a952096c5f50368b9270d342aa6e7a39007ffbec27117e182e30ef4cf32",
   "SHVC-1J5M-20", "NTSC", {Rom12Mbit, Ram256Kbit}},
  //Side Pocket (SNS-4P-USA, SNS-4P-0)
  {"d09ca5adaee65cfd686742482bc55b1a3ce9bc5ebed61f24c5631555151a7fc7",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //SimAnt - The Electronic Ant Colony (SNS-AN-USA, SNS-AN-0)
  {"c0bd1b378337c32047a6b7122a3813beb646e496fbdb1fa5c87ab9856271e4c5",
   "SHVC-1A5M-01", "NTSC", {Rom8Mbit, Ram256Kbit}},
  //SimCity (SNS-SC-USA, SNS-SC-0)
  {"e9c0bc05511e05a0d7c3e7cc42e761e1e8e532d46f59b9854b6902e1a2e9dd0a",
   "SHVC-1A5B-02", "NTSC", {Rom4Mbit, Ram256Kbit}},
  //SimCity 2000 (SNS-AWWE-USA, SNS-AWWE-0)
  {"bf74c58e4190faca2f3a967dc190fe529d13887d1262b72e057b5353e43cf67f",
   "SHVC-1J5M-20", "NTSC", {Rom16Mbit, Ram256Kbit}},
  //SimEarth - The Living Planet (SNS-SE-USA, SNS-SE-0)
  {"446a1036d036986fdea7906c83832d3ba79ef63a6ed8c4e88b89ab9cb25daded",
   "SHVC-1A3B-20", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Simpsons, The - Bart's Nightmare (SNS-BN-USA, SNS-BN-0)
  {"f0d98e9061d0f6a193bb856de8a592f336dada97c41966e8d03119ba97465413",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //Simpsons, The - Virtual Bart (SNS-AVBE-USA, SNS-AVBE-0)
  {"29c28188234ddbb0b72fc84253dcd3514e23034779c773db8097b073b73390c8",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Sink or Swim (SNS-9J-USA, SNS-9J-0)
  {"70008efe51185eb0a2f8d8d8ac2bdbb99bd3dfcc169dcc474962f82692998051",
   "SHVC-1A0N-30", "NTSC", {Rom4Mbit}},
  //Skuljagger - Revolt of the Westicans (SNS-SL-USA, SNS-SL-0)
  {"e10070f01845505ae8bfdf7b5b492e7209c2ae876f169fb6ff420dea269f4da3",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Skyblazer (SNS-LZ-USA, SNS-LZ-0)
  {"a4ba1483db79c3f6278082387bce216d8f3e3b11ca32d49516d27f5ac07135a5",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Smart Ball (SNS-JB-USA, SNS-JB-0)
  {"cbca00fa5dfd6c72db2f21d010255657c33f7ac48de2554262035ead11bdf314",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //Snow White in Happily Ever After (SNS-ASHE-USA, SNS-ASHE-0)
  {"f653b8308b617e1cba1caf004e5a670088b882e320fa6afcc7a29dd3b2dd0ea0",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Soldiers of Fortune (SNS-UD-USA, SNS-UD-0)
  {"6fe7c8d39fcfab7f0a18e837a7ee0dd162e0557d6989c6e0d10c81616d3a0b8b",
   "SHVC-2J0N-01", "NTSC", {Rom12Mbit}},
  //Sonic Blast Man (SNS-SK-USA, SNS-SK-0)
  {"75a7b5b8ad0329dc828d3201089e125fd55fdfc99d4cec704ffcd7e3036c2410",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Sonic Blast Man II (SNS-2C-USA, SNS-2C-0)
  {"efe78f6fc68ddd0f6ef0ad9e0223d9417c14fcadece987dc8f50423fd6723b27",
   "SHVC-2J0N-11", "NTSC", {Rom12Mbit}},
  //SOS (SNS-TT-USA, SNS-TT-0)
  {"8f0a7670fe53d30f721784e5fff78349eb157a9f0eb2246206f9d7db478b7c56",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Soul Blazer (SNS-SO-USA, SNS-SO-0)
  {"8438da09de8ce9aded3bb08644543f7b60fb60cffc68ce2d67d6a0643f2ecfc2",
   "SHVC-1A3B-13", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Space Ace (SNS-5A-USA, SNS-5A-0)
  {"85887dfa92374048fb20809c00eabea428992024cf875d287d0431b9767cc7cb",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Space Football - One on One (SNS-FL-USA, SNS-FL-0)
  {"24f3f22949f36ebf8ab4beaa8cba22db107efe7a7585f749343f2860bf041fe1",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //Space Invaders (SNS-IC-USA, SNS-IC-0)
  {"dc5353ddc350816619230f25f8c51bddabf7438e6dfba21662eb1c4794856735",
   "SHVC-1A0N-30", "NTSC", {Rom2Mbit}},
  //Space Megaforce (SNS-AT-USA, SNS-AT-0)
  {"f5b7418c00ccac44615cfc57c7e17d57533837056886f6d733e6b714c36dec1f",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Spanky's Quest (SNS-HJ-USA, SNS-HJ-0)
  {"14dc44687c8da35aec63b9edadbaac21bf7293f5171646f614139192e82ab071",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //Sparkster (SNS-ASSE-USA, SNS-ASSE-0)
  {"eaa06470734ea57eff9b888137aa468fcb7bb149a0870a85e68c9db123de4670",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Spawn (SNS-A9WE-USA, SNS-A9WE-0)
  {"32d0f1ca5b91fd9b2caf81422fb9e8fb30bc091f0b2a429b9269dd307fcba4fd",
   "SHVC-1J0N-20", "NTSC", {Rom24Mbit}},
  //Spectre (SNS-7Q-USA, SNS-7Q-0)
  {"22d0b7687d66436abaf447bb29558e43f562283ec4dbe744df7d79a3e27a2577",
   "SHVC-1A0N-20", "NTSC", {Rom7Mbit}},
  //Speed Racer in My Most Dangerous Adventures (SNS-9S-USA, SNS-9S-0)
  {"54046ec1fc57f6165ad33080502f72809d1b06b438a5a0d0a80ffa2bb3df8b0b",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Speedy Gonzales - Los Gatos Bandidos (SNS-ASEE-USA, SNS-ASEE-0)
  {"df02d0f4f40e2732138309d38e91b48aef482490979007ecb63359a35115dfd4",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Speedy Gonzales - Los Gatos Bandidos (SNS-ASEE-USA, SNS-ASEE-1)
  {"68a51b7a06b6a9e7100a89521e52b5c467c46c828c0f6504bee677beac2aa6fd",
   "MAXI-1A0N-30", "NTSC", {Rom8Mbit}},
  //Spider-Man & Venom - Maximum Carnage (SNS-AMCE-USA, SNS-AMCE-0)
  {"964d21996e385e032b5d18baf716692ba1db780245cd71956c212045c1b8eb9a",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Spider-Man & Venom - Separation Anxiety (SNS-A2CE-USA, SNS-A2CE-0)
  {"b72fbbfe737eff49f59dcef9f13b963e50c5bc322d7eb0e7b4c25f3a71aa0815",
   "SHVC-1A0N-30", "NTSC", {Rom24Mbit}},
  //Spider-Man & X-Men - Arcade's Revenge (SNS-MN-USA, SNS-MN-0)
  {"63210a91573fa8e19592f2e6c746a400831d804c00453739447d2df32e731df7",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Spider-Man - The Animated Series (SNS-ADME-USA, SNS-ADME-0)
  {"f05d777e3de69aab18d336cac0af07f794f8d00090d085f86cebaed3679cabad",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Spindizzy Worlds (SNS-SX-USA, SNS-SX-0)
  {"fe10238ae42ed9eb4d906a81dd50ebe585140982cdfe266308ce1f16e78e6903",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Sporting News Baseball, The (SNS-AWBE-USA, SNS-AWBE-0)
  {"8d3f20af0be588cf2edc39aee0d96d4085512919a05c0e90a7848e414cc20e42",
   "SHVC-1J3M-20", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Sports Illustrated - Championship Football & Baseball (SNS-LU-USA, SNS-LU-0)
  {"254d17a82a32d8bd231ca3a87d356b65e65cb0229902a69a57c21a4c99bbba1f",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Star Fox (SNS-FO-USA, SNS-FO-0)
  {"3857b5294ea8f7468849437bb2d8271564e8a0ff30774622e9c872bcbd53a84d",
   "SHVC-1C0N5S-01", "NTSC", {Rom8Mbit, Ram256KbitVolatile}},
  //Star Fox (SNS-FO-USA, SNS-FO-2)
  {"82e39dfbb3e4fe5c28044e80878392070c618b298dd5a267e5ea53c8f72cc548",
   "SHVC-1C0N", "NTSC", {Rom8Mbit, Ram256KbitVolatile}},
  //Star Fox - Super Weekend (SNS-FU-USA, SNS-FU-0)
  {"2c0bac12a7866fad1cb306da768a201c12f2520332df1ef51cba1576db21ff06",
   "SHVC-1C0N", "NTSC", {Rom8Mbit, Ram256KbitVolatile}},
  //Star Trek - Deep Space Nine - Crossroads of Time (SNS-A9DE-USA, SNS-A9DE-0)
  {"3a16ad45ae3d89b13c9e53e21c2a4c725ff7cec7fbe7896d538d163f92cb4aac",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Star Trek - Starfleet Academy - Starship Bridge Simulator (SNS-ASTE-USA, SNS-ASTE-0)
  {"b4d0b4a3fd73469f5469dfcc2316e50848ebf0630a225df2969c740759e321f4",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Star Trek - The Next Generation - Future's Past (SNS-XN-USA, SNS-XN-0)
  {"22c907b56ac6f414365801ed375c3fbf75696ce7f34ec89e1724628dc5622957",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Stargate (SNS-AGTE-USA, SNS-AGTE-0)
  {"9ffd95486904804aca1f7068c99f1c9e91c2c0e5474ec758df1a913393571cc7",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Steel Talons (SNS-5S-USA, SNS-5S-0)
  {"91f938b4989215b1cd39635797f23b59b9d7b6d36e583f9eb69d022abe537bfc",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Sterling Sharpe - End 2 End (SNS-AS2E-USA, SNS-AS2E-0)
  {"e3b07a59f969ced91c4579bb459f2c747a6c3f12c45ae4776483ef4830f5f00f",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Stone Protectors (SNS-ASOE-USA, SNS-ASOE-0)
  {"dad9c116283322d5a13fd659874c681582abdff3df182cc4c90511d33fb7110a",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Street Combat (SNS-RA-USA, SNS-RA-0)
  {"b4626cf0c876a124b50f9421c48a7d762e9ed808ad336c799d543d60b484897c",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Street Fighter Alpha 2 (SNS-AUZE-USA, SNS-AUZE-0)
  {"910a29f834199c63c22beddc749baba746da9922196a553255deade59f4fc127",
   "SHVC-1N0N-01", "NTSC", {Rom32Mbit}},
  //Street Fighter II - The World Warrior (SNS-S2-USA, SNS-S2-0)
  {"2b34161e96ef3f0f48cecd67e531a9bb94310652d8686f301bac426e4ab97e77",
   "SHVC-1A0N-10", "NTSC", {Rom16Mbit}},
  //Street Fighter II Turbo - Hyper Fighting (SNS-TI-USA, SNS-TI-0)
  {"3e487f8ba48c0b5e31744e3281d6bce375089db6075c8eb3d9a929376b817381",
   "SHVC-3J0N-01", "NTSC", {Rom20Mbit}},
  //Street Hockey '95 (SNS-AHYE-USA, SNS-AHYE-0)
  {"6756f92fe8e066be4b204cfdc94c1615ba6ece7e78fb5d2c77c81a9d298aa744",
   "SHVC-BJ0N-01", "NTSC", {Rom24Mbit}},
  //Street Racer (SNS-ASRE-USA, SNS-ASRE-0)
  {"d1f61b6bb4bb6879a4fbd2c82d77390c546ee7f821edddc884fb9cc7463ad79b",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Strike Gunner STG (SNS-SG-USA, SNS-SG-0)
  {"05f14e6ed3394d9273e2397769a8acf1a9db646be6066e82269521e8eec53562",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //Stunt Race FX (SNS-CQ-USA, SNS-CQ-1)
  {"c04d80b84514202ff319384ca20641eb0189e975eed5612915bd9c224b2ab30a",
   "SHVC-1CA6B-01", "NTSC", {Rom8Mbit, Ram512Kbit, Osc21440000}},
  //Sunset Riders (SNS-6S-USA, SNS-6S-0)
  {"e9c406d4f773697b9b671e7ddf2207c9d0ab242d7f23e502cdd453fbb264d392",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Super Adventure Island (SNS-H2-USA, SNS-H2-0)
  {"190999122aacc2cff20c5677b3f60ed938d8a36b696d16cc1bf416705efe151e",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //Super Adventure Island II (SNS-E4-USA, SNS-E4-0)
  {"eaf1b83e95d8a04f9a84d4960cf87cc182fc60ef07be35eb8929c4033d6fef67",
   "SHVC-2J3M-11", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Super Alfred Chicken (SNS-8A-USA, SNS-8A-0)
  {"0deb7a91fbe5848f1733ce668daaa49b0dad3d821bacc0791837c1ba15e60d7c",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Super Aquatic Games starring the Aquabats, The (SNS-AU-USA, SNS-AU-0)
  {"b64f9f95fb244feddb3ff50bf0972af88f5d006e9b09050b930374fef8b37862",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Super Baseball 2020 (SNS-SA-USA, SNS-SA-0)
  {"8808783f789ca6413364a7abea240f6f7291b5906026f360ba8cfdd2791fc179",
   "SHVC-2J0N-01", "NTSC", {Rom12Mbit}},
  //Super Baseball Simulator 1.000 (SNS-UB-USA, SNS-UB-0)
  {"1622371a5a4001fff9690323e89b7a8d449cdc3cae6dcd1249f0c7dc8c651d33",
   "SHVC-1A3B-12", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //Super Bases Loaded (SNS-SP-USA, SNS-SP-0)
  {"a8239355631d303ecebfd43fc14e80f148e4ac9937234e29cc87d6f939b033a0",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //Super Bases Loaded 2 (SNS-3D-USA, SNS-3D-0)
  {"327745aceb708d82419c3d2cffdffa78f55df0878bb1786e1b7fc294385f20ba",
   "SHVC-2B3B-01", "NTSC", {Rom12Mbit, Ram64Kbit, DSP1Program, DSP1Data, DSP1Ram, Osc7600000}},
  //Super Bases Loaded 3 - License to Steal (SNS-AB3E-USA, SNS-AB3E-0)
  {"b21a161fed748920e54cd72c54095416b1d999636e0388d7d147884779c52833",
   "SHVC-1A3M-30", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Super Batter Up (SNS-FA-USA, SNS-FA-0)
  {"165938810948f3226f7446978fa36ae8bc781616d95b39cd126d5c8afbf6e2ee",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //Super Battleship (SNS-8B-USA, SNS-8B-0)
  {"1d6573e3db2efab0c98d1940b4171d569348d27a1cc20e80a83094e6c0e66e35",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Super Battletank - War in the Gulf (SNS-SB-USA, SNS-SB-0)
  {"94496e73fc7fdf2f72f16bf2becb0c3935db2ebd97555eac73b63400acbceec6",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //Super Battletank 2 (SNS-2X-USA, SNS-2X-0)
  {"b68e865b0b5fe6af421a171e94fb1cb0006ae3e412b6361f6f858c44adaa304b",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Super Black Bass (SNS-BQ-USA, SNS-BQ-0)
  {"f0913358cb0870c3dcc7f0c0d2d69704874c31a113150eda668c95024c0d6fd9",
   "MAXI-1A0N-30", "NTSC", {Rom8Mbit}},
  //Super Bomberman (SNS-H6-USA, SNS-H6-0)
  {"4efab3f49cbe91ec77b6cba747ddfedfdc0b080c755a8b6ba51234f0676c000f",
   "SHVC-1J0N-10", "NTSC", {Rom4Mbit}},
  //Super Bomberman 2 (SNS-M4-USA, SNS-M4-0)
  {"0a4b4a783a7faf6ada3e1326ecf85de77e8c2a171659b42a78a1fae43f806ca6",
   "SHVC-1J0N-10", "NTSC", {Rom8Mbit}},
  //Super Bonk (SNS-ANKE-USA, SNS-ANKE-0)
  {"21d4a72461d8680cf75cf3b8eba42e13127815bc17b6249d89a5e39beb3f1406",
   "SHVC-2J0N-11", "NTSC", {Rom12Mbit}},
  //Super Bowling (SNS-BW-USA, SNS-BW-0)
  {"946de556b4f877e54e16b5c828db89c038e50349cfd0ddf8ea96b6541f9d70fa",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //Super Buster Brothers (SNS-SN-USA, SNS-SN-0)
  {"5965bde449ff775c1a0d9fd3cf2fb8c51a86b44ad1942dfb5c14a91f103be030",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Super Caesers Palace (SNS-C6-USA, SNS-C6-0)
  {"d42f8c7969b4c434f9ca04ce0080d897877a5e71c2926d309ef5dae93ba25548",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Super Castlevania IV (SNS-AD-USA, SNS-AD-0)
  {"0ef6f4cce5a2273fa49fe1ce724e0048a8e39c91da6b00dbb693fe1ba909177d",
   "MAXI-1A0N-30", "NTSC", {Rom8Mbit}},
  //Super Chase HQ (SNS-QT-USA, SNS-QT-0)
  {"b839253b878821ff00847491d11452e933baaf303f49dd39d22e3a524ea1ff81",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Super Conflict (SNS-CN-USA, SNS-CN-0)
  {"6cbc4db85cb8420020f9edbfd290c0f435b313a59577aca65314d31f8b816620",
   "SHVC-1A1B-06", "NTSC", {Rom8Mbit, Ram16Kbit}},
  //Super Copa (SNS-75-USA, SNS-75-0)
  {"db7d727de86a1ac886ce3c243bf5941910154eaef3be50209187b9711592830d",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Super Double Dragon (SNS-WD-USA, SNS-WD-0)
  {"bcced1be76ef920b562a555696bcb4583d1c8cea4d4b057cab6e0e09be8ef8c4",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //Super Ghouls & Ghosts (SNS-CM-USA, SNS-CM-0)
  {"7468c271d7240cf4e0d08c16e9969a1b1b1caf5adc0e5adc568d93c92651a057",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //Super Goal! 2 (SNS-JV-USA, SNS-JV-0)
  {"d4caa6683ee1b6c70c10fd0555ade33dadcc6551d94e791586e64fd683d8f3a8",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Super Godzilla (SNS-7G-USA, SNS-7G-0)
  {"33dda5838264c93341ef865512e4b86e16fd4a0387eda04e331517bfaecf1c0b",
   "MAXI-1A0N-30", "NTSC", {Rom12Mbit}},
  //Super High Impact (SNS-HX-USA, SNS-HX-0)
  {"d78ff42efdbb0e180777d17b5f7a96e08530ab77f15a99237f60714f7cfe2b74",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Super James Pond (SNS-J5-USA, SNS-J5-0)
  {"3f8efb19eae68f24feb42c018b7dc7a819bfd8d993ab36899681caa7ee94b06e",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Super Mario All-Stars (SNS-4M-USA, SNS-4M-0)
  {"a9e3e57d591e995e8e0dd228b619b6aed42205eaf55316fa8ff33f236b3a32b3",
   "SHVC-2A3B-01", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Super Mario All-Stars + Super Mario World (SNS-5M-USA, SNS-5M-0)
  {"a8806bfe07cd3c9945d9fd3fcea932ae1cd671cab5cae12bb7a2ae726cbf9175",
   "SHVC-BA3M-01", "NTSC", {Rom20Mbit, Ram64Kbit}},
  //Super Mario Kart (SNS-MK-USA, SNS-MK-0)
  {"89ad4ba02a2518ca792cf96b61b36613f86baac92344c9c10d7fab5433bebc16",
   "SHVC-1K1B-01", "NTSC", {Rom4Mbit, Ram16Kbit, DSP1Program, DSP1Data, DSP1Ram, Osc7600000}},
  //Super Mario Kart (SNS-MK-USA, SNS-MK-0)
  {"76d293e5a772eb2f326e173eac62ca323873b1f329f9b935a97ba86974e1fcd5",
   "SHVC-1K1X-10", "NTSC", {Rom4Mbit, Ram16Kbit, DSP1BProgram, DSP1BData, DSP1BRam, Osc7600000}},
  //Super Mario RPG - Legend of the Seven Stars (SNS-ARWE-USA, SNS-ARWE-0)
  {"740646f3535bfb365ca44e70d46ab433467b142bd84010393070bd0b141af853",
   "SHVC-1L5B-11", "NTSC", {Rom32Mbit, Ram256Kbit, InternalRam16KbitVolatile}},
  //Super Mario World (SNS-MW-USA, SNS-MW-0)
  {"0838e531fe22c077528febe14cb3ff7c492f1f5fa8de354192bdff7137c27f5b",
   "SHVC-1A1B-06", "NTSC", {Rom4Mbit, Ram16Kbit}},
  //Super Mario World 2 - Yoshi's Island (SNS-YI-USA, SNS-YI-0)
  {"9b4957466798bbdb5b43a450bbb60b2591ae81d95b891430f62d53ca62e8bc7b",
   "SHVC-1CB5B-01", "NTSC", {Rom16Mbit, Ram256Kbit, Osc21440000}},
  //Super Metroid (SNS-RI-USA, SHVC-RI-0)
  {"12b77c4bc9c1832cee8881244659065ee1d84c70c3d29e6eaf92e6798cc2ca72",
   "SHVC-BA3M-01", "NTSC", {Rom24Mbit, Ram64Kbit}},
  //Super Ninja Boy (SNS-CW-USA, SNS-CW-0)
  {"40b46bb29785fb431b325f22377faa8b099be4d77aecc1f03000b8a4cb589b63",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Super Nova (SNS-DH-USA, SNS-DH-0)
  {"a8acbbd6f8afbf289a6b837da6cd8bd109a00cd38625c956ab8ff739732d9e4f",
   "SHVC-1J0N-01", "NTSC", {Rom8Mbit}},
  //Super Off Road (SNS-OR-USA, SNS-OR-0)
  {"24b687f95bb9737d223738f13c00aeaa7d697fa9e2fd50597b81d0cfa2160daa",
   "SHVC-1A0N-01", "NTSC", {Rom4Mbit}},
  //Super Off Road - The Baja (SNS-R8-USA, SNS-R8-0)
  {"16f9c90d75bd23d0620be00ecf818fcb25c5935d4ee26b1fe17b926f8987aa65",
   "MAXI-1A0N-30", "NTSC", {Rom8Mbit}},
  //Super Pinball - Behind the Mask (SNS-XP-USA, SNS-XP-0)
  {"6bf0e7a7b95613b9d0e5c8cc98eee5d0ac200e88b5d4444ad5cf93d3e8265118",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Super Pinball - Behind the Mask (SNS-XP-USA, SNS-XP-1)
  {"65aff1403838c938d7c6170f3044a2b0317cd2ee13ad79353a4cdd2aa82f4e87",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Super Play Action Football (SNS-SF-USA, SNS-SF-0)
  {"5a4b0c89606f71182fa5552ac476cc3bbda5ddc7d44e33f9184114aaea38020d",
   "SHVC-1A3B-13", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Super Punch-Out!! (SNS-4Q-USA, SNS-4Q-0)
  {"a3d803b8c6b0b6ac55085671040b840f993543915c7f802e14fb651beabe9b63",
   "SHVC-1A3M-21", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Super Putty (SNS-YU-USA, SNS-YU-0)
  {"3dff3513ae6acb85a02b00b9f5adb4757ab97661993bded4f329127a792cef87",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Super R-Type (SNS-SR-USA, SNS-SR-0)
  {"05c7f6461209020785fba33007e1830820aa44ada4b1a6f991d936bf2335b15b",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //Super RBI Baseball (SNS-ARLE-USA, SNS-ARLE-0)
  {"607bfa0f74e57298f59ebe237c2e7b59364024d844534f3befb9ad1301bbedf8",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Super Scope 6 (SNS-LR-USA, SNS-LR-0)
  {"7a8ffaf8bb549b400ec2f0bda9f3c0dbf5852c38618cdb21cd783c368383e2c7",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //Super Slam Dunk (SNS-D9-USA, SNS-D9-0)
  {"e987ceb53cc1407b1ba612b13a7b5391db6c41ea14552c165ae62ad42eeaa0ae",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Super Slap Shot (SNS-ZX-USA, SNS-ZX-0)
  {"c39ebf88af138e87ca5d963ed71a8b7defba3e2bc271d72186d00056e8225721",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Super Smash TV (SNS-TV-USA, SNS-TV-0)
  {"8b75ab4bb1b63c45a56e7a4c5a37c0864f14375ab3131edc33489764426ad888",
   "SHVC-1A0N-01", "NTSC", {Rom4Mbit}},
  //Super Soccer (SNS-FS-USA, SNS-FS-0)
  {"694ad2b34ab808bd8a1aa9dda359594cfd3a5fd9d95d4cf262ccaa0eb57eef67",
   "SHVC-1A0N-01", "NTSC", {Rom4Mbit}},
  //Super Soccer Champ (SNS-HT-USA, SNS-HT-0)
  {"5eb9736d66b3ac730ebbfdd19ef2397282b5f1a62dc0048093e041e23b807741",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //Super Solitaire (SNS-LT-USA, SNS-LT-0)
  {"5985cdad45958a5b8c5967ad39efe51569f560bf237a4e9864f21111082a8500",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Super Star Wars - A New Hope (SNS-V4-USA, SNS-V4-0)
  {"c6bd7239cb2074ff1c471d14535bead6290bba2d7c75b4f03209cb114877b4c8",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Super Star Wars II - The Empire Strikes Back (SNS-E5-USA, SNS-E5-0)
  {"1dd01da68cb61def641389bf3fa87b7a29113c9c8dd172cf303c0f7e03ba6e47",
   "SHVC-2A0N-10", "NTSC", {Rom12Mbit}},
  //Super Star Wars II - The Empire Strikes Back (SNS-E5-USA, SNS-E5-1)
  {"46370b3bd6ff9ee04c425eef0f482f521f3b61bd4b058f2f4e9d322253d7b5de",
   "MAXI-1A0N-30", "NTSC", {Rom12Mbit}},
  //Super Star Wars III - Return of the Jedi (SNS-ARJE-USA, SNS-ARJE-0)
  {"c49be867cdd276703a3ae46a6b17673b9e359af4f9af2329c8eb747120245817",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Super Star Wars III - Return of the Jedi (SNS-ARJE-USA, SNS-ARJE-1)
  {"f7df5cd16ce6624567d1a24e9b9c0b9050ea9b6a9fe5a7973484589637756596",
   "MAXI-1A0N-30", "NTSC", {Rom16Mbit}},
  //Super Street Fighter II - The New Challengers (SNS-XW-USA, SNS-XW-0)
  {"d17cb5c73174060fcbd9cba6c705643f19c3b8be24d0f7ee43aee674ff1ea38e",
   "SHVC-BJ0N-01", "NTSC", {Rom32Mbit}},
  //Super Strike Eagle (SNS-EG-USA, SNS-EG-0)
  {"830c900083cccc6ded74c167c4e257db34df4786ecd6e2f053de454db7d31fe5",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Super Tennis (SNS-ST-USA, SNS-ST-0)
  {"6e45a80ea148654514cb4e8604a0ffcbc726946e70f9e0b9860e36c0f3fa4877",
   "SHVC-1A0N-01", "NTSC", {Rom4Mbit}},
  //Super Troll Islands (SNS-5L-USA, SNS-5L-0)
  {"02cb7f1ed21ed6bfb9eaa0e91df2adb063a9bf4cbd6feb6cd024d676829e227e",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Super Turrican (SNS-TU-USA, SNS-TU-0)
  {"056ac8160363d577e3ffc2f593801b8bb3d024fe4f3a3331b711dc556204949d",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Super Turrican 2 (SNS-A2TE-USA, SNS-A2TE-0)
  {"96da3512a1aa05a40f1e5d61c48932b0d55d9f136d6418b848153a9fecab06de",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Super Valis IV (SNS-VA-USA, SNS-VA-0)
  {"792e615a34ceae5a1b9a4f54c5a5d9b53e39299332fece83e4bceca2c22efb21",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Super Widget (SNS-WI-USA, SNS-WI-0)
  {"62d3d650e956f23f3b221f83c5c5bd204afd0e4f4d9c47a3251962323de96089",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Suzuka 8 Hours (SNS-8H-USA, SNS-8H-0)
  {"dfada65f4497f482d5f81964322d9952f678f50e65418d307d4503f9bf9a32d9",
   "SHVC-1K0N-01", "NTSC", {Rom8Mbit, DSP1Program, DSP1Data, DSP1Ram, Osc7600000}},
  //SWAT Kats - The Radical Squadron (SNS-AK9E-USA, SNS-AK9E-0)
  {"d802715fb4f09d7e499b5b3e577af641598a723dae7cedeaa93943bb53c6edbb",
   "SHVC-1J0N-20", "NTSC", {Rom16Mbit}},
  //Syndicate (SNS-AFYE-USA, SNS-AFYE-0)
  {"c2015d03dd3db08069b2a6ea1ed6b3e1ac1e3a5f804b02295c3cd3717add91ef",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Taz-Mania (SNS-TZ-USA, SNS-TZ-1)
  {"1711fe9010232b41ec406900e5b4ef528dd2beaa97b27d94ed7eef57d63904a0",
   "MAXI-1A0N-30", "NTSC", {Rom8Mbit}},
  //Tecmo Secret of the Stars (SNS-AQ-USA, SNS-AQ-0)
  {"7da4a3cfa5de4bb4722a6e2a42c26aae322b5e668f1645d8c870fb99e6080600",
   "SHVC-2A3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Tecmo Super Baseball (SNS-ATBE-USA, SNS-ATBE-0)
  {"c3cb1d2fd9775aa9d15b7eedd45ad82519b73d47ca166737ed398c748717bcc4",
   "SHVC-2A3M-11", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Tecmo Super Bowl (SNS-7T-USA, SNS-7T-0)
  {"35dd020cf57fc402417ab6e4a6c49866c5a86bba25218c0aaf7ce85cb134bcf8",
   "SHVC-2A3B-01", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Tecmo Super Bowl II - Special Edition (SNS-ASBE-USA, SNS-ASBE-0)
  {"2972057a0087f8239d2523eaa995405f06e5d5ba3a3203b6b50d401379c8ebde",
   "SHVC-1A5M-11", "NTSC", {Rom16Mbit, Ram256Kbit}},
  //Tecmo Super Bowl III - Final Edition (SNS-AW4E-USA, SNS-AW4E-0)
  {"8cfd4c5525f4bd4bba5af7e2323f1e61f27ce97c6d5617cfa685c9276fbf6407",
   "SHVC-1A5M-20", "NTSC", {Rom16Mbit, Ram256Kbit}},
  //Tecmo Super NBA Basketball (SNS-XM-USA, SNS-XM-0)
  {"14bce564f976d1431127259edbcb23c52c79361fed9814d307d627c4650e800e",
   "SHVC-1A3B-13", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Teenage Mutant Ninja Turtles IV - Turtles in Time (SNS-TM-USA, SNS-TM-0)
  {"5b82cdd6f2da56f43680d6a5021faebe2e06036d30602c1a7917aa414cf8b5f4",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //Teenage Mutant Ninja Turtles V - Tournament Fighters (SNS-KY-USA, SNS-KY-0)
  {"849141370f164d6db3e5709da670726f958ce13ffef69319564db3fb0b12c69d",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Terminator (SNS-TN-USA, SNS-TN-0)
  {"bd7074ef4a05d790646abe145ffd2587fb48044e4b730286d807abe102841177",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Terminator 2 - Judgment Day (SNS-TP-USA, SNS-TP-0)
  {"06db3be569a587d79b51bfc684fd2ebdea977863875aedec88218fbb4169c21b",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Terminator 2 - The Arcade Game (SNS-XV-USA, SNS-XV-0)
  {"365f10f9d9f68cc59e769eeb451c417e1ff7415022a625de9976a3b924c0bd61",
   "MAXI-1A0N-30", "NTSC", {Rom8Mbit}},
  //Test Drive II - The Duel (SNS-DL-USA, SNS-DL-0)
  {"c9563cb57314588aa3db22b76dc8acfba3e73733dd3538edd90af5a15595830e",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Tetris & Dr. Mario (SNS-ATFE-USA, SNS-ATFE-0)
  {"3cdebbd8adc4bb6773a7995f542fdac49adefca71cba583255a1c1bf37ac3946",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Tetris 2 (SNS-27-USA, SNS-27-0)
  {"accc836c3adabadc810fbe35702c6a64d50a09f4c672d2734fa58b251d7a20aa",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Tetris 2 (SNS-27-USA, SNS-27-1)
  {"70dea29a928c1625def31c862dc74960e39e587e416b45829efc21f13ebd9630",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Tetris Attack (SNS-AYLE-USA, SNS-AYLE-0)
  {"579bf1a1988d4af06a69cc1d82a2478ebe51940c5ced7f97e83029a24e6aa778",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Thomas the Tank Engine & Friends (SNS-6T-USA, SNS-6T-0)
  {"1121df3f05dd9dbb749f6b785eb9b3eb69968004f9d6ceffa6f84757af2f3702",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Thunder Spirits (SNS-TH-USA, SNS-TH-0)
  {"d50aaa41e153ca356eee16a9deccb1a763ee56ebbe6c80cd28c5ad1db66a5316",
   "SHVC-1A0N-02", "NTSC", {Rom8Mbit}},
  //Tick, The (SNS-ATHE-USA, SNS-ATHE-0)
  {"eb958801fd1f08771e5a0933f7701d633262efbfe8d47de21dda18e3b77670de",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Time Cop (SNS-ATCE-USA, SNS-ATCE-0)
  {"16fb965130e57f37dda2466f23820f091f8b96758aa7e30ba4fd63cb618e5ddb",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Time Slip (SNS-XT-USA, SNS-XT-0)
  {"8e82f98d2e62bc1e5fcf2386c2b5ca54998398220efcedd67858aaaa92289a42",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Time Trax (SNS-X8-USA, SNS-X8-0)
  {"fa7e2b40093f0cc7233cc77e95bbbea2144c8183dec10446590396fffd7cda37",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Timon & Pumbaa's Jungle Games (SNS-AJ9E-USA, SNS-AJ9E-0)
  {"271a67b32b3bb00ceb0f4e7d81494888d0d821635f0f936d481dfbe671567c08",
   "SHVC-1J0N-20", "NTSC", {Rom12Mbit}},
  //Tin Star (SNS-9N-USA, SNS-9N-0)
  {"0503cd93b4d211a825acd47ff3813668b4ce68890c8be2fbfe5ac2b46882dfcf",
   "SHVC-1A1M-11", "NTSC", {Rom16Mbit, Ram16Kbit}},
  //Tiny Toon Adventures - Buster Busts Loose! (SNS-TA-USA, SNS-TA-0)
  {"ba679a11264e9695895a6c17358a41e8459be06166d056811df9c2738fef3d0d",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Tiny Toon Adventures - Wacky Sports Challenge (SNS-5Z-USA, SNS-5Z-0)
  {"f753de4a38bd83f7d937fc7bf5565a3c351a794c113dead8fdee6d86c85633e8",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //TKO Super Championship Boxing (SNS-BX-USA, SNS-BX-0)
  {"08d808e9c5851e4301a38a56b350a20ea9e3adbef51546e87e1785d691d0f2d5",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //TNN Bass Tournament of Champions (SNS-ATNE-USA, SNS-ATNE-0)
  {"ced8c0bc2791ffe47cb9eec03db67567945af8c58b5330326722f1cfca41bf51",
   "SHVC-2J3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Tom and Jerry (SNS-TJ-USA, SNS-TJ-0)
  {"4f500da19dbb1557a7bc0ce14437098c1402478d573fb569303b81c011f86fbf",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Tommy Moe's Winter Extreme - Skiing and Snowboarding (SNS-XS-USA, SNS-XS-0)
  {"d99008d2181986dc7f65228696d940b5d31be8471f166d1ab9b1c14f1503bcfb",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Tony Meola's Sidekicks Soccer (SNS-6K-USA, SNS-6K-0)
  {"e0fbf731550266d79a0b6ca460afd04c8c312f7023b2c9882c4fc3acc3e7932f",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Top Gear (SNS-TR-USA, SNS-TR-0)
  {"ca9889f17f184b3d99a2eaaa82af73e366f03ed00313fdd369e5e023b208e788",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //Top Gear 2 (SNS-2P-USA, SNS-2P-0)
  {"76b2702c4be8b668c1017f2817c280283c275eaa41535bf6ffa2b8d2220b68c6",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Top Gear 3000 (SNS-A3TE-USA, SNS-A3TE-0)
  {"ede60f0d283b6ea3a45308981d99e7c422a0296e5fadde51c6bafd4dcc789ca2",
   "SHVC-1B0N-03", "NTSC", {Rom8Mbit, DSP4Program, DSP4Data, DSP4Ram, Osc7600000}},
  //Total Carnage (SNS-XC-USA, SNS-XC-0)
  {"9bf884be5627d38f060ad7f3a61ea1fea1474d416e1d037d33014ca9d5205c1d",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Toy Story (SNS-AQHE-USA, SNS-AQHE-0)
  {"345e795000e74f51704774edfc8049473461761a65eb47cab710caa29e09897b",
   "SHVC-BJ0N-20", "NTSC", {Rom32Mbit}},
  //Toys - Let the Toy Wars Begin! (SNS-YT-USA, SNS-YT-0)
  {"7a6e5da46b026900fba4584a32ad40d940b9ecf9fccfb11f96a205a914014784",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Troddlers (SNS-TX-USA, SNS-TX-0)
  {"4070a7702dc506a1ceb6f65b5c330b3a162df6f01735c8f206934fd47b810ed4",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Troy Aikman Football (SNS-YQ-USA, SNS-YQ-0)
  {"46fcca4ce29f472afa8519958d256eec347c2dc2da154c95f263a051c5c02dbb",
   "SHVC-2A3M-11", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //True Golf - Wicked 18 (SNS-W8-USA, SNS-W8-0)
  {"dd96a8f4f9c8988301ff710a4c70ebe3bf7914901f3547abe1d5f0dd5c0b921b",
   "SHVC-1A3M-10", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //True Golf Classics - Pebble Beach Golf Links (SNS-GB-USA, SNS-GB-0)
  {"5c7b28bb24bad697156ad444ff23bd15ad6744dbf9899b3cccf2aa36d559d825",
   "SHVC-1A3B-12", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //True Golf Classics - Waialae Country Club (SNS-TG-USA, SNS-TG-0)
  {"72088194a65fc057f2910945a33d9f071682a4cecac8996f0bdabcdb5ef39962",
   "SHVC-1A3B-11", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //True Lies (SNS-ATLE-USA, SNS-ATLE-0)
  {"47dd8ea2d12a6bb2a9774de1d492259fc4fb9f8ec7976383bbfd922532671f6b",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Tuff E Nuff (SNS-TE-USA, SNS-TE-0)
  {"8f62d014f513a7dcbca5aa76cbe476c3e4526100f34913af831bc05dab029bd1",
   "SHVC-2A0N-10", "NTSC", {Rom16Mbit}},
  //Turn and Burn - No-Fly Zone (SNS-ZN-USA, SNS-ZN-0)
  {"e4343c0fadc00ffdc3dc31345068d751eea5d639f826731f08cb81673d508c40",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Twisted Tales of Spike McFang, The (SNS-83-USA, SNS-83-0)
  {"259c25d4613f97f5fa7992900fb583625d7fb912c7ae09fa9def2e682834dc9f",
   "SHVC-1A1M-11", "NTSC", {Rom8Mbit, Ram16Kbit}},
  //Ultima - Runes of Virtue II (SNS-7U-USA, SNS-7U-0)
  {"094555d5720158ee60c9d5ab9a13110192db5ebf0f6cf69abbb59a00bc470345",
   "SHVC-1A1M-11", "NTSC", {Rom8Mbit, Ram16Kbit}},
  //Ultima VI - The False Prophet (SNS-U6-USA, SNS-U6-0)
  {"11659bd8dd620d50400d16042aeb2d0ddb00c7183fc1ecb95b1a34f07db0431b",
   "SHVC-1A3M-20", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Ultima VII - The Black Gate (SNS-7I-USA, SNS-7I-0)
  {"a31af0e39afb55bbc92a5543b504327fbe7e8cd0a5e08626976bed7b65376737",
   "SHVC-1A3M-21", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Ultimate Fighter (SNS-HP-USA, SNS-HP-0)
  {"78bf82963cded9162e25035053c8b1a9f760748ff0beacc230d005204992737d",
   "SHVC-2A0N-11", "NTSC", {Rom12Mbit}},
  //Ultimate Mortal Kombat 3 (SNS-A3ZE-USA, SNS-A3ZE-0)
  {"cb2fdfce61858063bf4c9da4228381c3ec3abe423f4d378cddd174ae4adb261e",
   "SHVC-1J0N-20", "NTSC", {Rom32Mbit}},
  //Ultraman - Towards the Future (SNS-UM-USA, SNS-UM-0)
  {"e9fae4c2e171a1fc4f2bd800abd9e42750aaf7a4db9e40c5b9142e15029500bd",
   "SHVC-1A0N-01", "NTSC", {Rom4Mbit}},
  //UN Squadron (SNS-E8-USA, SNS-E8-0)
  {"0b155a54b6134601fc0791252a63ca73efd522667c3d6fd7a44f5b3c500039d7",
   "SHVC-1A0N-01", "NTSC", {Rom8Mbit}},
  //Uncharted Waters (SNS-QK-USA, SNS-QK-0)
  {"794152fc6f55cb15a0b203fa645ac9fa314a293da999d8ec8b3dda080434d175",
   "SHVC-1A3B-13", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Uncharted Waters - New Horizons (SNS-QL-USA, SNS-QL-0)
  {"64bc4707f422661a66618088887e2363a5f896ea683c58984fffd96dd21ab5f0",
   "SHVC-1J5M-11", "NTSC", {Rom16Mbit, Ram256Kbit}},
  //Uniracers (SNS-4L-USA, SNS-4L-0)
  {"859ec99fdc25dd9b239d9085bf656e4f49c93a32faa5bb248da83efd68ebd478",
   "SHVC-1A3M-21", "NTSC", {Rom16Mbit, Ram64Kbit}},
  //Untouchables, The (SNS-UC-USA, SNS-UC-0)
  {"ecefb4117a6aae117e033c8cc07f0db2797d6be93dd5cdcefc23692a21fae02e",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Urban Strike (SNS-AUSE-USA, SNS-AUSE-0)
  {"dcb33a89fcb8d8ca8f3a467034728ad6375273d8eb51a60418ca51ef745e9b38",
   "MJSC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Utopia - The Creation of a Nation (SNS-UP-USA, SNS-UP-0)
  {"2500d6c846c78bcb729f15535bf2b852a120411891cabaaaa6fc407906d0214e",
   "SHVC-1A3M-10", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //Vegas Stakes (SNS-VS-USA, SNS-VS-0)
  {"78bf9d79fb2ff3f9d03ecc1176d070e53ddaca2c6b0cda69e74c19a4e50b195b",
   "SHVC-1A1B-06", "NTSC", {Rom8Mbit, Ram16Kbit}},
  //Vortex (SNS-4V-USA, SNS-4V-0)
  {"41b5561de9e4984276e52987ea46c5f4fa8526d8141c70c738875a9eb9fe9d70",
   "SHVC-1CA0N5S-01", "NTSC", {Rom4Mbit, Ram256KbitVolatile, Osc21440000}},
  //Wanderers from Ys III (SNS-YS-USA, SNS-YS-0)
  {"b0e74f0fe8d1e7fe2fe404341fea7c68e28f3a0ab78552d5092d413f2ecec417",
   "SHVC-1A3B-12", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //War 2410 (SNS-A2AE-USA, SNS-A2AE-0)
  {"82bba8ae2bb4dbc74a18af31aaec19c368576e4369dd70b396caa5e8729540bb",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //War 3010 - The Revolution (SNS-AZNE-USA, SNS-AZNE-0)
  {"8b12e5e4553fc921c23739d1aec2ed517535ec239daef800f39f602d8473847f",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Wario's Woods (SNS-65-USA, SNS-65-0)
  {"be420715152394e0e4a25ab10931b67f92f910cfcf7793e31dfee1c6334808e5",
   "SHVC-1A3M-21", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Warlock (SNS-AWKE-USA, SNS-AWKE-0)
  {"8579dd352d20589072ed5c026bde7adadd6229d18a022e7cb47cf5602b54015e",
   "SHVC-1A0N-30", "NTSC", {Rom16Mbit}},
  //Warp Speed (SNS-WP-USA, SNS-WP-0)
  {"36ec2f409f08a08f8327570eadcd8960b6a47bf5797441c2df05fcc50c5b762b",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Wayne Gretzky and the NHLPA All-Stars (SNS-AWZE-USA, SNS-AWZE-0)
  {"dd73690dd3165a16580e191c92a497102758f312c759353f685e371755c663a8",
   "SHVC-2A3M-20", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //Wayne's World (SNS-WW-USA, SNS-WW-0)
  {"56ba3d585bf6b701e342d86a0bd164ab0a97dfbd5df46b3a964506842633459c",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //WCW Super Brawl Wrestling (SNS-AWRE-USA, SNS-AWRE-0)
  {"215ab7e576b31462e3284d035006dc638cae06bbfb1af2c5617403b15ab2b25a",
   "SHVC-2A0N-11", "NTSC", {Rom12Mbit}},
  //We're Back! - A Dinosaur's Story (SNS-6D-USA, SNS-6D-0)
  {"e931c3c08f20f78e3a43ad92d16eb472be619abaa17c2d8e2b0fcd5d05dbd74d",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //WeaponLord (SNS-AWDE-USA, SNS-AWDE-0)
  {"0b1ba31ae95b61d7d9a0f5509b5836fff84f60915802e3b3ba1170a5c50a4b71",
   "SHVC-1J0N-20", "NTSC", {Rom24Mbit}},
  //Wheel of Fortune (SNS-WL-USA, SNS-WL-0)
  {"12abf1ba063c120c1a98495a1c85e67a0007aff771ef92adcb94b4a0a2fd5adb",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Wheel of Fortune - Deluxe Edition (SNS-XF-USA, SNS-XF-0)
  {"c7af9e7f3243ba1b5dd81f32f710e60c2ae1d443ecaf7140bf42d71a1b69d8a2",
   "MAXI-1A0N-30", "NTSC", {Rom4Mbit}},
  //Where in the World is Carmen Sandiego (SNS-WX-USA, SNS-WX-0)
  {"1bd3af0125743bf9bbbac6e7dc215fe32c4ff7043a2ee034d56b627e3f6875f0",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Where in Time is Carmen Sandiego (SNS-WN-USA, SNS-WN-0)
  {"e3177f066bf004fd99aef31f2692ba0b412dd280d613dc3f4cf334d97f4c9af8",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Whizz (SNS-AZWE-USA, SNS-AZWE-0)
  {"0a52dc1e7820f5541f53ce0e1e96144fe079af0efe3dae5c2c89d86365feb8b1",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Wild Guns (SNS-4W-USA, SNS-4W-0)
  {"c8f159e2625ac8078535c06857ea28475706da45df494de8e46f50888272cf71",
   "SHVC-1A0N-30", "NTSC", {Rom8Mbit}},
  //Wild Snake (SNS-AWSE-USA, SNS-AWSE-0)
  {"39bb99eddb224de5f0789f807ffef06b9efa2efb7962dced31fb272f986699cd",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Williams Arcade's Greatest Hits (SNS-AW8E-USA, SNS-AW8E-0)
  {"60d01a3f499463156546ecdee18ee3e946b95302ee0b1569decb97f52372d2eb",
   "MAXI-1A0N-30", "NTSC", {Rom4Mbit}},
  //Wing Commander (SNS-WC-USA, SNS-WC-0)
  {"2167fc7c5447b2287668d2f3e4ef1a285361b2292ecc8a4cbd9f966a460ad7a2",
   "SHVC-1A0N-10", "NTSC", {Rom8Mbit}},
  //Wing Commander - The Secret Missions (SNS-2W-USA, SNS-2W-0)
  {"132ca0b6a4888edf7de785d48f4417fac28522646e6c7514f80c5e9ff1438d5f",
   "SHVC-YA0N-01", "NTSC", {Rom8Mbit}},
  //Wings 2 - Aces High (SNS-WG-USA, SNS-WG-0)
  {"c3bcd5c716f96e6359ebcfd85c3e9b07b46c5124bf4010d89ceef5b6f2f868f6",
   "SHVC-1A0N-02", "NTSC", {Rom4Mbit}},
  //Winter Olympic Games - Lillehammer '94 (SNS-W4-USA, SNS-W4-0)
  {"0e834647669783c2b79cc1120c057c870c541079a7abd1eee3f787d59dc3c3eb",
   "SHVC-1J0N-10", "NTSC", {Rom16Mbit}},
  //Wizard of Oz, The (SNS-W6-USA, SNS-W6-0)
  {"025dd3047c474d879e69b91a3918add9cdabedf4182e1c1e10e5f0c13a124bf9",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Wizardry V - Heart of the Maelstrom (SNS-W5-USA, SNS-W5-0)
  {"bc68f40075f9983f5027fe264c3037d1a831e8e76a6c9adb60d10226f6ef005b",
   "SHVC-1A3M-20", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Wolf Child (SNS-WH-USA, SNS-WH-0)
  {"e0165bafeb8d65be08a5a4079f8651104471f450c60794b761b1255853ca2d98",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Wolfenstein 3D (SNS-6W-USA, SNS-6W-0)
  {"9c2b458e8fda5cb437a4c6d28fb430e45c4cfef98420c40546b8e08563a4fc7d",
   "SHVC-1J0N-10", "NTSC", {Rom8Mbit}},
  //Wolverine - Adamantium Rage (SNS-AWXE-USA, SNS-AWXE-0)
  {"44428a3d1c796fbd41da7620e321c45f11cd80a0e5f4ab8c48177106cb960d77",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Wordtris (SNS-WT-USA, SNS-WT-0)
  {"82e2b636e66c4edbae27a5be91a61194ef2881ec93f40d1de93a6153617b12f2",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //World Cup USA '94 (SNS-U4-USA, SNS-U4-0)
  {"86e9d76a8834732e511253d8092727bdbfb409b3d0ff1c06b6b6e481c9a039ef",
   "SHVC-2J3M-11", "NTSC", {Rom12Mbit, Ram64Kbit}},
  //World Heroes (SNS-WZ-USA, SNS-WZ-0)
  {"ea76cfdbb2a555a7b6eff8b466a879f9a9189639416e8c2fb45bf074e695105f",
   "SHVC-2J0N-10", "NTSC", {Rom16Mbit}},
  //World Heroes 2 (SNS-JI-USA, SNS-JI-0)
  {"159d5341d13d6801324e8271f7191c0223617c9d30984676319b2df7937c78c0",
   "SHVC-BA0N-01", "NTSC", {Rom24Mbit}},
  //World League Soccer (SNS-WS-USA, SNS-WS-0)
  {"d4d9f1b41dad7e7a126a9adbe8d86c4b339e120c866156796de1cb0c9a214189",
   "SHVC-1A1B-05", "NTSC", {Rom4Mbit, Ram16Kbit}},
  //World Soccer '94 - Road to Glory (SNS-WO-USA, SNS-WO-0)
  {"2143bbd87ea1c5cfe5eaf46ae39e3ebb11a2e929d05cbb929904037f4d72acfe",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //WWF Raw (SNS-AWFE-USA, SNS-AWFE-0)
  {"0af7b0d3022acd24a1fb15865a076519f7f56e7a4b33f12b6d851b3a91e5388c",
   "SHVC-BJ0N-01", "NTSC", {Rom24Mbit}},
  //WWF Royal Rumble (SNS-WU-USA, SNS-WU-0)
  {"51c53e36ed0b959b0695fc6ef036fa7302d1c995eca35c28261d6f3cb77df0ca",
   "SHVC-1A0N-10", "NTSC", {Rom16Mbit}},
  //WWF Super Wrestlemania (SNS-WF-USA, SNS-WF-0)
  {"0b9abf2fc25a5f07c71f9d8efbb0d0e616c1494060138fbb63f7398e9c26198e",
   "MAXI-1A0N-30", "NTSC", {Rom8Mbit}},
  //WWF Wrestlemania - The Arcade Game (SNS-AWVE-USA, SNS-AWVE-0)
  {"67faa6ed3406a5ab0d7224b811c0960bb36560040ee959bb3304c9293ceaa093",
   "SHVC-1J0N-20", "NTSC", {Rom24Mbit}},
  //X-Kaliber 2097 (SNS-X7-USA, SNS-X7-0)
  {"dc3792e9fe7ef7aaea4ac675a48ad06129dd3ebdd4b96a513bc8241549cbd579",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //X-Men - Mutant Apocalypse (SNS-AXME-USA, SNS-AXME-0)
  {"65fe17fd6b297f52df6ce9812ecb02c3bb1bfda3ebc05a19c4a8decbf9a446ae",
   "MAXI-1J0N-20", "NTSC", {Rom16Mbit}},
  //X-Zone (SNS-XZ-USA, SNS-XZ-0)
  {"93272180090e8418582f69b79c5cee6b28638b9a93192cc4bcd96291a4fca02d",
   "SHVC-1A0N-10", "NTSC", {Rom4Mbit}},
  //Xardion (SNS-XA-USA, SNS-XA-0)
  {"71b69490c78d0bbaf47da25217c5dae295190311aa5df75653c3fac0a1b45358",
   "SHVC-1A3B-12", "NTSC", {Rom8Mbit, Ram64Kbit}},
  //Yoshi's Cookie (SNS-YC-USA, SNS-YC-0)
  {"90ad69a489194aca7ef7b7fd1d30e0105da4934a81ac8b0333ea20f9248df92d",
   "SHVC-1A0N-20", "NTSC", {Rom4Mbit}},
  //Yoshi's Safari (SNS-RH-USA, SNS-RH-0)
  {"12fba2aff04c8e39968e828629ebd16caa314bca397a9418d35fdaffe8188e20",
   "SHVC-YA0N-01", "NTSC", {Rom8Mbit}},
  //Young Merlin (SNS-Y6-USA, SNS-Y6-0)
  {"fbe8926fc0149d3e8e2aec20f15640ea6814f4f4b01c3960f3c477f5f17e890f",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Zero the Kamikaze Squirrel (SNS-AZKE-USA, SNS-AZKE-0)
  {"7d414b7f5941f1eddc35259a22accbbbd7b47c517dfcf8bad86c4dcfa9e50b1e",
   "SHVC-1A0N-20", "NTSC", {Rom16Mbit}},
  //Zombies Ate My Neighbors (SNS-ZA-USA, SNS-ZA-0)
  {"b27e2e957fa760f4f483e2af30e03062034a6c0066984f2e284cc2cb430b2059",
   "SHVC-YA0N-01", "NTSC", {Rom8Mbit}},
  //Zool - Ninja of the 'Nth' Dimension (SNS-Z8-USA, SNS-Z8-0)
  {"25414de02c6805ca62574cfb39c23bf292b3d8c4ff33eb8f212ccdbcd61c5ae3",
   "SHVC-1A0N-20", "NTSC", {Rom8Mbit}},
  //Zoop (SNS-AZPE-USA, SNS-AZPE-0)
  {"a3f1abf2740ff64042d82f7a940fb4269ece57d7c6967571549d8b60b20f305a",
   "SHVC-1J0N-20", "NTSC", {Rom4Mbit}},
};

const Entry bsMemoryGames[] = {
  //BS Memory (JPN)

  //Same Game - Chara Cassette (BSMC-ZS5J-JPN, BSMC-ZS5J-0)
  {"80c34b50817d58820bc8c88d2d9fa462550b4a76372e19c6467cbfbc8cf5d9ef",
   "BSMC-CR-01", "NTSC", {Rom4Mbit}},
  //Same Game - Chara Data Shuu (BSMC-YS5J-JPN, BSMC-YS5J-0)
  {"859c7f7b4771d920a5bdb11f1d247ab6b43fb026594d1062f6f72d32cd340a0a",
   "BSMC-CR-01", "NTSC", {Rom4Mbit}},
  //SD Gundam G Next - Unit & Map Collection (BSMC-ZX3J-JPN, BSMC-ZX3J-0)
  {"c92a15fdd9b0133f9ea69105d0230a3acd1cdeef98567462eca86ea02a959e4e",
   "BSMC-BR-01", "NTSC", {Rom4Mbit}},
};

const Entry sufamiTurboGames[] = {
  //Sufami Turbo (JPN)

  //Bishoujo Senshi Sailor Moon Sailor Stars - Fuwafuwa Panic 2 (SFT-0112-JPN, SAILOR MOON)
  {"f73bda08743565e0bd101632ebbac2d363d703a3ab39d23f49d95217cab29269",
   "PT-911", "NTSC", {Rom8Mbit}},
  //Crayon Shin-chan - Nagagutsu Dobon!! (SFT-0113-JPN, SHINCYAN)
  {"afb3f2a83b5bfcb1b8829b6995f108cc4d64ca322d1ba4a50b83af6e1f2e89bd",
   "PT-911", "NTSC", {Rom4Mbit}},
  //Gegege no Kitarou - Youkai Donjara (SFT-0106-JPN, KITARO DONJYAR)
  {"d93b3a570e7cf343f680ab0768a50b77e3577f9c555007e2de3decd6bc4765c8",
   "PT-911", "NTSC", {Rom4Mbit}},
  //Gekisou Sentai Carranger - Zenkai! Racer Senshi (SFT-0109-JPN, CAR RANGER)
  {"89aecd4e23d8219c8de3e71bb75db3dfe667d51c1eba4ea7239d2f772743d0cc",
   "PT-911", "NTSC", {Rom4Mbit}},
  //Poi Poi Ninja World (SFT-0103-JPN, POI POI NINJYA)
  {"602b20b788640f5743487108a10f3f77bca5ce2d24208b25b1ca498a96eb0d69",
   "PT-911", "NTSC", {Rom4Mbit, Ram16Kbit}},
  //SD Gundam Generation - Axis Senki (SFT-0107-JPN, GUNDAM C)
  {"2a9d7c9a61318861028a73ca03e32a48cff162d76cba36fbaab8690b212efe9b",
   "PT-912", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //SD Gundam Generation - Babylonia Kenkoku Senki (SFT-0108-JPN, GUNDAM D)
  {"60ac017c18f534e8cf24ca7f38e22ce92db95ea6c30b2d59d76f13c4f1c8a6e4",
   "PT-912", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //SD Gundam Generation - Colony Kakutouki (SFT-0111-JPN, GUNDAM F)
  {"e639b5d5d722432b6809ccc6801dc584e1a3016379f34b335ed2dfa73b1ebf69",
   "PT-912", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //SD Gundam Generation - Gryps Senki (SFT-0105-JPN, GUNDAM B)
  {"8547a08ed11fe408eac282a90ac46654bd2e5f49bda3aec8e5edf166a0a4b9af",
   "PT-912", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //SD Gundam Generation - Ichinen Sensouki (SFT-0104-JPN, GUNDAM A)
  {"3e82215bed08274874b30d461fc4a965c6bca932229da5d46d56e36f484d65eb",
   "PT-912", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //SD Gundam Generation - Zanscare Senki (SFT-0110-JPN, GUNDAM E)
  {"5951a58a91d8e397d0a237ccc2b1248e17c7312cb9cc11cbc350200a97b4e021",
   "PT-912", "NTSC", {Rom4Mbit, Ram64Kbit}},
  //SD Ultra Battle - Seven Densetsu (SFT-0102-JPN, ULTRA SEVEN 1)
  {"2fec5f2bc7dee010af10569a3d2bc18715a79a126940800c3eade5abbd625e3f",
   "PT-911", "NTSC", {Rom4Mbit, Ram16Kbit}},
  //SD Ultra Battle - Ultraman Densetsu (SFT-0101-JPN, ULTRA MAN 1)
  {"2bb55214fb668ca603d7b944b14f105dfb10b987a8902d420fe4ae1cb69c1d4a",
   "PT-911", "NTSC", {Rom4Mbit, Ram16Kbit}},
};

//the title of a game listed here replaces the one in its header
const struct {
  const char* sha256;
  const char* title;
} titles[] = {
  {"4362afe51da8a01a67a1c2d6c2545d9e7cbaf8c42fd8f319dd8b61fe328512e1",
   "Super FX voxel demo"},
  {"67c1a4917f4cd0fd704b83330a7e91763736c2d2a10a7e12318fdac54cd9c6c6",
   "Campus Challenge '92"},
  {"6c83ee132db777b306caeb2da6f2cd971735fb06805af55979d99028b33bf659",
   "Campus Challenge '92"},
  {"efa28b9ca1c63d953dacb1f77a50e55c137ed025f2e066282fb3be6412b65489",
   "Campus Challenge '92"},
  {"8727da57fefe7fe91655a1c693892a1272a3cda6f1f57b529e06a6617de6ce39",
   "Campus Challenge '92"},
  {"5443a97e9c40e25821a8fb8c91b63c7bd8c3060d9ff888ee6c573b87b53935f4",
   "PowerFest '94"},
  {"7fa4550886acb4d56b86a848ee1fb92e1cd12b87f1e7c0c510227959c041666f",
   "PowerFest '94"},
};

//How games are known to be played: what goes in each controller port, how
//many can play through a multitap, and where a light gun's aim is off by a
//number of pixels. Most of these games are not among the cartridges above,
//and a Game Boy cartridge played through the Super Game Boy may be listed.
enum : uint8_t {
  None = ID::Device::None,
  Mouse = ID::Device::Mouse,
  Multitap = ID::Device::SuperMultitap,
  SuperScope = ID::Device::SuperScope,
  Justifier = ID::Device::Justifier,
};

const struct {
  const char* sha256;
  uint8_t device[2];
  uint8_t players;
  int8_t x;
  int8_t y;
} inputs[] = {
  //Justifier

  {"0c4038eb0ee37c0faac6a04928b37b5c2f1047ab59c5345da16de48c92db5021", {None, Justifier}, 0, 0, 0},  //Lethal Enforcers (Europe)
  {"fe44f9d0db9f04f704764577b94e5bf2e18bc7a1c4ff1e6bdaca06d49ed6813c", {None, Justifier}, 0, 0, 0},  //Lethal Enforcers (Japan)
  {"3bc5f296c3dbee012e93a5cf25568f9288ce87b34d74085401a560350eaca03f", {None, Justifier}, 0, 0, 0},  //Lethal Enforcers (USA)

  //Mouse

  {"8d9c557e2644ead6ace4d4db21af6bfbbf7b5b707eb6915c29340e294034cc43", {Mouse, None}, 0, 0, 0},  //ACME Animation Factory (Europe)
  {"d07e8802a6d9c777247874e05ec08fce7e0fa1bf122cc1ab9913f7d828e4072b", {Mouse, None}, 0, 0, 0},  //ACME Animation Factory (USA)
  {"0a8cd5101f849ccd4e40d55fdc4edce914b2825b69eb76ec31cf53b59719e79e", {Mouse, None}, 0, 0, 0},  //Advanced Dungeons & Dragons - Eye of the Beholder (USA)
  {"bef02017488bb76fa7ada9bb7719fdf4336fec8e847d6005c8cf244146f90fbd", {Mouse, None}, 0, 0, 0},  //Alice no Paint Adventure (Japan)
  {"333c6c76d518f496968f69cfc288b3995e735c308d153f3425b2100b9539abd6", {Mouse, None}, 0, 0, 0},  //Arkanoid - Doh It Again (Europe)
  {"389c063721688ef098a2023e18350ee653c7c50ace979e84b04ff306bdda7aba", {Mouse, None}, 0, 0, 0},  //Arkanoid - Doh It Again (Japan) (En)
  {"14d3ece30898587eda20c661a4a55ec595ba6352ca1f0bfc177542aa0eef0039", {Mouse, None}, 0, 0, 0},  //Arkanoid - Doh It Again (USA)
  {"74f4d45b40e50329598009007691284e65ca12d544b01f258d4cb2629513c194", {Mouse, None}, 0, 0, 0},  //Asameshimae Nyanko (Japan)
  {"e109d83aef2b734f30391c7e1c3741366f816d8e5f8ccc4e86990b0eafb083e7", {Mouse, None}, 0, 0, 0},  //Bishoujo Senshi Sailor Moon S - Kondo wa Puzzle de Oshioki yo! (Japan)
  {"f09957e032f698bc7c9edabe0928c7544d237f81c19a9b958a1b1ae7261f9682", {Mouse, None}, 0, 0, 0},  //Brandish 2 - Expert (Japan)
  {"a5c447af9d229892816a59f8ac1fa0dd3d7e8989b7b08e9cb496922350109edb", {Mouse, None}, 0, 0, 0},  //Brandish 2 - The Planet Buster (Japan)
  {"aad8c9be1b7a9662256b0c3d76f5b7a273bcd497aa838232d307e9f2e80cf699", {Mouse, None}, 0, 0, 0},  //BreakThru! (USA)
  {"3545306505c463c627bc4ced91ff4413481c945a658860ddc1f6e8e7b4cc6144", {Mouse, None}, 0, 0, 0},  //Cannon Fodder (Europe)
  {"720ce15dfeb56db176259576e9d8aa42a6fb092fdc9a7f37b21ab81c6ef9f14a", {Mouse, None}, 0, 0, 0},  //Civilization - Sekai Shichi Daibunmei (Japan)
  {"898f7b58de2f48ca8246d28b6899a918bc77028f24006d4011b80e5a3fdb50a9", {Mouse, None}, 0, 0, 0},  //Doukyuusei 2 (Japan) (NP)
  {"5d0fafc3debb5fd91126c4e168bae6d6719302974d1ddb18a9b2b34a8666b70a", {Mouse, None}, 0, 0, 0},  //Farland Story 2 (Japan)
  {"a89ff0ed5675597061626a7d3e135619d4d94cc9c8672098772e2250103a3a50", {Mouse, None}, 0, 0, 0},  //Galaxy Robo (Japan)
  {"aba9d3b590c06883a5e1f59eefc04f59343db4b1e6a5881a4d85bd36211ab7cc", {Mouse, None}, 0, 0, 0},  //Hiouden - Mamono-tachi to no Chikai (Japan)
  {"51364bc86ba8f00f0eeb2dcd59c68b42f94595af5ce272e914dedb5fc4ffa191", {Mouse, None}, 0, 0, 0},  //Lemmings 2 - The Tribes (Europe)
  {"e4df36e0a6fcf6d0f8b54d9eb9fead69a59f63d69f28fd3861a33395f3c7f670", {Mouse, None}, 0, 0, 0},  //Lemmings 2 - The Tribes (Japan)
  {"63ecdca7f89b2432ccd57bdb81c0875f6336353f5897f756ef162ab2ec2ee707", {Mouse, None}, 0, 0, 0},  //Lemmings 2 - The Tribes (USA)
  {"c34bc93b4223fb7ac1f8002b99c0c931e9741a639e6d2beb6aeed02f2840b7b4", {Mouse, None}, 0, 0, 0},  //Mario Paint (Europe)
  {"e842cac1a4301be196f1e137fbd1a16866d5c913f24dbca313f4dd8bd7472f45", {Mouse, None}, 0, 0, 0},  //Mario Paint (Japan, USA)
  {"5c2c658d3cd30c5df8058f976ec1ca10af4bed9495f66cb2a1a02d259406c37c", {Mouse, None}, 0, 0, 0},  //Mario Paint (Japan, USA) (Beta)
  {"c51c5930b344f553415d54c3c964c050e1eb6355b10f5966deabb686e70e1750", {Mouse, None}, 0, 0, 0},  //Mario to Wario (Japan)
  {"22b21fb39d40447846f6ff77a07f7b4aba2a7473941ba50c787aae6153b1fb5e", {Mouse, None}, 0, 0, 0},  //Mario's Early Years - Fun with Letters (USA)
  {"57b94f5f576abbe8bd8f5a4eeb6cf927300ec1b5f0596610f3539ba733505c12", {Mouse, None}, 0, 0, 0},  //Mario's Early Years - Fun with Numbers (USA)
  {"c646b1e60e2cd5a2741915f5d3dfe3c17f45ff7283f8052e840bd4354b0990e1", {Mouse, None}, 0, 0, 0},  //Mario's Early Years - Preschool Fun (USA)
  {"fd69a0d63a7c37b227b3c03ac3e04db91e5f3e3650d122dde1bcf4ed237e72f2", {Mouse, None}, 0, 0, 0},  //Mega lo Mania (Europe) (En,Fr,De) (Beta)
  {"d64f4804f898b5cab249f6873a2ba28c37e479de04d3a77f154339b95b8c0f35", {Mouse, None}, 0, 0, 0},  //Mega lo Mania - Jikuu Daisenryaku (Japan)
  {"ee1a030f30f3ab06361921447b3fcf84c987dd13d76e62964e44720e0ec82c56", {Mouse, None}, 0, 0, 0},  //Mega-lo-Mania (Europe) (En,Fr,De)
  {"835ded9479f0e7babae00405d85233d767e82fa247aa1a9cdc14fd1f147b62ef", {Mouse, None}, 0, 0, 0},  //Might and Magic III - Isles of Terra (USA)
  {"9af4bd2b166cae4a1ad61ed1bac1e5219216627488b1ef5c182b49e2ede2e5b9", {Mouse, None}, 0, 0, 0},  //Might and Magic III - Isles of Terra (USA) (Beta)
  {"a5bfdaaf490d834917f7ac23ec115147b4c94bf4c18c62e18c64431d7cc79b01", {Mouse, None}, 0, 0, 0},  //Motoko-chan no Wonder Kitchen (Japan)
  {"a355dc450b47a36169e688e6c2095114c0d90f672a923793fad4a7ac2d43bd08", {Mouse, None}, 0, 0, 0},  //Nobunaga no Yabou - Haouden (Japan)
  {"0328a7f2d6ac255265c83aa4a84ea6b301c14981670fabcfa67c214785079208", {Mouse, None}, 0, 0, 0},  //Nobunaga no Yabou - Haouden (Japan) (Rev 1)
  {"da209c09928834167735fdc2db4f5a9fc134f8f868ae784e750ad80830e95fd9", {Mouse, None}, 0, 0, 0},  //Populous II - Trials of the Olympian Gods (Europe)
  {"6bbd105187426ed12d4af323f5f00c5cec3e91c43d88bf6bbb7f319d5cf24b9c", {Mouse, None}, 0, 0, 0},  //Populous II - Trials of the Olympian Gods (Germany)
  {"9806eb75d16ca44b37069f91a58cb531a3cac3060e78f8f10a2e4a6ab9a33b8c", {Mouse, None}, 0, 0, 0},  //Populous II - Trials of the Olympian Gods (Japan)
  {"c16524c1661c83f9bbe7c55c9ee9b0824b3db85dbfee0a681b57c1c445771131", {Mouse, None}, 0, 0, 0},  //PowerMonger (Europe)
  {"ebd9ec8f595a4c7c1c80a89646953ea1d0703a762b7316f0bee5d61e3a7cd5eb", {Mouse, None}, 0, 0, 0},  //PowerMonger - Mashou no Bouryaku (Japan)
  {"c67e4da7a8a1c3fe44462443ee14144095260b3d85d854d03255eb30d6aa9afa", {Mouse, None}, 0, 0, 0},  //Sangokushi Seishi - Tenbu Spirits (Japan)
  {"3da075284920eeb8cf96754100e03d90d8d1f07cdb9fe987a8ba0f04857d7f4c", {Mouse, None}, 0, 0, 0},  //Sgt. Saunders' Combat! (Japan)
  {"de2d5a952096c5f50368b9270d342aa6e7a39007ffbec27117e182e30ef4cf32", {Mouse, None}, 0, 0, 0},  //Sid Meier's Civilization (USA)
  {"1c05bd2fb48c8951752718c14b31b82be15cd7ffdfc9b22bebe5d00b97a0ac37", {Mouse, None}, 0, 0, 0},  //Sid Meier's Civilization (USA) (Beta)
  {"a4019bff4f243044d416b26ae1ef09ffd8a7d00b239dd67f238b16ab070d7491", {Mouse, None}, 0, 0, 0},  //SimAnt (Japan)
  {"bc26d67330e82f1bfbaaa302867bd36fe3720780c5a366ec0916849c969e2257", {Mouse, None}, 0, 0, 0},  //SimAnt (USA) (Beta)
  {"c0bd1b378337c32047a6b7122a3813beb646e496fbdb1fa5c87ab9856271e4c5", {Mouse, None}, 0, 0, 0},  //SimAnt - The Electronic Ant Colony (USA)
  {"5861a9d22df710b3972878703a12828380b48fc5ceba51afe0cbb5840e7f884b", {Mouse, None}, 0, 0, 0},  //Sound Factory (Japan) (En) (Proto)
  {"2858cfc8b6cd138c69fbf59597d5bacaeb380ec7f284629f98e0a83642f90dfd", {Mouse, None}, 0, 0, 0},  //SpellCraft - Aspects of Valor (USA) (Proto)
  {"301d074e5ca7a9aea3b9cbe55887c1989d3ee6c810255664d46c98b70f2ee600", {Mouse, None}, 0, 0, 0},  //Super Castles (Japan)
  {"dfb1a87549878ec9a0dc6f13b5878edd050262445d4033c84ab8a16feb43fbe6", {Mouse, None}, 0, 0, 0},  //Super Nobunaga no Yabou - Zenkoku Ban (Japan)
  {"6d49b8a1fb3e13d5d24788a95b251dea4aa2a6e5af625c02c8cbbf0598722c40", {Mouse, None}, 0, 0, 0},  //Super Nobunaga no Yabou - Zenkoku Ban (Japan) (Rev 1)
  {"f7b5fe7623f007c7d90c4ea9abde5206a30622eb4f1a374abc862bae98f8ab73", {Mouse, None}, 0, 0, 0},  //Super Solitaire (Europe) (En,Fr,De,Es,It) (Proto)
  {"5985cdad45958a5b8c5967ad39efe51569f560bf237a4e9864f21111082a8500", {Mouse, None}, 0, 0, 0},  //Super Solitaire (USA) (En,Fr,De,Es,It)
  {"e0ca00d3d35f3c8cf23cf1c3f4e72bdf121bc2141d812bde482f09ccae751673", {Mouse, None}, 0, 0, 0},  //Trump Island (Japan)
  {"1c71a112f4206ade88ad93db9457e8df6f5a8e094ba99eceaf80bcfc2d6903e6", {Mouse, None}, 0, 0, 0},  //Tokimeki Memorial - Densetsu no Ki no Shita de (Japan)
  {"61fbf4f4e98eb5c3de94cd614964acec06a9d12405fca141584e82896d8e9249", {Mouse, None}, 0, 0, 0},  //Tokimeki Memorial - Densetsu no Ki no Shita de (Japan) (Rev 1)
  {"9d1d7046884ef627474067aaad964a258994ec84f9386687540375f6894063eb", {Mouse, None}, 0, 0, 0},  //Utopia - The Creation of a Nation (Europe)
  {"eba1023f71c4b0d4b69311dfa1d7833d54bd8cf117653d2b43a8a0dd00f9b007", {Mouse, None}, 0, 0, 0},  //Utopia (Germany)
  {"4c6f4a30a94912fad2587bbe0cfde239eb268b589f695192b9a40da43f64e3c2", {Mouse, None}, 0, 0, 0},  //Utopia (Japan)
  {"2500d6c846c78bcb729f15535bf2b852a120411891cabaaaa6fc407906d0214e", {Mouse, None}, 0, 0, 0},  //Utopia - The Creation of a Nation (USA)
  {"0ab1abbf04d54564cd6cfaba1fb82ea070ea8eec82bf1b25c1e8064d95ef2f5d", {Mouse, None}, 0, 0, 0},  //Utopia - The Creation of a Nation (USA) (Beta)
  {"925400ef2800a20549b707c93ae0ce42f2bc3bce33541b02b235aa37cb0126c2", {Mouse, None}, 0, 0, 0},  //Wonder Project J - Kikai no Shounen Pino (Japan)
  {"5248fc1ca63e43c8a42fc287e274ffd1e6701f6f38ae0344643f344b307b66cb", {Mouse, None}, 0, 0, 0},  //Zico Soccer (Japan)

  //Multitap

  {"ce4b27191d5b60777edc5bc6686ce127270bbf44c3e4d51639bcf75d95922285", {None, Multitap}, 4, 0, 0},  //4-nin Shougi (Japan)
  {"9c9373e2a078ae47469d835fb4750ad0e4a46156c73baf573d3fabd132f5c184", {None, Multitap}, 4, 0, 0},  //Ace o Nerae! (Japan)
  {"b4d068d516fa477d11c6d62e95b7e62adb55197bde3ff0d7a682d85469d73293", {None, Multitap}, 4, 0, 0},  //American Battle Dome (Japan)
  {"79bfb6164749af23372048d2dfa14c16fe6262e582da7594d67fd501ac520f2f", {None, Multitap}, 4, 0, 0},  //Bakukyuu Renpatsu!! Super B-Daman (Japan)
  {"977848128cd984533bbafa6d65a0fc9dee235dd77a2bb2bd25dc708388cb8b93", {None, Multitap}, 4, 0, 0},  //Bakutou Dochers - Bumps-jima wa Oosawagi (Japan)
  {"ff859b44e34f723f5d534ce794d4ba1ef6b6767cffd5cae772a4885204dabfb4", {None, Multitap}, 4, 0, 0},  //Barkley Shut Up and Jam! (Europe)
  {"fe1ad128313b2b9a47f89cf0d95d4c0cc2cb35a817ac5d915ee6c4d98d47d675", {None, Multitap}, 4, 0, 0},  //Barkley Shut Up and Jam! (USA)
  {"5827336e4018476e2a7a3be06eb2a03e9c24e6d04bd9919565f94e3015e7bad8", {None, Multitap}, 4, 0, 0},  //Barkley no Power Dunk (Japan) (En)
  {"5dd35b0956059ef4e2058171772ed78c5d04943668e179c93eeef009a77867bf", {None, Multitap}, 5, 0, 0},  //Battle Cross (Japan)
  {"9abf974db66c80139aeead8ec833e8757cb1bf3c77fe7e3b30407155c7cf33e1", {None, Multitap}, 4, 0, 0},  //Battle Jockey (Japan)
  {"ec2d91e238c26a5ddf7067d104b3b3e2eaee89255377e1eb6c4df8f301300e64", {None, Multitap}, 5, 0, 0},  //Bill Walsh College Football (USA)
  {"ecd772c4a21101d079a795e47abbe00052bef69cc1c854a328f0077016c53311", {None, Multitap}, 4, 0, 0},  //Bomberman B-Daman (Japan)
  {"fa282dd6db7a0d09eaeb761c3bda5898f0157511558d18967771911a5e0eccd6", {None, Multitap}, 4, 0, 0},  //Capcom's Soccer Shootout (USA) (Beta)
  {"fd5761f9dd1f2b87ad11df6085046d0dfcdc3a79139263e47b0cff707966ba51", {None, Multitap}, 4, 0, 0},  //Capcom's Soccer Shootout (USA)
  {"2d60cd40e76d634abe78e9b8f2cc209a602ee47daefa83a2275e4151c92b0442", {None, Multitap}, 4, 0, 0},  //Chibi Maruko-chan - Harikiri 365-nichi no Maki (Japan)
  {"a5620d52076117e714dfe297fa213746f5c8be5c02f4424bb1a1f423e94abd9d", {None, Multitap}, 4, 0, 0},  //Chibi Maruko-chan - Mezase! Minami no Island!! (Japan) (Beta)
  {"e62768e8c0743acca2632a500d4c8463f0f88920d71e8c3a94da4cc3e6f08956", {None, Multitap}, 4, 0, 0},  //Chibi Maruko-chan - Mezase! Minami no Island!! (Japan)
  {"5536cea2da39f2572abe3b0fcf71f8fcd981376b470b174969772aae4a7a1845", {None, Multitap}, 4, 0, 0},  //College Football USA 97 (USA)
  {"71a09d05246668e399d053500a86e1e63f09d3d24579f0e6e14d2b0ee50783c1", {None, Multitap}, 4, 0, 0},  //College Slam (USA) (Beta)
  {"b0be35a0d5e500f4fffca5f2940e0ec52c81ce99dacd773c3ca9cf92f592d943", {None, Multitap}, 4, 0, 0},  //College Slam (USA)
  {"814ce0d932172419ee07a817bbd98bc99119af15ad96095ecbebd5120927fc9f", {None, Multitap}, 4, 0, 0},  //Coron Land (Japan)
  {"3f8f9e00f389969f1cf2f43305273a9feb47fe74273591f55cdb8a65026316ff", {None, Multitap}, 3, 0, 0},  //Crystal Beans from Dungeon Explorer (Japan)
  {"f3f11e8a0ec836822ef4f53a71f5805f950c2301eac4318850b85aa9f84f0869", {None, Multitap}, 4, 0, 0},  //Daibakushou Jinsei Gekijou - Dokidoki Seishun Hen (Japan)
  {"eabda0d5b24e891c09333850560cdd0addf9412fa4d7644661518314d078f8a0", {None, Multitap}, 4, 0, 0},  //Daibakushou Jinsei Gekijou - Ooedo Nikki (Japan)
  {"bc90e2e458b92f1df3d9d70869b3353e34cb6be0df31b8d921aa802b77af9698", {None, Multitap}, 4, 0, 0},  //Daibakushou Jinsei Gekijou - Zukkoke Salaryman Hen (Japan) (Rev 1) (NP)
  {"e738b1a69bbc24f07d532cc05de2b551562f05f6c39f7ef361c17dcc12718968", {None, Multitap}, 4, 0, 0},  //Daibakushou Jinsei Gekijou - Zukkoke Salaryman Hen (Japan)
  {"c453727b572928dcb26088122ad372fb0b6518c5c67442c3a1c6076fbb6c4867", {None, Multitap}, 4, 0, 0},  //Dokapon 3-2-1 - Arashi o Yobu Yuujou (Japan) (Rev 1)
  {"94b312a0ff9ce8dd80ad25bf4d8fc539a597172356109d7b38de95b1cb29bee8", {None, Multitap}, 4, 0, 0},  //Dokapon 3-2-1 - Arashi o Yobu Yuujou (Japan)
  {"753467f4e343a563a1e4f5da43b731968a47cf3fc035f98575134e680a596f27", {None, Multitap}, 3, 0, 0},  //Dragon - The Bruce Lee Story (Europe)
  {"d98d7da1e7636e067563e2e480d7dfbc013b7e9bdf1329fd61c5cacac0293e1d", {None, Multitap}, 3, 0, 0},  //Dragon - The Bruce Lee Story (USA)
  {"7074440bed44c15d79d0020923837b33d5aaca01c25f5a6940d360d754e12427", {None, Multitap}, 5, 0, 0},  //Dream Basketball - Dunk & Hoop (Japan)
  {"702bcd62b72eb3c23453d2155c1bf96f193abd2124858e35ba2c204dab3f15cb", {None, Multitap}, 4, 0, 0},  //Dynamic Stadium (Japan)
  {"3326061160ad12c7aef5176544ec1c8ef2f534a51960ca882dbc7fcb9b1a7384", {None, Multitap}, 5, 0, 0},  //ESPN National Hockey Night (USA)
  {"b296054effb1948039635044bc905fdf8ff53e7a73038fd5d8436a913ea5ad8a", {None, Multitap}, 5, 0, 0},  //Elite Soccer (USA)
  {"1edcceab07d1544dcbd0fd681148b0fbefeea58b7077136fa0c3011973bf34df", {None, Multitap}, 5, 0, 0},  //FIFA - A Caminho Da Copa 98 (Brazil) (En,Fr,De,Es,It,Sv)
  {"067a3e51acbc477aaa40540009280f7e0c21ca2e769dd5201f897e3eab94ac12", {None, Multitap}, 5, 0, 0},  //FIFA - Road to World Cup 98 (Europe) (En,Fr,De,Es,It,Sv) (A8FE)
  {"823556f6bdd379d1f72a45ac51fec02749745d73a5279185612cabee903215ed", {None, Multitap}, 5, 0, 0},  //FIFA - Road to World Cup 98 (Europe) (En,Fr,De,Es,It,Sv) (A8FP)
  {"ea769b616ad5d6f7b0a5e42951c31096191800347dc9fd6c8c9845f2afa95f5b", {None, Multitap}, 5, 0, 0},  //FIFA 97 (Europe) (En,Fr,De,Es,It,Sv)
  {"ce09743d44a54f64862d8c53c11c2c84f2f861ec74c778bd8b05b0a3b07708d6", {None, Multitap}, 5, 0, 0},  //FIFA International Soccer (Europe)
  {"5b655b53186681e4dd317321f1ae24b805805bd42e9eea8da0875b529eafc05b", {None, Multitap}, 5, 0, 0},  //FIFA International Soccer (Japan)
  {"1f454f2ce16fb96ba0b950ceaa098fe6eabed9e4a0e512252debad8fa6bc5ef5", {None, Multitap}, 5, 0, 0},  //FIFA International Soccer (USA)
  {"8d02716cc5d50cd66c661ff3516093e8a1787b91699dc8b802b7ddd2c1a3bb17", {None, Multitap}, 5, 0, 0},  //FIFA Soccer 96 (Europe) (En,Fr,De,Es,It,Sv)
  {"26ff143c2f1a4a16ca838cc4b5555e39bbe7208515dca8f1c4b1a00dec61cf09", {None, Multitap}, 5, 0, 0},  //FIFA Soccer 96 (USA) (En,Fr,De,Es,It,Sv)
  {"c514f855ad377242582952eee95513a2152ebbf6bb5b06bdf9f031fc5ac748ab", {None, Multitap}, 5, 0, 0},  //FIFA Soccer 97 (USA) (En,Fr,De,Es,It,Sv)
  {"ff0a18b8f35c3c941299b31b3d36e88f34b0a121761ac68658087b95aa38376a", {None, Multitap}, 5, 0, 0},  //Fever Pitch Soccer (Europe) (Beta)
  {"20af141280d75c29a0981c6a4decfa1835c3613a47636a4ae0967948a7878f7c", {None, Multitap}, 5, 0, 0},  //Fever Pitch Soccer (Europe) (En,Fr,De,Es,It)
  {"be54a64546816964ab2e94e3ae84af1c480c6ab3cdc3e57999e1c2a16d494810", {None, Multitap}, 4, 0, 0},  //Fighter's History - Mizoguchi Kikiippatsu!! (Japan)
  {"c14487952d49d10924f297cfc860b7748384a22e60fb9519ce908824c0a38758", {None, Multitap}, 4, 0, 0},  //Finalset (Japan) (Beta)
  {"80852b43c60b997ea75d7ae816cb94f01e1f1c4b32f3599fd7b0b4e39203ebbe", {None, Multitap}, 4, 0, 0},  //Finalset (Japan)
  {"192432fa15c623438f80e441d84b13f9e9753e0f0da90006577b08aefe77a9a4", {None, Multitap}, 4, 0, 0},  //FireStriker (USA) (Beta)
  {"6f32355bef68d4ad58822f50074b46bcc9a68357cd2c6a5470c96bf5344f84d8", {None, Multitap}, 4, 0, 0},  //FireStriker (USA)
  {"0395faea846bc829e8ba9bdc63377367b5b3fb1218868840865a1675da48a3dc", {None, Multitap}, 5, 0, 0},  //From TV Animation Slam Dunk - SD Heat Up!! (Japan)
  {"2365407d0c6d835e690f3768d2505228949fb568bfd35761cb84b07a4d83d96d", {None, Multitap}, 5, 0, 0},  //Gambling Hourouki (Japan)
  {"1a52f3f46d630870f0068ef3d8958e5ae5e32b00ef5910c8f9bf20273b69d6f2", {None, Multitap}, 4, 0, 0},  //Ganbare Goemon Kirakira Douchuu - Boku ga Dancer ni Natta Wake (Japan) (Rev 1)
  {"cd705029215592641c2fc0ca0ed55e4fe0fbb44c4ff86a4b7f35c4629c8712c5", {None, Multitap}, 4, 0, 0},  //Ganbare Goemon Kirakira Douchuu - Boku ga Dancer ni Natta Wake (Japan) (Rev 2)
  {"6f0c79c2bf342f33ea265a7343e3f1c163b49c32f6e4a717bf5f3c6fcbf576de", {None, Multitap}, 4, 0, 0},  //Ganbare Goemon Kirakira Douchuu - Boku ga Dancer ni Natta Wake (Japan)
  {"6ebbb4aa1c8c2678acadc608c4b963b3e0eb8cb9d6cf615906668d6c8c1f6044", {None, Multitap}, 5, 0, 0},  //Gekitou Burning Pro Wres (Japan)
  {"c500f921a31759bd35a77dbb126cf3b40fab2ea9eb318d5f18f64ca97157b9a2", {None, Multitap}, 4, 0, 0},  //Go! Go! Dodge League (Japan) (Rev 1)
  {"2d56dd1aafdd1211d8cf86b40374c2eb3bfbde64bf4688c903fcc9faaf906293", {None, Multitap}, 4, 0, 0},  //Go! Go! Dodge League (Japan)
  {"21cd6d749674c55342f5f1a895642d4b58b9bd7eb211f5df3a35dc6c2f5d4501", {None, Multitap}, 4, 0, 0},  //Hammer Lock Wrestling (USA)
  {"9576c4b8f311663979bdac44fe09bd8111ae7c9562490c123f577af5a3e49074", {None, Multitap}, 4, 0, 0},  //Harapeko Bakka (Japan)
  {"4c5e5b4f36e503e44c3d3b75f91e9a009336e4e30fc279e4417f8d5e2efae372", {None, Multitap}, 4, 0, 0},  //Hat Trick Hero 2 (Japan)
  {"9ff6bbcce7dc1f3bded96860a86698cab161d13ee167c57b5b114ac646eea0ea", {None, Multitap}, 5, 0, 0},  //Head-On Soccer (USA)
  {"7356b0b01ac2c5e2bff163449810b6a953703d0c7a946d1924d921360ce3faf0", {None, Multitap}, 5, 0, 0},  //Hebereke no Oishii Puzzle wa Irimasenka (Japan)
  {"e2fd3f68cdbc7c2d5ebf887b1b817fe6c15c2a0ef1d24beb416094d5e59a5ccb", {None, Multitap}, 5, 0, 0},  //Holy Striker (Japan)
  {"1322db2fb59ee5dcf96e5dce6e984831f85c2edc2fcb71c832dd7fc44e86e195", {None, Multitap}, 3, 0, 0},  //Human Grand Prix III - F1 Triple Battle (Japan) (En)
  {"b6bb8fe0dede4c89ca663087b7f483945f25ce734eaeccae167ba1a96ecbc924", {None, Multitap}, 3, 0, 0},  //Human Grand Prix IV - F1 Dream Battle (Japan) (En)
  {"0f6fc06bab813b9654de97fafd4f140368714c58e79130d15046a5a955fc3083", {None, Multitap}, 4, 0, 0},  //Hungry Dinosaurs (Europe)
  {"63ae243b146d0f628afd0bc5f11c32336d78968a6bdb743aa3ffe8d94d0b5baf", {None, Multitap}, 4, 0, 0},  //Inazuma Serve da! Super Beach Volley (Japan)
  {"d1c1948ff656f725f353e0e64401e153cd4c3ca9fc7afc808f7ca9c9c77dd5ce", {None, Multitap}, 4, 0, 0},  //International Superstar Soccer Deluxe (Europe)
  {"d2fe66c1ce66c65ce14e478c94be2e616f9e2cad374b5783a6a64d3c1a99cfa9", {None, Multitap}, 4, 0, 0},  //International Superstar Soccer Deluxe (USA)
  {"61a990cc5726eec18767283f353b3f9e20672c53a901b130356655c5b0d01837", {None, Multitap}, 4, 0, 0},  //Itadaki Street 2 - Neon Sign wa Barairo ni (Japan) (Beta)
  {"36ad8b6dacdc6960a97183c1555c39cb31748671365433e4f304e4662fbcbbd1", {None, Multitap}, 4, 0, 0},  //Itadaki Street 2 - Neon Sign wa Barairo ni (Japan)
  {"750fc8f6cacd1776b0ce88be5b7e862815a71be4439bf42f7f1083fe6514f36e", {None, Multitap}, 4, 0, 0},  //Jissen Kyoutei (Japan)
  {"197e03e86a3a10ceee6aeacd37333305c4bd15cb715f3668a098effbab232c4b", {None, Multitap}, 4, 0, 0},  //J.League Excite Stage '94 (Japan) (Rev 1)
  {"ec9497576f6d60a41205fe28aab6ae769d1a351ec0dd2f55f96a1a0e8826b464", {None, Multitap}, 4, 0, 0},  //J.League Excite Stage '94 (Japan)
  {"a6c407bdc0b53e1080112c50f511967213665a3d419a20f91755cb9431203ef5", {None, Multitap}, 4, 0, 0},  //J.League Excite Stage '95 (Japan) (Demo)
  {"31b612206a37ab860204c99b21758adfb9fb5d7392bb796b0918bb016ecc3356", {None, Multitap}, 4, 0, 0},  //J.League Excite Stage '95 (Japan)
  {"0b70cfaaa8ddbf84f5649a1812f532741c9939760b22548d9078f77517b1d96c", {None, Multitap}, 4, 0, 0},  //J.League Excite Stage '96 (Japan) (Rev 1)
  {"6700b50ffe4d31f4d72f5e7d9c7f922258710bf3f0a9d0bbe1e1cb8e8568ebfb", {None, Multitap}, 4, 0, 0},  //J.League Excite Stage '96 (Japan)
  {"bd9184987874ddf3ae7543fdf693d260792113ee8f11eb10bdb312afa4a8af87", {None, Multitap}, 4, 0, 0},  //J.League Super Soccer '95 - Jikkyou Stadium (Japan)
  {"62557ee2a3fc3b5a3f59431f966eb61bb380ba983ef6c7742cb55cf075f15f6c", {None, Multitap}, 5, 0, 0},  //J.R.R. Tolkien's The Lord of the Rings - Volume 1 (USA)
  {"68c91abde2d2213d6a3f3b79a94c66fe529d97ee79d21c8437b46d0cd1701abf", {None, Multitap}, 5, 0, 0},  //J.R.R. Tolkien's The Lord of the Rings - Volume One (Europe)
  {"16dbf61bd8a400a6a16abcc8468f22c9a4019df77aaad057ca20d76d1fd18137", {None, Multitap}, 5, 0, 0},  //J.R.R. Tolkien's The Lord of the Rings - Volume One (Germany)
  {"9f0c50681390602e5ad66fd733f0eb1f137c3af6585a3af72cecd9208d173952", {None, Multitap}, 5, 0, 0},  //JWP Joshi Pro Wres - Pure Wrestle Queens (Japan)
  {"9f7c861cf2cc2fe5094977efbf26d3e1098b7fcf00294c34f8feae12f68abbf6", {None, Multitap}, 5, 0, 0},  //Jigsaw Party (Japan) (Beta) (1994-03-25)
  {"7f2dbdc09e92bdedaeb4a33b6c4aa6a5b757b0a01479fdc22f9969a13ea7999a", {None, Multitap}, 5, 0, 0},  //Jigsaw Party (Japan)
  {"938b32d1c4ed0f568d17e2bc03eaca4a94a5a6fef68412ff4dbd086a978f16bc", {None, Multitap}, 4, 0, 0},  //Jikkyou Power Pro Wrestling '96 - Max Voltage (Japan)
  {"6cc1fe4b7e20bd6482b4345fd613f54b7d42e202ea74c6526a45c3ca29779aa8", {None, Multitap}, 4, 0, 0},  //Jikkyou World Soccer 2 - Fighting Eleven (Japan) (Beta)
  {"63789562a8cd92cf983c57c2f7f9602771ac0d329308ceb7bf2b3771e276a721", {None, Multitap}, 4, 0, 0},  //Jikkyou World Soccer 2 - Fighting Eleven (Japan) (Rev 1) (NP)
  {"ec64e698ab19833281b77363051b77a0e72504f2d96385b8fbf4e4b120afddc1", {None, Multitap}, 4, 0, 0},  //Jikkyou World Soccer 2 - Fighting Eleven (Japan)
  {"d0095a771eea6ca74a75e47525ca7bd5dd3e016e4d0e79366c454224185f2ca4", {None, Multitap}, 4, 0, 0},  //Jimmy Connors Pro Tennis Tour (Japan)
  {"d248a80247cbe024cbe6e5e38e1100a4d16aebcb8c45b8ea63e6eaf900b0c1e6", {None, Multitap}, 4, 0, 0},  //Kessen! Dokapon Oukoku IV - Densetsu no Yuusha-tachi (Japan)
  {"3d216694c4752c8da6600c7a896b88881297c240815e7577b40d11779a16defc", {None, Multitap}, 3, 0, 0},  //Kingyo Chuuihou! - Tobidase! Game Gakuen (Japan)
  {"c303af05a7ce6561f799b6e6a79e7d98df807fcfd4ca957a8a4a8ede5d9d7aad", {None, Multitap}, 4, 0, 0},  //Kishin Douji Zenki - Tenchi Meidou (Japan)
  {"9dbf4271f8c3d481f8f080a743927fbfb048e85e1e470c03b912877aa306bf3e", {None, Multitap}, 5, 0, 0},  //Kiteretsu Daihyakka - Choujikuu Sugoroku (Japan)
  {"a434d092e46ef27d8d49d887d696c8449313374e307d06ffb725b724eb42f122", {None, Multitap}, 3, 0, 0},  //Kouryaku Casino Bar (Japan)
  {"481e8cf83796cb78255ade5fd9be63cfb5f3af71adfb6a5981eb409fd81e9a21", {None, Multitap}, 4, 0, 0},  //Koushien 3 (Japan)
  {"1ab2a75c418b9246f7caaf90621ef11706c4ebc8341afd62a9124a9d741ba1fd", {None, Multitap}, 4, 0, 0},  //Koushien 4 (Japan)
  {"620f59338c80515e0733b8e95a8f621eb67794a9aa2a3e3bf00f78831a52ff8d", {None, Multitap}, 4, 0, 0},  //Kunio-kun no Dodge Ball Da yo Zenin Shuugou! (Japan)
  {"7605e089904104a6dbccfb4b93f98a9c65be8f07b1cfffeeb839296fed32dd2d", {None, Multitap}, 4, 0, 0},  //Las Vegas Dream in Golden Paradise (Japan)
  {"76ba0fc1f5c1f39354bb3173a600f23915f1191f400f7d525d220b4b3c8d958d", {None, Multitap}, 4, 0, 0},  //Looney Tunes B-Ball (USA)
  {"5ec66298ddb579b35cc5d3df5bfeeee05bdf71347565c7c5f5f3869bf4f1e469", {None, Multitap}, 4, 0, 0},  //Looney Tunes Basketball (Europe)
  {"1d9a539236f9a27c4bf34251894ace5cd5e6d96ef7c505727f63008900483885", {None, Multitap}, 5, 0, 0},  //Madden NFL '94 (Europe)
  {"7e77e196db47e87a5b297e60f0dfa7ce41df8d2d1fdd9152e06628d0b0e586af", {None, Multitap}, 5, 0, 0},  //Madden NFL '94 (USA)
  {"7d6e8c2d20862e00a12d16111152fd74c708115f23f08e38a2b98946ef866012", {None, Multitap}, 5, 0, 0},  //Madden NFL 95 (Europe)
  {"0ad77ae7af231313e1369a52d1622b88e3751aa5ec774628df7071f9e4244abc", {None, Multitap}, 5, 0, 0},  //Madden NFL 95 (USA)
  {"3b34d28067e1259d9ab68f1c342e899fe760d5809e9f6a97eb5c85ef3f5bfebb", {None, Multitap}, 5, 0, 0},  //Madden NFL 96 (USA) (Sample)
  {"3059d86cdc383985c564a7a891fe18e08f5222ead7ede9fa309159d60cde13a1", {None, Multitap}, 5, 0, 0},  //Madden NFL 96 (USA)
  {"6874568d985f65dd817d4b03998e71c8cbacc8d8707411fde7bffee350605a88", {None, Multitap}, 5, 0, 0},  //Madden NFL 97 (USA)
  {"e3c62c9fe55d2311aa6a264f41b45d6cbc7b1b069ed3aa82ee57d381c062547d", {None, Multitap}, 5, 0, 0},  //Madden NFL 98 (USA)
  {"93083254531db6ab0676154785f8e5677b174eacbb8868c38d5008cca5a551e2", {None, Multitap}, 4, 0, 0},  //Micro Machines (Europe)
  {"a2adeb4bf0e7cc943611ac726e5578da404373a79e91436c9bbd15480688b15c", {None, Multitap}, 4, 0, 0},  //Micro Machines (USA)
  {"880bed1dac4c263e2be57943694452bbc172058cc5c14d8d3a9d87120adc2f32", {None, Multitap}, 4, 0, 0},  //Micro Machines 2 - Turbo Tournament (Europe) (Beta)
  {"6cdfde0790b35d553f20186c7e5fff7df5626f3765023d2887673c9b2ea7d281", {None, Multitap}, 4, 0, 0},  //Micro Machines 2 - Turbo Tournament (Europe)
  {"62a04e735c673a41448602db82ee24255e4a82f00ed4f5153123da7fe2de7eba", {None, Multitap}, 4, 0, 0},  //Miracle Casino Paradise (Japan)
  {"9a64b13f0b7858b5579f0fb056645ff9a3ad3a5541601ba7716fc9da3a72de77", {None, Multitap}, 4, 0, 0},  //Mizuki Shigeru no Youkai Hyakkiyakou (Japan)
  {"9fc7a66464e71d0f056fed2b560f527a5af69034c96293a2731107479763a9d8", {None, Multitap}, 4, 0, 0},  //Momotarou Dentetsu Happy (Japan)
  {"69f90b48d79c9b19a3890e31e95704bf00d122629984b2fb2411aa819fbb82f8", {None, Multitap}, 5, 0, 0},  //Monopoly Game 2, The (Japan)
  {"43a66d688f027a2df276a824bec5a4bab281304c4052b992c5b728885748288f", {None, Multitap}, 4, 0, 0},  //Motteke Oh! Dorobou (Japan)
  {"d4052fa16a30acc3fb32400a32c09649cc57370f811253e7f12fe7271e5f7b0a", {None, Multitap}, 4, 0, 0},  //Multi Play Volleyball (Japan)
  {"e98be79dd0a79d3de18a1f6a9aaf4d59da038817946f1b981907790fc922a0f5", {None, Multitap}, 4, 0, 0},  //Muscle Bomber - The Body Explosion (Japan)
  {"a0a148221f800802f3bacb170bd2def6465b3b9d256ae6aa038b7f1c4b7d8141", {None, Multitap}, 4, 0, 0},  //Naruhodo! The World (Japan)
  {"762f914973fe1a7edd452ea928cd27d7e698f2275e16ef44573c764d5d480cde", {None, Multitap}, 4, 0, 0},  //NBA Give 'n Go (Europe)
  {"5874b942f974bb906d8cbc33b601a1faf8f14aee8d0995124c8dc84bb4973808", {None, Multitap}, 4, 0, 0},  //NBA Give 'n Go (USA)
  {"52c84c0da34cc378d50a914036dacc07b11b434cb5aeea5050dbb14dbaf19ddf", {None, Multitap}, 4, 0, 0},  //NBA Hang Time (Europe)
  {"af2fe0627de2bb2672f4f65dcbdaaee22b211275f679f123d5fa5d37fd699363", {None, Multitap}, 4, 0, 0},  //NBA Hang Time (USA)
  {"5f6ec507cca83ea566f5fdc3b9bd4dcdb64ae5abe998efd92f08847451231d00", {None, Multitap}, 4, 0, 0},  //NBA Jam (Europe) (Rev 1)
  {"0611b9d2faca7412289876e735fb92bf945c52332fa5f2c3aca3146d7924cd0e", {None, Multitap}, 4, 0, 0},  //NBA Jam (Europe)
  {"83c7fd76891be6c6254308480204e06317280339d9b52230c489d2bfd734d111", {None, Multitap}, 4, 0, 0},  //NBA Jam (Japan) (En) (Beta)
  {"491aa3d8cd77dc92e0a456d04504a20a499966200f6478ed8ddc5b8c9a888f75", {None, Multitap}, 4, 0, 0},  //NBA Jam (Japan) (En)
  {"4b37a39d77785626feb68cfd22b8433e77ec36152257df8bc673e90b75df0dbd", {None, Multitap}, 4, 0, 0},  //NBA Jam (USA) (Beta 1)
  {"259546ea427ad847043c8c2f870add4d9cd32262d6cd593b24c555cbe7bf38f6", {None, Multitap}, 4, 0, 0},  //NBA Jam (USA) (Beta 2)
  {"3ef9d4b537ea83c8ba9ec8be7aba37ddac22a71c73d0aec46fe8e5a8f5b34a7c", {None, Multitap}, 4, 0, 0},  //NBA Jam (USA) (Rev 1)
  {"0f18c496426bb97fe5e8b91ad5299f0b1c3898ac17047b745c86b167c212ab7a", {None, Multitap}, 4, 0, 0},  //NBA Jam (USA)
  {"65377b1f6dbf1b3258c0554fe54ab0fbe59d6c3f07d3cad1c69ff692e0872b9a", {None, Multitap}, 4, 0, 0},  //NBA Jam - Tournament Edition (Europe)
  {"8d771d0b922c36f0b97a898e2126269f85ef1977a8318424e72afbd9fa37b8d0", {None, Multitap}, 4, 0, 0},  //NBA Jam - Tournament Edition (Japan) (En)
  {"83aa9a45291287c671c151e3f3e39025ab8c2a7da10952f51445122ca7c95f9a", {None, Multitap}, 4, 0, 0},  //NBA Jam - Tournament Edition (USA) (Beta)
  {"b257cffb3484e6be051a56268cb99ee888bd6d3e9c0e8d6d0779ff66c411f6ba", {None, Multitap}, 4, 0, 0},  //NBA Jam - Tournament Edition (USA)
  {"8f926fb6edc16f7883ab0c7b56dffe69012cb1402dec5212cf96cc109aea13c5", {None, Multitap}, 4, 0, 0},  //NBA Jikkyou Basket - Winning Dunk (Japan)
  {"d398a0d20968a277051533dfee21864e08662370636ec76f60276535c0cc797c", {None, Multitap}, 5, 0, 0},  //NBA Live 95 (Europe)
  {"54cb787496247dbc4419fb0001448876fdb606af0ab971049aec309a23148019", {None, Multitap}, 5, 0, 0},  //NBA Live 95 (Japan)
  {"2115c39f0580ce19885b5459ad708eaa80cc80fabfe5a9325ec2280a5bcd7870", {None, Multitap}, 5, 0, 0},  //NBA Live 95 (USA)
  {"5a7006e37b2aedc6f008077c2c5c8f67209dc4d7b63467fc0a2950ce0841feac", {None, Multitap}, 5, 0, 0},  //NBA Live 96 (Europe)
  {"2d6fc4214245684a8f8f9bb553de637b7c660919ec775bfe3baaf74060c9157e", {None, Multitap}, 5, 0, 0},  //NBA Live 96 (USA)
  {"3462c026838143815ae1e7aee6b35069fca1d026c2f81b9e9447a128a72b3f66", {None, Multitap}, 5, 0, 0},  //NBA Live 97 (Europe)
  {"4b945493d28653d5d047a375136ec9792f27e652be4af00e2c03c40369bd6ecf", {None, Multitap}, 5, 0, 0},  //NBA Live 97 (USA)
  {"1d1b257dcf859cc412d3a9521fc58dc876a5917e6a69cd1d960a8e9840454bb4", {None, Multitap}, 5, 0, 0},  //NBA Live 98 (USA)
  {"d297c76efbcd9a528d8ee51025f8774ab2cb6bbc676c24e28592c50f47e71bfc", {None, Multitap}, 5, 0, 0},  //NCAA Final Four Basketball (USA)
  {"8c43b7c2f2ef1fca9237c64c2f4c9e98d1a48940dae500ce8eac71278d34efb3", {None, Multitap}, 4, 0, 0},  //NCAA Football (USA)
  {"1af6d66ab8a69a683ec26e28c955aed3a134a59117866b8f81a0073700dca3d1", {None, Multitap}, 5, 0, 0},  //NFL Quarterback Club '95 (Japan) (En)
  {"9b7a267fd0e72b2c320b75623340e21187129aa86d5250cc6f774bbb4232d323", {None, Multitap}, 5, 0, 0},  //NFL Quarterback Club (Europe)
  {"08fda8e01c780e6d94ff21353ad99e757361666fe6bad38ad4c8eedc1f6a6f82", {None, Multitap}, 5, 0, 0},  //NFL Quarterback Club (USA) (Beta)
  {"6a59115a9958d4a9fa167095505a2ddf222ca6291209d07618319e39a2be8b61", {None, Multitap}, 5, 0, 0},  //NFL Quarterback Club (USA)
  {"5d66bef39fb81c1f40a129764a8d2354e89fd1538a48ee3bd01f03466946382a", {None, Multitap}, 5, 0, 0},  //NFL Quarterback Club 96 (Europe) (Beta)
  {"c638fd84df1899ff3b2cf4067e46ae7691eb3499641dc1645f66ec510f77a22a", {None, Multitap}, 5, 0, 0},  //NFL Quarterback Club 96 (Europe)
  {"5559f3d0b05e950c0b5b03c1d87485e74d09da5acbe86a2df8e1771031c7aadd", {None, Multitap}, 5, 0, 0},  //NFL Quarterback Club 96 (Japan) (En)
  {"f43f8ec546b8060e9d191fca860c38caf5a43eda86a304f0073647c6fad7b2c9", {None, Multitap}, 5, 0, 0},  //NFL Quarterback Club 96 (USA)
  {"b233e9ae343b14fdc881f6148dff7d128e8ea598b6030e6697dc229076a4a50f", {None, Multitap}, 5, 0, 0},  //NHL Hockey '94 (Europe)
  {"9a383416890e1ac966326e6373cc5029e3dc3e58c0c48aefec25fa77780cde6f", {None, Multitap}, 5, 0, 0},  //NHL Pro Hockey '94 (Japan)
  {"c3c07daf5b1655c2e7d8d7453f00fa3c595d59d43d44e9cbb5906ba5067df7d3", {None, Multitap}, 5, 0, 0},  //NHL '94 (USA) (Beta)
  {"5132e1c0d466963e6adc09e8a608ebd90619ab94f7fc908d626bbaf6a99dfa19", {None, Multitap}, 5, 0, 0},  //NHL '94 (USA)
  {"8113c2cedafc8fd5a56c8638ae340fb275f263ff5c5e18d04dc6c3ebc5cfffee", {None, Multitap}, 5, 0, 0},  //NHL 98 (USA)
  {"22d2260de02552b1205aac2ff5a202a4c80532ac28045ef5a058d88279ab758e", {None, Multitap}, 4, 0, 0},  //Natsume Championship Wrestling (USA)
  {"53dd4070e68778a69e0dee5052116e3ff63dd03111a096e1a54f8369949aa0cb", {None, Multitap}, 4, 0, 0},  //Nichibutsu Collection 1 (Japan)
  {"ca85980e19dd6daab5422fa199ca81c144676c24ca0ba05a848c69a1a1c03d04", {None, Multitap}, 5, 0, 0},  //Olympic Summer Games (Europe) (Beta)
  {"d9860f4f9b5e71290c5419b88c49b545f947a35cfe0549c2f32e54f05bc55815", {None, Multitap}, 5, 0, 0},  //Olympic Summer Games (Europe)
  {"a137f4fc1c635f706d10e0c7927e71f52da171ce2d27394ce0deb451b5bed8ae", {None, Multitap}, 5, 0, 0},  //Olympic Summer Games (USA)
  {"4ed6d9e72bde328f9c9ef6413abcbaecd26520b4a3767cb48960077cdce8a849", {None, Multitap}, 4, 0, 0},  //Otoboke Ninja Colosseum (Japan)
  {"c414a4084b3d03aba19496d2efdd68fcf826194d8f1308f5c98e3a7af2fcc063", {None, Multitap}, 4, 0, 0},  //Peace Keepers, The (USA)
  {"a0b39d7fd7c39c5b0f41f3542fb8d2887530ded1c111b4ffb2a863845e704ecc", {None, Multitap}, 5, 0, 0},  //Pieces (USA)
  {"7611e662666a33a9fca7569f26f85faeb687470b0d64ae853de411c0885000f7", {None, Multitap}, 4, 0, 0},  //Planet's Champ TG 3000, The (Japan)
  {"affd775508712c268aeacd1f59c0caf60c8fa799eff55777671ef3f73c6d0a27", {None, Multitap}, 5, 0, 0},  //Puzzle'n Desu! (Japan)
  {"920bbaaf6a32cab5feabb5bc8b2b427dccd53bfd31d0da8acb7ea4e819139e4f", {None, Multitap}, 5, 0, 0},  //Rap Jam - Volume One (USA) (En,Fr,Es)
  {"00e78318926e5cae79bce0535fddd3dccaa732f5c70e43acefc2769a9899eaed", {None, Multitap}, 4, 0, 0},  //Rushing Beat Shura (Japan)
  {"d339cfcf4674dfcf3e1afafe0490dad7360a5d361bf039735fa902e06dfca4c4", {None, Multitap}, 4, 0, 0},  //Saturday Night Slam Masters (Europe)
  {"34e1af0642c85148c5a3dc3c7ab4bcbda13a9fea190934b5526c555fff035651", {None, Multitap}, 4, 0, 0},  //Saturday Night Slam Masters (USA)
  {"80b078358bd91108ea7cbb67e5f1114f447f1c0704ca296a9b369d9f37f4419c", {None, Multitap}, 4, 0, 0},  //Saikyou - Takada Nobuhiko (Japan)
  {"b730adcbb34a19f8fd1c2abe27455cc3256329a9b8a021291e3009ea33004127", {None, Multitap}, 3, 0, 0},  //Secret of Mana (France) (Rev 1)
  {"75a0c1b024cbd600401f3492f25904dea9320c9ff99c53880ba2e288fb8e743e", {None, Multitap}, 3, 0, 0},  //Secret of Mana (France)
  {"1444ab11f96f7750db992e9a4160532b27abede8a7054128c09f448300c91ebf", {None, Multitap}, 3, 0, 0},  //Secret of Mana (Germany)
  {"afb3487057e7eee95b45070a2540b53bd208c0388dd0fd73ce0ad208d9249b03", {None, Multitap}, 3, 0, 0},  //Secret of Mana (USA) (Virtual Console)
  {"4c15013131351e694e05f22e38bb1b3e4031dedac77ec75abecebe8520d82d5f", {None, Multitap}, 3, 0, 0},  //Secret of Mana (USA)
  {"41d997375f1cffc2927d01830d8c69a1b011dcc795c2054eeb2f61305dbf1d69", {None, Multitap}, 3, 0, 0},  //Secret of Mana (United Kingdom)
  {"5702fb6978229e398075cf0d20927b47a5881b572532813557e86b8e9cf63db0", {None, Multitap}, 3, 0, 0},  //Secret of Mana (United Kingdom, Australia) (Rev 1)
  {"ce0d56a8a2d4433dca3387942a915e8a9287233fde04d08456eb80da5e67f66f", {None, Multitap}, 3, 0, 0},  //Secret of Mana (World) (De) (Collection of Mana)
  {"e3c2075bc9f72cfff09b58178bdf02f236e1253da1c0ade00bc984f3faae57b6", {None, Multitap}, 3, 0, 0},  //Secret of Mana (World) (Fr) (Rev 1) (Collection of Mana)
  {"7fd1747eb4333f502d5fe6df7267342e4b4a399ab65b57f0a139e5f9fc02ab9d", {None, Multitap}, 3, 0, 0},  //Seiken Densetsu 2 (Japan)
  {"f1acb9fb0c73b4799b28c26d339823a8c6713106fdf1a15260e75ebb47b376f7", {None, Multitap}, 3, 0, 0},  //Seiken Densetsu 3 (Japan) (Sample)
  {"ae5055bb59aee22ba9e9ac0a3a7d2b03479baeef49c9cf0e06cf470588a6b677", {None, Multitap}, 3, 0, 0},  //Seiken Densetsu 3 (Japan)
  {"7f134e3872d33ee2e7de8b57683ac6d7f4da09f14c3dc54f3103a31c5815c901", {None, Multitap}, 4, 0, 0},  //Shin Nihon Pro Wrestling - Chou Senshi in Tokyo Dome - Fantastic Story (Japan)
  {"a0bb08df10f17b080b8c9d9dddb342939f9a72cf0c7ab0d057bac883999b2ce2", {None, Multitap}, 4, 0, 0},  //Shin Nihon Pro Wrestling Kounin - '94 Battlefield in Tokyo Dome (Japan)
  {"16aba0a06a407e69c74db5b249156606a0927cb12f442c1a301e3589e79a2ab4", {None, Multitap}, 4, 0, 0},  //Shin Nihon Pro Wrestling Kounin - '95 Tokyo Dome Battle 7 (Japan)
  {"64d8d3cd1518375eb579dc74104fef8626b60e6fab771357a2b434f9b3c11a38", {None, Multitap}, 4, 0, 0},  //Shounin yo, Taishi o Idake!! (Japan)
  {"b32b9683b3b598f377900355dd6d8e47819f6ce5f9f7cd85295bb932ee063c19", {None, Multitap}, 4, 0, 0},  //Smash Tennis (Europe) (Beta)
  {"09fdef0c959e7275563f65d8267d95a20104f054e9438e9ac739ef7f46120a2d", {None, Multitap}, 4, 0, 0},  //Smash Tennis (Europe)
  {"c082a1e619e4a6a76b194f937676ccaf9d685ce1e612d6a008b932dfc55707b6", {None, Multitap}, 4, 0, 0},  //Soccer Shootout (Europe)
  {"507262e36070fbacd0c9baaca704201ccf2d251003894301b674eb71326e9adc", {None, Multitap}, 4, 0, 0},  //Sporting News Baseball, The (USA) (Beta)
  {"8d3f20af0be588cf2edc39aee0d96d4085512919a05c0e90a7848e414cc20e42", {None, Multitap}, 4, 0, 0},  //Sporting News Baseball, The (USA)
  {"3a77e59ae3c0e1bce425cd1bf2b8938df89e8ca8c2ebadbfba2e32e638467e81", {None, Multitap}, 4, 0, 0},  //Stardust Suplex (Japan)
  {"e3b07a59f969ced91c4579bb459f2c747a6c3f12c45ae4776483ef4830f5f00f", {None, Multitap}, 5, 0, 0},  //Sterling Sharpe - End 2 End (USA)
  {"40258e92ab741b5b05942caa24edf9cba27ebd391bf08349ae3474c6a637fa46", {None, Multitap}, 4, 0, 0},  //Street Hockey '95 (USA) (Beta)
  {"e724168d80d8111c6cf7b8194d28c784d71f0daffc9cca775462147819b73b21", {None, Multitap}, 4, 0, 0},  //Street Racer (Europe) (Rev 1)
  {"b402bf5eb59d403108a4ad001e352696e61e66fa933e4e813e23311ae398e3a4", {None, Multitap}, 4, 0, 0},  //Street Racer (Europe)
  {"fe27356139bbecc54822f8c62325bb10f24c8bd3bf6ee07813f044faf4e5471f", {None, Multitap}, 4, 0, 0},  //Street Racer (Japan) (En)
  {"16b7476294acfe8846605e1f5faabb37ee970a07460de708efca4bcd785d5ae9", {None, Multitap}, 4, 0, 0},  //Street Racer (USA) (Beta 1)
  {"fdaf53071e931f28f9d6d50fc37c9e3d9e7b4063e35350c633951cdf0eb61e23", {None, Multitap}, 4, 0, 0},  //Street Racer (USA) (Beta 2)
  {"d1f61b6bb4bb6879a4fbd2c82d77390c546ee7f821edddc884fb9cc7463ad79b", {None, Multitap}, 4, 0, 0},  //Street Racer (USA)
  {"6756f92fe8e066be4b204cfdc94c1615ba6ece7e78fb5d2c77c81a9d298aa744", {None, Multitap}, 4, 0, 0},  //Street Sports - Street Hockey '95 (USA)
  {"e4ea27d4ba9c3e979d935339e67e073e12299a3f307dafa9d18d9334cdb5a604", {None, Multitap}, 4, 0, 0},  //Sugoi Hebereke (Japan)
  {"fe6ff4a7a5eb53e8235baa03da80d27262942341942ec3d2f8cdf18fdabf3d1b", {None, Multitap}, 4, 0, 0},  //Sugoro Quest++ - Dicenics (Japan)
  {"ab22f93a2071fc8120fd3db78b2eda44e57e26a574cbdd12a38a7171efd06638", {None, Multitap}, 4, 0, 0},  //Super Bomberman (Europe)
  {"16e580bf4746da668a440842224376e3577427a2b99580d6d6799eadc1a6f548", {None, Multitap}, 4, 0, 0},  //Super Bomberman (Japan)
  {"1d798576c35762d7afc10f6555e76b79c9de5f425681ff70f3af863196a2c9a6", {None, Multitap}, 4, 0, 0},  //Super Bomberman (USA) (Beta) (1993-05-11)
  {"4efab3f49cbe91ec77b6cba747ddfedfdc0b080c755a8b6ba51234f0676c000f", {None, Multitap}, 4, 0, 0},  //Super Bomberman (USA)
  {"404711c682df9b310f8da8555fe581688d0ceaa2397b82713ee92ae12636e96b", {None, Multitap}, 4, 0, 0},  //Super Bomberman - Panic Bomber W (Japan)
  {"dcf9cd8615a08c8050fd102702291808cafaffd428013f2dda3164130b7f08fd", {None, Multitap}, 4, 0, 0},  //Super Bomberman 2 (Europe)
  {"442397be57b3740ca236cfb37633b95f88a2c80dafc94b56a805229793563ce1", {None, Multitap}, 4, 0, 0},  //Super Bomberman 2 (Japan) (Caravan You Taikenban)
  {"4b18d714197767254e64c20e7a71e2666a5c971e9457ea759277e77570327479", {None, Multitap}, 4, 0, 0},  //Super Bomberman 2 (Japan) (En)
  {"5db0af474d588769b4de1f0e968df7669e76a1b9096150459674bf6e4a8f8e62", {None, Multitap}, 4, 0, 0},  //Super Bomberman 2 (USA) (Beta)
  {"0a4b4a783a7faf6ada3e1326ecf85de77e8c2a171659b42a78a1fae43f806ca6", {None, Multitap}, 4, 0, 0},  //Super Bomberman 2 (USA)
  {"3c665283c14f050b60fe9693b12e437288bcd4aa3e56ef25106d503c44e0fda5", {None, Multitap}, 5, 0, 0},  //Super Bomberman 3 (Europe)
  {"44cfa30284bc3a866488d3f8946be8c7f654f2c466f0d6e9e6170a725cf2fa0b", {None, Multitap}, 5, 0, 0},  //Super Bomberman 3 (Japan) (Beta)
  {"d72ca4c66d58a19dba854bc4599baf4541b6abcb9037700d338c26a59d119df1", {None, Multitap}, 5, 0, 0},  //Super Bomberman 3 (Japan)
  {"bdd90b49bf08d0d0a80e4b4ec811084d470355c648c49a28a0e838cbf1ea8f92", {None, Multitap}, 5, 0, 0},  //Super Bomberman 4 (Japan)
  {"5f8e6894f71c62bc5e70485715dbd2e2d8f3c0383ec54211dc5fe180098d0e3f", {None, Multitap}, 5, 0, 0},  //Super Bomberman 5 (Japan) (Caravan Event Ban)
  {"b8ea7591bd957c67cc27955e00609f1d659db9ac91a9bd321750de2ab4d1d676", {None, Multitap}, 5, 0, 0},  //Super Bomberman 5 (Japan)
  {"cbb4d019a02cc7287c3da1223664b4447ae5de60806d8d7253a7bd7eb742eb16", {None, Multitap}, 4, 0, 0},  //Super Casino 2 (Japan)
  {"9d4d4b5a22d0b6a522599bd1b72f626d11018333b9350416d12fd85e0274c101", {None, Multitap}, 4, 0, 0},  //Super Family Tennis (Japan)
  {"db75e29694a5358b2da75f35da91e59ea5ff08e6738d46c875ac72589a1b80c5", {None, Multitap}, 4, 0, 0},  //Super Famista 5 (Japan)
  {"c05f5b3515c27ce5d98773ac95a32e017b7178600cd2a167a6d39ae8f965f2ea", {None, Multitap}, 4, 0, 0},  //Super Final Match Tennis (Japan)
  {"62442d677a3166d33ea73be42d067ab2fae2b8680d98cf53c7b2e891e8e07852", {None, Multitap}, 4, 0, 0},  //Super Fire Pro Wrestling 2 (Japan) (Beta)
  {"1a7ac5cec79e96872d50b8d6ad0e20eab7f011b9daeb4664b04f32facae15466", {None, Multitap}, 4, 0, 0},  //Super Fire Pro Wrestling 2 (Japan)
  {"6ea1008a4c408f92ba1401033da64b50feb397a2d70880aa872f5aec9ab0faf2", {None, Multitap}, 4, 0, 0},  //Super Fire Pro Wrestling III - Easy Type (Japan)
  {"895054bd1e9ae792b3c83d93bd563fb1ecc44656a179b8c9a62faead59042590", {None, Multitap}, 4, 0, 0},  //Super Fire Pro Wrestling III - Final Bout (Japan) (Rev 1)
  {"1d5b375637e164491b07bf6f48c06197d4a7fbdfaa9ab71f86c95ad0a5de595b", {None, Multitap}, 4, 0, 0},  //Super Fire Pro Wrestling III - Final Bout (Japan)
  {"a3153c687216b1721eb44e360cdaf48814f9c35119e848f88978240b678c858d", {None, Multitap}, 4, 0, 0},  //Super Fire Pro Wrestling Special (Japan) (Rev 1)
  {"984701415ae286b81b5fcce7c6b2d1e7598a5740c32be64c4dc81d1a07344ca2", {None, Multitap}, 4, 0, 0},  //Super Fire Pro Wrestling Special (Japan)
  {"f7ea25e515b72a78f58ff5db839217f0123d3b9e586ef12a6c82eab9597d5324", {None, Multitap}, 4, 0, 0},  //Super Fire Pro Wrestling X (Japan)
  {"4decfd480780d91f70f01c70552abd25a8ac0f8f6ceb49d1a5e72ba486203afc", {None, Multitap}, 4, 0, 0},  //Super Fire Pro Wrestling X Premium (Japan)
  {"3a1a2c3d18ef5df4510e9e629928b4497dce8f276f6f94feaca09bd79dd311b0", {None, Multitap}, 4, 0, 0},  //Super Fire Pro Wrestling - Queen's Special (Japan)
  {"6661ef51a0fa7dde2893ca81076a18c80b739490ffefc3b765dd8d8eacdf2678", {None, Multitap}, 4, 0, 0},  //Super Formation Soccer 94 - World Cup Edition (Japan)
  {"c1066b14736a686795f4b54f51573e7d937fee68baa58cd5ee98846a3ed484c4", {None, Multitap}, 4, 0, 0},  //Super Formation Soccer 94 - World Cup Final Data (Japan)
  {"f73238b97807fc37911d9e94ad7b671be2746baf11200974e12aeb089b7f3c35", {None, Multitap}, 4, 0, 0},  //Super Formation Soccer 95 - della Serie A (Japan) (UCC Xaqua Version)
  {"5c2f7ebbb68a8e32268f1ac1ecd394471d555a6acd4b72398ca8c5016db589ca", {None, Multitap}, 4, 0, 0},  //Super Formation Soccer 95 - della Serie A (Japan)
  {"ee170250438c22254724f3db7ec0679d702b5278750862cc6fc7ffd23a9ffb14", {None, Multitap}, 4, 0, 0},  //Super Formation Soccer 96 - World Club Edition (Japan)
  {"5f0c65016a62e170ee7d8d5f05bb8f2adda337a7ec14f9dc83d99f815d23c6fd", {None, Multitap}, 4, 0, 0},  //Super Formation Soccer II (Japan)
  {"88c2dd014eda788d561023b0785268d1bcc8b137e8ed562fbeef478b80ff209a", {None, Multitap}, 4, 0, 0},  //Super Hockey '94 (Japan) (En)
  {"4c5b426ea5950b66098ba4377f6a86d091d7af2f4783895086a621aa98811596", {None, Multitap}, 4, 0, 0},  //Super Ice Hockey (Europe)
  {"a7de5a7e18910ce37f0b6edf3d57b3ba933bb038464ecd2c54aec1fd0a3d1906", {None, Multitap}, 4, 0, 0},  //Super Jinsei Game (Japan) (Rev 1)
  {"ec46a9cefadf2d843a75999fe88d4b393e77359dee473f8370c92863593dfb31", {None, Multitap}, 4, 0, 0},  //Super Jinsei Game (Japan)
  {"a7faf508f6432cbe4b9c221ac595b817fa4259fd6f5c5dfca81d2820e26413c3", {None, Multitap}, 4, 0, 0},  //Super Jinsei Game 2 (Japan) (Rev 2)
  {"1e1df3e043919571b62ef8c26a2eacccca58cf2147edee1fa8095df8c280f52b", {None, Multitap}, 4, 0, 0},  //Super Jinsei Game 2 (Japan)
  {"bc8f256486fc83415a4f7e6bd5d7f0d6b0e726765711720438eaca2378e9e23c", {None, Multitap}, 4, 0, 0},  //Super Jinsei Game 3 (Japan) (Rev 1)
  {"057d347dfedd3f05d96ac001c84abcdcf04602d2ccba8db740021234818e3ccc", {None, Multitap}, 4, 0, 0},  //Super Jinsei Game 3 (Japan)
  {"43e4189b4dd641c99fb819abf8c823db9377ffc92a644314bd89662385c8092d", {None, Multitap}, 4, 0, 0},  //Super Kyousouba - Kaze no Sylphid (Japan)
  {"68def3754ee32d6bce8f7e346e4d46dc2861c2c590835f8151c291c78f37b21b", {None, Multitap}, 4, 0, 0},  //Super Momotarou Dentetsu DX (Japan) (JR Nishi-Nihon Presents)
  {"99ef68651d292a8bc57fe4f9d8080d76a46d7f5ae3d498a1278ee81894d70e77", {None, Multitap}, 4, 0, 0},  //Super Momotarou Dentetsu DX (Japan)
  {"6121c9c6cbdca9b912f70c5123a5c4f5b92119e11f92c42818701be8516905f8", {None, Multitap}, 4, 0, 0},  //Super Momotarou Dentetsu III (Japan) (Rev 1)
  {"fb438e0a8a8ccf3a5e73fdcac6f3d508a3e3327b33dcb8aa63bd781b34cd644e", {None, Multitap}, 4, 0, 0},  //Super Momotarou Dentetsu III (Japan) (Rev 2)
  {"97656872bc430178ad7d4efb1318fbe040f09516af10ef154d9fe511614b78a5", {None, Multitap}, 4, 0, 0},  //Super Momotarou Dentetsu III (Japan)
  {"2ab51a85a6a91493f0cab8f54b196a8be0ff23fd2f6b8f6ea6a6fd1b2a79dd7a", {None, Multitap}, 4, 0, 0},  //Super Naxat Open - Golf de Shoubu da Dorabocchan (Japan)
  {"9d1de158e5d8721dd0182a84aa2a9904a475b4979b8a05bab65c5055dd132bd4", {None, Multitap}, 4, 0, 0},  //Super Okumanchouja Game (Japan) (Rev 1) (NP)
  {"ccc82628011ed3fa82a23cbc528850223038a75c7c9b2c98ae1a8b6789bf16a0", {None, Multitap}, 4, 0, 0},  //Super Okumanchouja Game (Japan)
  {"7b58a482b3c941078a333ce01fda3e9c947d0f635ac8e3d0239db89aa9599a1a", {None, Multitap}, 4, 0, 0},  //Super Power League (Japan)
  {"5b7ba076d62b0221df270e3a78e2f73ef0efa4dca54354d5207c38283a9dd45c", {None, Multitap}, 5, 0, 0},  //Super Puyo Puyo Tsuu (Japan)
  {"19f61feaa61c39254243a28d75ad921a39e4ad3de86c2888c7347691e9fb92fa", {None, Multitap}, 5, 0, 0},  //Super Puyo Puyo Tsuu Remix (Japan)
  {"08a68755463f55e250f615af28f9cbcfc77132b4670175017bf012bdeb2cc588", {None, Multitap}, 4, 0, 0},  //Super Tekkyuu Fight! (Japan)
  {"f90b1a9efca0a68deafb5603bb12a19fb15eda94e685857b8c84c2fe6bece8f5", {None, Multitap}, 4, 0, 0},  //Super Tetris 3 (Japan) (En)
  {"0c614381777b3650992982974dfb4f1db27ae2003d08a28c326afbbfc83a3a2f", {None, Multitap}, 4, 0, 0},  //Super Wrestle Angels (Japan)
  {"8083682a3f2c092b09a3407dff3253892ad11b19b860ea56b978e7519017a8b5", {None, Multitap}, 4, 0, 0},  //Takeda Nobuhiro no Super League Soccer (Japan)
  {"4d65ad9924a9efda7f373ba20d153f79649c1e3ea5a839bfa1684fc01501bb1b", {None, Multitap}, 4, 0, 0},  //Tenryuu Genichirou no Pro Wres Revolution (Japan)
  {"1e0fceaa882baac73332465a3906eaafbd362e5aeb1bbcf93a115acab12cdf99", {None, Multitap}, 4, 0, 0},  //Tiny Toon Adventures - Dotabata Daiundoukai (Japan)
  {"f753de4a38bd83f7d937fc7bf5565a3c351a794c113dead8fdee6d86c85633e8", {None, Multitap}, 4, 0, 0},  //Tiny Toon Adventures - Wacky Sports Challenge (USA)
  {"0d9468a64f3e215868679e51cf0cd4cf5e918b157fbd90ef1b1d80d11468d551", {None, Multitap}, 4, 0, 0},  //Tiny Toon Adventures - Wild & Wacky Sports (Europe) (Beta)
  {"55f2c98333a0de9f769e11e15db361bd9f29479257715ecdd9f3ea8364dc7f26", {None, Multitap}, 4, 0, 0},  //Tiny Toon Adventures - Wild & Wacky Sports (Europe) (Rev 1)
  {"41648e6d73bd1b998f5c0737a4e61cd603e574ce4a3439e579d2b74b14390159", {None, Multitap}, 4, 0, 0},  //Tiny Toon Adventures - Wild & Wacky Sports (Europe)
  {"4d7c81b0bad57a4c1c410fae4e58cd95fe25c29d7fb922778530cd457b5502e7", {None, Multitap}, 4, 0, 0},  //Top Gear 3000 (Europe)
  {"6be49983976564f1fd9eff2f14f5bb41d3a0ff48573e39318088ecce286aca62", {None, Multitap}, 4, 0, 0},  //Top Gear 3000 (USA)
  {"fa09d416831cc8d76731556674fdb3990e10daaf9d9097159c4faac5ebed48c6", {None, Multitap}, 4, 0, 0},  //Tower Dream (Japan)
  {"dbf11d4c77b9aa3416f687201d57d71a23bb8fb0b8fe5e9e8212db3fac036631", {None, Multitap}, 5, 0, 0},  //Turbo Toons (Europe)
  {"02301ff1a2154e9d40998f6ff12f5de4cb277373fa3e09719042e1a816bf359f", {None, Multitap}, 5, 0, 0},  //Turbo Toons (Europe) (Proto)
  {"b936ef6c6d1409bd01a5491b55016a3f933f96afbaf0c4162dfaa7bc766b309a", {None, Multitap}, 4, 0, 0},  //Vegas Stakes (Europe)
  {"78bf9d79fb2ff3f9d03ecc1176d070e53ddaca2c6b0cda69e74c19a4e50b195b", {None, Multitap}, 4, 0, 0},  //Vegas Stakes (USA)
  {"99560791eec1707c9140fa9e7495db6c1f7d9ff0fda18b0749827953c406e060", {None, Multitap}, 4, 0, 0},  //Vs. Collection (Japan)
  {"215ab7e576b31462e3284d035006dc638cae06bbfb1af2c5617403b15ab2b25a", {None, Multitap}, 4, 0, 0},  //WCW Super Brawl Wrestling (USA)
  {"b6cd23c50ca09fb5f46445efd710337fdb6cf45a7daa6aebd259a07d3fdab2b0", {None, Multitap}, 4, 0, 0},  //WWF Raw (Europe)
  {"0af7b0d3022acd24a1fb15865a076519f7f56e7a4b33f12b6d851b3a91e5388c", {None, Multitap}, 4, 0, 0},  //WWF Raw (USA)
  {"572574149a326a83d4ae8579d5d123cd589f682a3ae5326c34373c53cb43d839", {None, Multitap}, 5, 0, 0},  //Wedding Peach (Japan)
  {"9cc5659bd2244dca690052ba89005a3bd2f29a7dd338ac20732d40933f55bfd3", {None, Multitap}, 5, 0, 0},  //World Cup Striker (Europe) (En,Fr,De) (Beta)
  {"2eacc934a23315606981d8db80f6b5a72d38746c78adaa35821458baa09cb482", {None, Multitap}, 5, 0, 0},  //World Cup Striker (Europe) (En,Fr,De)
  {"72f0d16a953303cb83dad1a4fae9b9587091ebb75cffa47a993dfa15036f6a60", {None, Multitap}, 5, 0, 0},  //World Cup Striker (Japan)
  {"3a287dbe9508d80b257b38420d9624578835a9d963d9020e267282c95a30633c", {None, Multitap}, 4, 0, 0},  //Yokoyama Mitsuteru Sangokushi Bangi - Sugoroku Eiyuu-ki (Japan)
  {"79af24b2efd4c18584a970840a919cae040fc5a90a053ae72a623e5356d923bd", {None, Multitap}, 4, 0, 0},  //Yuujin no Furi Furi Girls (Japan)
  {"4f3a8912f403c85d1f7c20d0b85c30f1baf47a3b92a93ccb70315340c62085d2", {None, Multitap}, 4, 0, 0},  //Zero 4 Champ RR (Japan) (Rev 1)
  {"cf1f37f2c26df5e6898f53fee65bef8b981f9bd36442a3b777f1f067dc027b6b", {None, Multitap}, 4, 0, 0},  //Zero 4 Champ RR (Japan)
  {"e1d49d3752d120533591b2f7b6d3261e47ee93307466a8a377c2ed550eeb304c", {None, Multitap}, 4, 0, 0},  //Zero 4 Champ RR-Z (Japan)
  {"85f6b7b2eb182f53b00ac3e9e4a86ef8f7496550a0b2f64573ab61f670e30245", {None, Multitap}, 4, 0, 0},  //Bomberman Collection (Japan) (SGB Enhanced)
  {"6d5de1b94660ab41ae82e4130ddb3df44761579a30c7161615a58b2380b20364", {None, Multitap}, 4, 0, 0},  //Bomberman GB (Japan) (SGB Enhanced)
  {"16d6a4650566ede0ec9e3e23a85544737faab4154d6381668e8547047340eee6", {None, Multitap}, 4, 0, 0},  //Bomberman GB (USA, Europe) (SGB Enhanced)
  {"ff5570b2eceea90f9173486779df14b4008910005a10ce935dab20771a3f02ec", {None, Multitap}, 4, 0, 0},  //Bomberman GB 2 (Japan) (SGB Enhanced)
  {"718d721890896b348036b6ff20e7411832c8f8a08a359808f02590dda95955e2", {None, Multitap}, 4, 0, 0},  //Jinsei Game (Japan) (SGB Enhanced)
  {"1af2d4b29552fb2cf141955e1d77f8dd99e856b1f04fbff5240d5a1c3c2c41bf", {None, Multitap}, 4, 0, 0},  //Wario Blast Featuring Bomberman! (USA, Europe) (SGB Enhanced)

  //Super Scope

  {"4d7bdc606113939a1a18c5c05f93c444c723fec8a6613ceeb166e43eabdf24fa", {None, SuperScope}, 0, 0, 0},  //Battle Clash (Europe)
  {"32f42fda0667d9435a2de84c7ce7b067bcbab1164f8f6d837992ad6cfac4f8de", {None, SuperScope}, 0, 0, 0},  //Battle Clash (USA)
  {"0b0f991da7ce4b3c2974d6adf62191ec554db9793c5def14cdfb62b7ae28cc98", {None, SuperScope}, 0, 1, 19},  //Bazooka Blitzkrieg (USA)
  {"d029878c6f1a69e2c600db092461d20e2b6cf6a7e5846a9a58186b2f0e420f6f", {None, SuperScope}, 0, 1, 19},  //Destructive (Japan)
  {"481d4b772fe3504f3881ddd083058b420df002d355acbc2929d273e351b4607c", {None, SuperScope}, 0, 0, 0},  //Hunt for Red October, The (Europe)
  {"ce9b7227d4c24bbba5531bd9596e1656f13f97b6231712f34fb47173ff160adb", {None, SuperScope}, 0, 0, 0},  //Hunt for Red October, The (Japan)
  {"a03528344d40bf800cdbde2dd240b30442cec7aea6026fbbe312a7c36bf0f74a", {None, SuperScope}, 0, 0, 0},  //Hunt for Red October, The (USA)
  {"10d86e4f79d7bf966228067d963a5d2a40e0bddd79885436e3d18e24a2762e95", {None, SuperScope}, 0, 0, 0},  //Metal Combat - Falcon's Revenge (Europe)
  {"d4f2cb6b209db29f7aec62e5a23846681c14665fb007e94d7bcfc7b5611e938b", {None, SuperScope}, 0, 0, 0},  //Metal Combat - Falcon's Revenge (USA)
  {"a6772914f3d0c2fda5bfde855a41f211c89d9452b7bd437b41d69b46727ed6e8", {None, SuperScope}, 0, 0, 0},  //Nintendo Scope 6 (Europe)
  {"5cbed0401734142184166917427d24f9e5f107a7adea665e2f4b4101491ad54b", {None, SuperScope}, 0, 0, 0},  //Operation Thunderbolt (USA)
  {"f22aa756c3ea089c3013f1caee6741cd5c8182275cb488faf52e395d519ec3b0", {None, SuperScope}, 0, 0, 0},  //Space Bazooka (Japan)
  {"fde83367c1caf6edfb41a0c609bacc90084e9808b32ba52b13d204eb59535ab5", {None, SuperScope}, 0, 0, 0},  //Super Scope 6 (Japan)
  {"7a8ffaf8bb549b400ec2f0bda9f3c0dbf5852c38618cdb21cd783c368383e2c7", {None, SuperScope}, 0, 0, 0},  //Super Scope 6 (USA)
  {"d6968f79ec66cec751dcf54a1fd0c7321a8e1b69722d81b10d1969a8415412a6", {None, SuperScope}, 0, 36, -14},  //T2 - The Arcade Game (Europe)
  {"59cb1c07940e965520fd4e8dcd48d9c5c72db60b301606ed376af5b5d0727632", {None, SuperScope}, 0, 36, -14},  //T2 - The Arcade Game (Japan)
  {"365f10f9d9f68cc59e769eeb451c417e1ff7415022a625de9976a3b924c0bd61", {None, SuperScope}, 0, 36, -14},  //T2 - The Arcade Game (USA)
  {"0503cd93b4d211a825acd47ff3813668b4ce68890c8be2fbfe5ac2b46882dfcf", {None, SuperScope}, 0, 0, 0},  //Tin Star (USA)
  {"a6297356fb06f1575b432fae463171f53e3b786fd77b841557547a9117fb52fe", {None, SuperScope}, 0, 40, -7},  //X Zone (Europe)
  {"93272180090e8418582f69b79c5cee6b28638b9a93192cc4bcd96291a4fca02d", {None, SuperScope}, 0, 40, -7},  //X Zone (Japan, USA)
  {"3e609e9dda2afa4a4be9e6b3ac2a835e3ca73c015faa03278fc808703c9d8cfc", {None, SuperScope}, 0, 0, 0},  //Yoshi's Safari (Europe)
  {"12fba2aff04c8e39968e828629ebd16caa314bca397a9418d35fdaffe8188e20", {None, SuperScope}, 0, 0, 0},  //Yoshi's Safari (USA)
  {"c87836c8781bfe1d61540028cc0302a0677a6e0fe460b708ea6bc7d4c6e5e168", {None, SuperScope}, 0, 0, 0},  //Yoshi no Road Hunting (Japan)
};

}

static bool find(const Entry* entry, const Entry* end, const std::string& sha256, Game& game) {
  for (; entry != end; ++entry) {
    if (sha256 != entry->sha256) continue;

    game.board = entry->board;
    game.region = entry->region;

    for (const uint8_t n : entry->parts) {
      if (n == End) break;

      if (!parts[n].type[0]) {
        game.oscillatorList.push_back({parts[n].size});
        continue;
      }

      Game::Memory memory;
      memory.type = parts[n].type;
      memory.size = parts[n].size;
      memory.content = parts[n].content;
      memory.manufacturer = parts[n].manufacturer;
      memory.architecture = parts[n].architecture;
      memory.identifier = parts[n].identifier;
      memory.nonVolatile = parts[n].nonVolatile;
      game.memoryList.push_back(memory);
    }

    return true;
  }

  return false;
}

bool Game::superFamicom(const std::string& sha256, Game& game) {
  if (!find(std::begin(superFamicomGames), std::end(superFamicomGames), sha256, game))
    return false;

  for (const auto& entry : titles) {
    if (sha256 == entry.sha256) game.title = entry.title;
  }

  return true;
}

bool Game::knownInput(const std::string& sha256, Game& game) {
  for (const auto& entry : inputs) {
    if (sha256 != entry.sha256) continue;

    game.input.device[0] = entry.device[0];
    game.input.device[1] = entry.device[1];
    game.input.players = entry.players;
    game.input.x = entry.x;
    game.input.y = entry.y;
    return true;
  }

  return false;
}

bool Game::bsMemory(const std::string& sha256, Game& game) {
  return find(std::begin(bsMemoryGames), std::end(bsMemoryGames), sha256, game);
}

bool Game::sufamiTurbo(const std::string& sha256, Game& game) {
  return find(std::begin(sufamiTurboGames), std::end(sufamiTurboGames), sha256, game);
}

}

//The heuristics: a game that is not listed above is described from the
//header in its ROM.

namespace Heuristics {

static ::SuperFamicom::Game::Memory memory(
  const std::string& type, unsigned size, const std::string& content,
  const std::string& manufacturer = "", const std::string& architecture = "",
  const std::string& identifier = "", bool nonVolatile = true
) {
  ::SuperFamicom::Game::Memory mem;
  mem.type = type;
  mem.size = size;
  mem.content = content;
  mem.manufacturer = manufacturer;
  mem.architecture = architecture;
  mem.identifier = identifier;
  mem.nonVolatile = nonVolatile;
  return mem;
}

BSMemory::BSMemory(std::vector<uint8_t>& dat) : data(dat) {
}

BSMemory::operator bool() const {
  return data.size() >= 0x8000;
}

void BSMemory::game(::SuperFamicom::Game& game) const {
  if(!operator bool()) return;

  game.memoryList.push_back(memory("Flash", data.size(), "Program"));
}

SufamiTurbo::SufamiTurbo(std::vector<uint8_t>& dat) : data(dat) {
}

SufamiTurbo::operator bool() const {
  return data.size() >= 0x20000;
}

void SufamiTurbo::game(::SuperFamicom::Game& game) const {
  if(!operator bool()) return;

  unsigned ramSize = data[0x37] *   0x800;  //  2KB

  game.memoryList.push_back(memory("ROM", data.size(), "Program"));

  if(ramSize)
    game.memoryList.push_back(memory("RAM", ramSize, "Save"));
}

SuperFamicom::SuperFamicom(std::vector<uint8_t>& dat) : data(dat) {
  if((size() & 0x7fff) == 512) {
    //remove header if present
    //nall::memory::move(&dat[0], &dat[512], size() - 512);
    //dat.resize(size() - 512);
    dat.erase(dat.begin(), dat.begin() + 512);
  }

  if(size() < 0x8000) return;  //ignore images too small to be valid

  unsigned LoROM   = scoreHeader(  0x7fb0);
  unsigned HiROM   = scoreHeader(  0xffb0);
  unsigned ExLoROM = scoreHeader(0x407fb0);
  unsigned ExHiROM = scoreHeader(0x40ffb0);
  if(ExLoROM) ExLoROM += 4;
  if(ExHiROM) ExHiROM += 4;

  if(LoROM >= HiROM && LoROM >= ExLoROM && LoROM >= ExHiROM) headerAddress = 0x7fb0;
  else if(HiROM >= ExLoROM && HiROM >= ExHiROM) headerAddress = 0xffb0;
  else if(ExLoROM >= ExHiROM) headerAddress = 0x407fb0;
  else headerAddress = 0x40ffb0;
}

SuperFamicom::operator bool() const {
  return headerAddress;
}

void SuperFamicom::game(::SuperFamicom::Game& game) const {
  if(!operator bool()) return;

  game.title = title();
  game.region = region();
  game.revision = revision();
  game.board = board();

  std::string board = this->board();
  board.erase(board.find_last_not_of("#A") + 1);

  std::istringstream boardstream(board);
  std::vector<std::string> btokens;
  std::string token;

  while (std::getline(boardstream, token, '-')) {
    btokens.push_back(token);
  }
  if (btokens.size() < 2) {
    btokens.push_back("");
  }

  if(unsigned size = romSize()) {
    if(btokens[0] == "SPC7110" && size > 0x100000) {
      game.memoryList.push_back(memory("ROM", 0x100000, "Program"));
      game.memoryList.push_back(memory("ROM", size - 0x100000, "Data"));
    } else if(btokens[0] == "EXSPC7110" && size == 0x700000) {
      //Tengai Maykou Zero (fan translation)
      game.memoryList.push_back(memory("ROM", 0x100000, "Program"));
      game.memoryList.push_back(memory("ROM", 0x500000, "Data"));
      game.memoryList.push_back(memory("ROM", 0x100000, "Expansion"));
    } else {
      game.memoryList.push_back(memory("ROM", size, "Program"));
    }
  }

  if(unsigned size = ramSize()) {
    game.memoryList.push_back(memory("RAM", size, "Save"));
  }

  if(unsigned size = expansionRamSize()) {
    game.memoryList.push_back(memory("RAM", size, "Save"));
  }

  if(0) {
  } else if(btokens[0] == "ARM") {
    game.memoryList.push_back(memory("ROM", 0x20000, "Program", "SETA", "ARM6", firmwareARM()));
    game.memoryList.push_back(memory("ROM", 0x8000, "Data", "SETA", "ARM6", firmwareARM()));
    game.memoryList.push_back(memory("RAM", 0x4000, "Data", "SETA", "ARM6", firmwareARM(), false));
    game.oscillatorList.push_back({21440000});
  } else if(btokens[0] == "BS" && btokens[1] == "MCC") {
    game.memoryList.push_back(memory("RAM", 0x80000, "Download"));
  } else if(btokens[0] == "EXNEC") {
    game.memoryList.push_back(memory("ROM", 0xc000, "Program", "NEC", "uPD96050", firmwareEXNEC()));
    game.memoryList.push_back(memory("ROM", 0x1000, "Data", "NEC", "uPD96050", firmwareEXNEC()));
    game.memoryList.push_back(memory("RAM", 0x1000, "Data", "NEC", "uPD96050", firmwareEXNEC()));
    game.oscillatorList.push_back({firmwareEXNEC() == "ST010" ? 11000000u : 15000000u});
  } else if(btokens[0] == "GB") {
    game.memoryList.push_back(memory("ROM", 0x100, "Boot", "Nintendo", "LR35902", firmwareGB()));
  if(firmwareGB() == "SGB2")
    game.oscillatorList.push_back({20971520});
  } else if(btokens[0] == "GSU") {
  //todo: MARIO CHIP 1 uses CPU oscillator
    game.oscillatorList.push_back({21440000});
  } else if(btokens[0] == "HITACHI") {
    game.memoryList.push_back(memory("ROM", 0xc00, "Data", "Hitachi", "HG51BS169", firmwareHITACHI()));
    game.memoryList.push_back(memory("RAM", 0xc00, "Data", "Hitachi", "HG51BS169", firmwareHITACHI(), false));
    game.oscillatorList.push_back({20000000});
  } else if(btokens[0] == "NEC") {
    game.memoryList.push_back(memory("ROM", 0x1800, "Program", "NEC", "uPD7725", firmwareNEC()));
    game.memoryList.push_back(memory("ROM", 0x800, "Data", "NEC", "uPD7725", firmwareNEC()));
    game.memoryList.push_back(memory("RAM", 0x200, "Data", "NEC", "uPD7725", firmwareNEC(), false));
    game.oscillatorList.push_back({7600000});
  } else if(btokens[0] == "SA1" || btokens[1] == "SA1") {  //SA1-* or BS-SA1-*
    game.memoryList.push_back(memory("RAM", 0x800, "Internal", "", "", "", false));
  }

  if(btokens.back() == "EPSONRTC") {
    game.memoryList.push_back(memory("RTC", 0x10, "Time", "Epson"));
  } else if(btokens.back() == "SHARPRTC") {
    game.memoryList.push_back(memory("RTC", 0x10, "Time", "Sharp"));
  }
}

std::string SuperFamicom::region() const {
  //Unlicensed software (homebrew, ROM hacks, etc) often change the standard region code,
  //and then neglect to change the extended header region code. Thanks to that, we can't
  //decode and display the full game serial + region code.
  return videoRegion();

  // This is commented because it is never actually called
  /*string region;

  char A = data[headerAddress + 0x02];  //game type
  char B = data[headerAddress + 0x03];  //game code
  char C = data[headerAddress + 0x04];  //game code
  char D = data[headerAddress + 0x05];  //region code (new; sometimes ambiguous)
  auto E = data[headerAddress + 0x29];  //region code (old)

  auto valid = [](char n) { return (n >= '0' && n <= '9') || (n >= 'A' && n <= 'Z'); };
  if(data[headerAddress + 0x2a] == 0x33 && valid(A) && valid(B) & valid(C) & valid(D)) {
    nall::string code{A, B, C, D};
    if(D == 'B') region = {"SNS-",  code, "-BRA"};
    if(D == 'C') region = {"SNSN-", code, "-ROC"};
    if(D == 'D') region = {"SNSP-", code, "-NOE"};
    if(D == 'E') region = {"SNS-",  code, "-USA"};
    if(D == 'F') region = {"SNSP-", code, "-FRA"};
    if(D == 'H') region = {"SNSP-", code, "-HOL"};
    if(D == 'I') region = {"SNSP-", code, "-ITA"};
    if(D == 'J') region = {"SHVC-", code, "-JPN"};
    if(D == 'K') region = {"SNSN-", code, "-KOR"};
    if(D == 'N') region = {"SNS-",  code, "-CAN"};
    if(D == 'P') region = {"SNSP-", code, "-EUR"};
    if(D == 'S') region = {"SNSP-", code, "-ESP"};
    if(D == 'U') region = {"SNSP-", code, "-AUS"};
    if(D == 'X') region = {"SNSP-", code, "-SCN"};
  }

  if(!region) {
    if(E == 0x00) region = {"JPN"};
    if(E == 0x01) region = {"USA"};
    if(E == 0x02) region = {"EUR"};
    if(E == 0x03) region = {"SCN"};
    if(E == 0x06) region = {"FRA"};
    if(E == 0x07) region = {"HOL"};
    if(E == 0x08) region = {"ESP"};
    if(E == 0x09) region = {"NOE"};
    if(E == 0x0a) region = {"ITA"};
    if(E == 0x0b) region = {"ROC"};
    if(E == 0x0d) region = {"KOR"};
    if(E == 0x0f) region = {"CAN"};
    if(E == 0x10) region = {"BRA"};
    if(E == 0x11) region = {"AUS"};
    if(E == 0x12) region = {"SCN"};
  }

  return region ? region : "NTSC";*/
}

std::string SuperFamicom::videoRegion() const {
  switch(data[headerAddress + 0x29]) {
    case 0x00: //JPN
    case 0x01: //USA
    case 0x0b: //ROC
    case 0x0d: //KOR
    case 0x0f: //CAN
    case 0x10: //BRA
      return "NTSC";
    default:
      return "PAL";
  }
}

std::string SuperFamicom::revision() const {
  std::string revision;

  char A = data[headerAddress + 0x02];  //game type
  char B = data[headerAddress + 0x03];  //game code
  char C = data[headerAddress + 0x04];  //game code
  char D = data[headerAddress + 0x05];  //region code (new; sometimes ambiguous)
  //auto E = data[headerAddress + 0x29];  //region code (old) // TODO - why unused?
  char F = data[headerAddress + 0x2b] + '0';  //revision code

  auto valid = [](char n) { return (n >= '0' && n <= '9') || (n >= 'A' && n <= 'Z'); };
  if(data[headerAddress + 0x2a] == 0x33 && valid(A) && valid(B) && valid(C) && valid(D)) {
    std::string code; code = A; code += B; code += C; code += D;
    switch(D) {
      case 'B': revision = "SNS-"  + code + "-" + F; break;
      case 'C': revision = "SNSN-" + code + "-" + F; break;
      case 'D': revision = "SNSP-" + code + "-" + F; break;
      case 'E': revision = "SNS-"  + code + "-" + F; break;
      case 'F': revision = "SNSP-" + code + "-" + F; break;
      case 'H': revision = "SNSP-" + code + "-" + F; break;
      case 'I': revision = "SNSP-" + code + "-" + F; break;
      case 'J': revision = "SHVC-" + code + "-" + F; break;
      case 'K': revision = "SNSN-" + code + "-" + F; break;
      case 'N': revision = "SNS-"  + code + "-" + F; break;
      case 'P': revision = "SNSP-" + code + "-" + F; break;
      case 'S': revision = "SNSP-" + code + "-" + F; break;
      case 'U': revision = "SNSP-" + code + "-" + F; break;
      case 'X': revision = "SNSP-" + code + "-" + F; break;
      default: logger.log(Logger::WRN, std::string("Invalid Revision Code: ") + D + "\n"); break;
    }
  }

  if (revision.empty()) {
    std::string code; code = F;
    revision = "1." + code;
  }
  return revision;
}

//format: [slot]-[coprocessor]-[mapper]-[ram]-[rtc]
std::string SuperFamicom::board() const {
  std::string board;

  unsigned mapMode          = data[headerAddress + 0x25];
  unsigned cartridgeTypeLo  = data[headerAddress + 0x26] & 15;
  unsigned cartridgeTypeHi  = data[headerAddress + 0x26] >> 4;
  unsigned cartridgeSubType = data[headerAddress + 0x0f];

  std::string mode;
  switch(mapMode) {
    case 0x20: case 0x30: mode = "LOROM-"; break;
    case 0x21: case 0x31: mode = "HIROM-"; break;
    case 0x22: case 0x32: mode = "SDD1-"; break;
    case 0x23: case 0x33: mode = "SA1-"; break;
    case 0x25: case 0x35: mode = "EXHIROM-"; break;
    case 0x2a: case 0x3a: mode = "SPC7110-"; break;
  }

  //many games will store an extra title character, overwriting the map mode
  //further, ExLoROM mode is unofficial, and lacks a mapping mode value
  if(mode.empty()) {
    switch(headerAddress) {
      case   0x7fb0: mode = "LOROM-"; break;
      case   0xffb0: mode = "HIROM-"; break;
      case 0x407fb0: mode = "EXLOROM-"; break;
      case 0x40ffb0: mode = "EXHIROM-"; break;
    }
  }

  //the Sufami Turbo has the non-descriptive label "ADD-ON BASE CASSETE"
  //(yes, missing a T), and its serial "A9PJ" is shared with
  //Bishoujo Senshi Sailor Moon SuperS - Fuwafuwa Panic (Japan)
  //so we identify it with this embedded string
  std::string sufamiSig = "BANDAI SFC-ADX";
  if (std::string(data.begin(), data.begin() + sufamiSig.length()) == sufamiSig)
    board += "ST-" + mode;

  //this game's title ovewrites the map mode with '!' (0x21), but is a LOROM game
  if(title() == "YUYU NO QUIZ DE GO!GO") mode = "LOROM-";

  if(mode == "LOROM-" && headerAddress == 0x407fb0) mode = "EXLOROM-";

  bool epsonRTC = false;
  bool sharpRTC = false;

  std::string cser = serial();
  const char *cserial = cser.c_str();

  if(serial() == "ZBSJ") {
  //BS-X: Sore wa Namae o Nusumareta Machi no Monogatari (JPN)
    board += "BS-MCC-";
  } else if(serial() == "042J") {
  //Super Game Boy 2
    board += "GB-" + mode;
  } else if(cserial[0] == 'Z' && cserial[3] == 'J') {
    board += "BS-" + mode;
  } else if(cartridgeTypeLo >= 0x3) {
    if(cartridgeTypeHi == 0x0) board += "NEC-" + mode;
    else if(cartridgeTypeHi == 0x1) board += "GSU-";
    else if(cartridgeTypeHi == 0x2) board += "OBC1-" + mode;
    else if(cartridgeTypeHi == 0x3) board += "SA1-";
    else if(cartridgeTypeHi == 0x4) board += "SDD1-";
    else if(cartridgeTypeHi == 0x5) board += mode, sharpRTC = true;
    else if(cartridgeTypeHi == 0xe && cartridgeTypeLo == 0x3) board += "GB-" + mode;
    else if(cartridgeTypeHi == 0xf) {
      if(cartridgeTypeLo == 0x5 && cartridgeSubType == 0x00) board += "SPC7110-";
      else if(cartridgeTypeLo == 0x9 && cartridgeSubType == 0x00) board += "SPC7110-", epsonRTC = true;
      else if(cartridgeSubType == 0x01) board += "EXNEC-" + mode;
      else if(cartridgeSubType == 0x02) board += "ARM-" + mode;
      else if(cartridgeSubType == 0x10) board += "HITACHI-" + mode;
    }
  }
  if(board.empty()) board += mode;

  if(ramSize() || expansionRamSize()) board += "RAM-";
  if(epsonRTC) board += "EPSONRTC-";
  if(sharpRTC) board += "SHARPRTC-";

  board.erase(board.find_last_not_of('-') + 1);

  if((board.rfind(    "LOROM-RAM") == 0) && romSize() <= 0x200000) board += "#A";
  if((board.rfind("NEC-LOROM-RAM") == 0) && romSize() <= 0x100000) board += "#A";

  //Tengai Makyou Zero (fan translation)
  if((board.rfind("SPC7110-") == 0) && data.size() == 0x700000) board = "EX" + board;

  //Breath of Fire Definitive Edition - the patch writes the header byte as
  //SDD1 but the game is not SDD1. Override this and set to LOROM-RAM.
  if(title() == "Breath of Fire" && board == "SDD1-RAM") board = "LOROM-RAM";

  return board;
}

std::string SuperFamicom::title() const {
  std::string label;

  for(unsigned n = 0; n < 0x15; n++) {
    unsigned x = data[headerAddress + 0x10 + n];
    unsigned y = n == 0x14 ? 0 : data[headerAddress + 0x11 + n];

    //null terminator (padding)
    if(x == 0x00 || x == 0xff);

    //ASCII
    else if(x >= 0x20 && x <= 0x7e) label += (char)x;

    //Shift-JIS (half-width katakana)
    else if(x == 0xa1) label += "。";
    else if(x == 0xa2) label += "「";
    else if(x == 0xa3) label += "」";
    else if(x == 0xa4) label += "、";
    else if(x == 0xa5) label += "・";
    else if(x == 0xa6) label += "ヲ";
    else if(x == 0xa7) label += "ァ";
    else if(x == 0xa8) label += "ィ";
    else if(x == 0xa9) label += "ゥ";
    else if(x == 0xaa) label += "ェ";
    else if(x == 0xab) label += "ォ";
    else if(x == 0xac) label += "ャ";
    else if(x == 0xad) label += "ュ";
    else if(x == 0xae) label += "ョ";
    else if(x == 0xaf) label += "ッ";
    else if(x == 0xb0) label += "ー";

    else if(x == 0xb1) label +=                  "ア";
    else if(x == 0xb2) label +=                  "イ";
    else if(x == 0xb3) label += y == 0xde ? "ヴ" : "ウ";
    else if(x == 0xb4) label +=                  "エ";
    else if(x == 0xb5) label +=                  "オ";

    else if(x == 0xb6) label += y == 0xde ? "ガ" : "カ";
    else if(x == 0xb7) label += y == 0xde ? "ギ" : "キ";
    else if(x == 0xb8) label += y == 0xde ? "グ" : "ク";
    else if(x == 0xb9) label += y == 0xde ? "ゲ" : "ケ";
    else if(x == 0xba) label += y == 0xde ? "ゴ" : "コ";

    else if(x == 0xbb) label += y == 0xde ? "ザ" : "サ";
    else if(x == 0xbc) label += y == 0xde ? "ジ" : "シ";
    else if(x == 0xbd) label += y == 0xde ? "ズ" : "ス";
    else if(x == 0xbe) label += y == 0xde ? "ゼ" : "セ";
    else if(x == 0xbf) label += y == 0xde ? "ゾ" : "ソ";

    else if(x == 0xc0) label += y == 0xde ? "ダ" : "タ";
    else if(x == 0xc1) label += y == 0xde ? "ヂ" : "チ";
    else if(x == 0xc2) label += y == 0xde ? "ヅ" : "ツ";
    else if(x == 0xc3) label += y == 0xde ? "デ" : "テ";
    else if(x == 0xc4) label += y == 0xde ? "ド" : "ト";

    else if(x == 0xc5) label += "ナ";
    else if(x == 0xc6) label += "ニ";
    else if(x == 0xc7) label += "ヌ";
    else if(x == 0xc8) label += "ネ";
    else if(x == 0xc9) label += "ノ";

    else if(x == 0xca) label += y == 0xdf ? "パ" : y == 0xde ? "バ" : "ハ";
    else if(x == 0xcb) label += y == 0xdf ? "ピ" : y == 0xde ? "ビ" : "ヒ";
    else if(x == 0xcc) label += y == 0xdf ? "プ" : y == 0xde ? "ブ" : "フ";
    else if(x == 0xcd) label += y == 0xdf ? "ペ" : y == 0xde ? "ベ" : "ヘ";
    else if(x == 0xce) label += y == 0xdf ? "ポ" : y == 0xde ? "ボ" : "ホ";

    else if(x == 0xcf) label += "マ";
    else if(x == 0xd0) label += "ミ";
    else if(x == 0xd1) label += "ム";
    else if(x == 0xd2) label += "メ";
    else if(x == 0xd3) label += "モ";

    else if(x == 0xd4) label += "ヤ";
    else if(x == 0xd5) label += "ユ";
    else if(x == 0xd6) label += "ヨ";

    else if(x == 0xd7) label += "ラ";
    else if(x == 0xd8) label += "リ";
    else if(x == 0xd9) label += "ル";
    else if(x == 0xda) label += "レ";
    else if(x == 0xdb) label += "ロ";

    else if(x == 0xdc) label += "ワ";
    else if(x == 0xdd) label += "ン";

    else if(x == 0xde) label += "\xef\xbe\x9e";  //dakuten
    else if(x == 0xdf) label += "\xef\xbe\x9f";  //handakuten

    //unknown
    else label += "?";

    //(han)dakuten skip
    if(y == 0xde && x == 0xb3) n++;
    if(y == 0xde && x >= 0xb6 && x <= 0xc4) n++;
    if(y == 0xde && x >= 0xca && x <= 0xce) n++;
    if(y == 0xdf && x >= 0xca && y <= 0xce) n++;
  }

  const char *badchars = " \t\n\r";
  label.erase(0, label.find_first_not_of(badchars));
  label.erase(label.find_last_not_of(badchars) + 1);
  return label;
}

std::string SuperFamicom::serial() const {
  char A = data[headerAddress + 0x02];  //game type
  char B = data[headerAddress + 0x03];  //game code
  char C = data[headerAddress + 0x04];  //game code
  char D = data[headerAddress + 0x05];  //region code (new; sometimes ambiguous)

  auto valid = [](char n) { return (n >= '0' && n <= '9') || (n >= 'A' && n <= 'Z'); };
  if(data[headerAddress + 0x2a] == 0x33 && valid(A) && valid(B) && valid(C) && valid(D)) {
    std::string ret; ret = A; ret += B; ret += C; ret += D;
    return ret;
  }

  return "";
}

unsigned SuperFamicom::romSize() const {
  return size() - firmwareRomSize();
}

unsigned SuperFamicom::programRomSize() const {
  if(board().rfind("SPC7110-") == 0) return 0x100000;
  if(board().rfind("EXSPC7110-") == 0) return 0x100000;
  return romSize();
}

unsigned SuperFamicom::dataRomSize() const {
  if(board().rfind("SPC7110-") == 0) return romSize() - 0x100000;
  if(board().rfind("EXSPC7110-") == 0) return 0x500000;
  return 0;
}

unsigned SuperFamicom::expansionRomSize() const {
  if(board().rfind("EXSPC7110-") == 0) return 0x100000;
  return 0;
}

//detect if any firmware is appended to the ROM image, and return its size if so
unsigned SuperFamicom::firmwareRomSize() const {
  unsigned cartridgeTypeLo  = data[headerAddress + 0x26] & 15;
  unsigned cartridgeTypeHi  = data[headerAddress + 0x26] >> 4;
  unsigned cartridgeSubType = data[headerAddress + 0x0f];

  if(serial() == "042J" || (cartridgeTypeLo == 0x3 && cartridgeTypeHi == 0xe)) {
    //Game Boy
    if((size() & 0x7fff) == 0x100) return 0x100;
  }

  if(cartridgeTypeLo >= 0x3 && cartridgeTypeHi == 0xf && cartridgeSubType == 0x10) {
    //Hitachi HG51BS169
    if((size() & 0x7fff) == 0xc00) return 0xc00;
  }

  if(cartridgeTypeLo >= 0x3 && cartridgeTypeHi == 0x0) {
    //NEC uPD7725
    if((size() & 0x7fff) == 0x2000) return 0x2000;
  }

  if(cartridgeTypeLo >= 0x3 && cartridgeTypeHi == 0xf && cartridgeSubType == 0x01) {
    //NEC uPD96050
    if((size() & 0xffff) == 0xd000) return 0xd000;
  }

  if(cartridgeTypeLo >= 0x3 && cartridgeTypeHi == 0xf && cartridgeSubType == 0x02) {
    //ARM6
    if((size() & 0x3ffff) == 0x28000) return 0x28000;
  }

  return 0;
}

unsigned SuperFamicom::ramSize() const {
  unsigned ramSize = data[headerAddress + 0x28] & 15;
  if(ramSize > 8) ramSize = 8;
  if(ramSize > 0) return 1024 << ramSize;
  return 0;
}

unsigned SuperFamicom::expansionRamSize() const {
  if(data[headerAddress + 0x2a] == 0x33) {
    unsigned ramSize = data[headerAddress + 0x0d] & 15;
    if(ramSize > 8) ramSize = 8;
    if(ramSize > 0) return 1024 << ramSize;
  }
  if((data[headerAddress + 0x26] >> 4) == 1) {
    //GSU: Starfox / Starwing lacks an extended header; but still has expansion RAM
    return 0x8000;
  }
  return 0;
}

bool SuperFamicom::nonVolatile() const {
  unsigned cartridgeTypeLo = data[headerAddress + 0x26] & 15;
  return cartridgeTypeLo == 0x2 || cartridgeTypeLo == 0x5 || cartridgeTypeLo == 0x6;
}

unsigned SuperFamicom::size() const {
  return data.size();
}

unsigned SuperFamicom::scoreHeader(unsigned address) {
  int score = 0;
  if(size() < address + 0x50) return score;

  uint8_t  mapMode     = data[address + 0x25] & ~0x10;  //ignore FastROM bit
  uint16_t complement  = data[address + 0x2c] << 0 | data[address + 0x2d] << 8;
  uint16_t checksum    = data[address + 0x2e] << 0 | data[address + 0x2f] << 8;
  uint16_t resetVector = data[address + 0x4c] << 0 | data[address + 0x4d] << 8;
  if(resetVector < 0x8000) return score;  //$00:0000-7fff is never ROM data

  uint8_t opcode = data[(address & ~0x7fff) | (resetVector & 0x7fff)];  //first instruction executed

  //most likely opcodes
  if(opcode == 0x78  //sei
  || opcode == 0x18  //clc (clc; xce)
  || opcode == 0x38  //sec (sec; xce)
  || opcode == 0x9c  //stz $nnnn (stz $4200)
  || opcode == 0x4c  //jmp $nnnn
  || opcode == 0x5c  //jml $nnnnnn
  ) score += 8;

  //plausible opcodes
  if(opcode == 0xc2  //rep #$nn
  || opcode == 0xe2  //sep #$nn
  || opcode == 0xad  //lda $nnnn
  || opcode == 0xae  //ldx $nnnn
  || opcode == 0xac  //ldy $nnnn
  || opcode == 0xaf  //lda $nnnnnn
  || opcode == 0xa9  //lda #$nn
  || opcode == 0xa2  //ldx #$nn
  || opcode == 0xa0  //ldy #$nn
  || opcode == 0x20  //jsr $nnnn
  || opcode == 0x22  //jsl $nnnnnn
  ) score += 4;

  //implausible opcodes
  if(opcode == 0x40  //rti
  || opcode == 0x60  //rts
  || opcode == 0x6b  //rtl
  || opcode == 0xcd  //cmp $nnnn
  || opcode == 0xec  //cpx $nnnn
  || opcode == 0xcc  //cpy $nnnn
  ) score -= 4;

  //least likely opcodes
  if(opcode == 0x00  //brk #$nn
  || opcode == 0x02  //cop #$nn
  || opcode == 0xdb  //stp
  || opcode == 0x42  //wdm
  || opcode == 0xff  //sbc $nnnnnn,x
  ) score -= 8;

  if(checksum + complement == 0xffff) score += 4;

  if(address == 0x7fb0 && mapMode == 0x20) score += 2;
  if(address == 0xffb0 && mapMode == 0x21) score += 2;

  return std::max(0, score);
}

std::string SuperFamicom::firmwareARM() const {
  return "ST018";
}

std::string SuperFamicom::firmwareEXNEC() const {
  const std::string name = title();
  if(name == "EXHAUST HEAT2") return "ST010";
  else if(name == "F1 ROC II") return "ST010";
  else if(name == "2DAN MORITA SHOUGI") return "ST011";
  else return "ST010";
}

std::string SuperFamicom::firmwareGB() const {
  const std::string name = title();
  if(name == "Super GAMEBOY") return "SGB1";
  else if(name == "Super GAMEBOY2") return "SGB2";
  else return "SGB1";
}

std::string SuperFamicom::firmwareHITACHI() const {
  return "Cx4";
}

std::string SuperFamicom::firmwareNEC() const {
  const std::string name = title();
  if(name == "PILOTWINGS") return "DSP1";
  else if(name == "DUNGEON MASTER") return "DSP2";
  else if(name == "SDガンダムGX") return "DSP3";
  else if(name == "PLANETS CHAMP TG3000") return "DSP4";
  else if(name == "TOP GEAR 3000") return "DSP4";
  else return "DSP1B";
}

}
