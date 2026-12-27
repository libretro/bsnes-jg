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

//The circuit boards cartridges were made on: what each carries, and where the
//CPU sees it.
//
//Each range of banks and of addresses includes both of its ends.

#include "emulator.hpp"

namespace SuperFamicom {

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

}
