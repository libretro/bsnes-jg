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

#include "processor/gsu.hpp"

namespace SuperFamicom {

struct SuperFX final : Processor::GSU, Thread {
  ReadableMemory rom;
  WritableMemory ram;

  void main();
  void unload();
  void power();

  struct CPUROM : Memory {
    uint8_t* data() override;
    unsigned size() const override;
    uint8_t read(unsigned, uint8_t) override;
    void write(unsigned, uint8_t) override;
  };

  struct CPURAM : Memory {
    uint8_t* data() override;
    unsigned size() const override;
    uint8_t read(unsigned, uint8_t) override;
    void write(unsigned, uint8_t) override;
  };

  void stop() override;
  uint8_t color(uint8_t) override;
  void plot(uint8_t, uint8_t) override;
  uint8_t rpix(uint8_t, uint8_t) override;

  void flushPixelCache(PixelCache&);

  bool ready(unsigned) const;
  uint8_t readBus(unsigned, uint8_t = 0x00);
  uint8_t read(unsigned, uint8_t = 0x00) override;
  void write(unsigned, uint8_t) override;

  uint8_t readOpcode(uint16_t);
  inline uint8_t peekpipe();
  inline uint8_t pipe() override;

  void flushCache() override;
  uint8_t readCache(uint16_t);
  void writeCache(uint16_t, uint8_t);

  uint8_t readIO(unsigned, uint8_t);
  void writeIO(unsigned, uint8_t);

  void step(unsigned) override;
  void stepAt(unsigned, unsigned);
  void wait(unsigned, bool);
  bool stepping() const;

  void syncROMBuffer() override;
  uint8_t readROMBuffer() override;
  void updateROMBuffer();

  void syncRAMBuffer() override;
  uint8_t readRAMBuffer(uint16_t) override;
  void writeRAMBuffer(uint16_t, uint8_t) override;

  void serialize(serializer&);

  unsigned Frequency;

  CPUROM cpurom;
  CPURAM cpuram;

private:
  unsigned romMask;
  unsigned ramMask;

  //the GSU stops wherever a step leaves it level with the CPU, and carries on
  //from there when run again. each part that steps keeps where it had got
  //to, and what it was called with, and is called again to carry on
  struct State { enum : unsigned { Next, Idle, Fetch, Execute }; };
  uint8_t state;

  //a buffered ROM read or RAM write that finishes during a step waits there
  //for the bus with steps of its own, one level down
  struct Step {
    enum : unsigned { Start, ROMWait, RAM, RAMWait, Tick, Done };
    uint8_t phase;
    uint8_t clocks;
  } steps[4];

  struct OpcodeRead {
    enum : unsigned { Start, Hit, Fill, SyncROM, SyncRAM, Step, Read };
    uint8_t phase;
    uint8_t index;   //byte of the cache line being filled
    bool reading;    //its step is done
    uint16_t offset;
    uint32_t address;
  } opcodeRead;

  bool piping;       //pipe() has advanced R15 for the read

  struct PixelRead {
    enum : unsigned { Start, Flush1, Flush0, Read };
    uint8_t phase;
    uint8_t x;
    uint8_t y;
    uint8_t index;   //bitplane
    bool reading;
    uint8_t bpp;
    uint8_t data;
    uint32_t address;
  } pixelRead;

  struct PixelFlush {
    enum : unsigned { Start, Plane, StepRead, Read, StepWrite, Write };
    uint8_t phase;
    uint8_t index;   //bitplane
    uint8_t bpp;
    uint8_t data;
    uint32_t address;
  } pixelFlush;

  struct Plot {
    enum : unsigned { Start, Flush1, Set, Flush2 };
    uint8_t phase;
    uint8_t x;
    uint8_t color;
    uint16_t offset;
  } plotState;

  struct BufferAccess {
    enum : unsigned { Start, Read };
    uint8_t phase;
    uint16_t address;
    uint8_t data;
  } bufferAccess;
};

extern SuperFX superfx;

}
