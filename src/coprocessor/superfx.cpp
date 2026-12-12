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
#include "cpu.hpp"
#include "memory.hpp"
#include "settings.hpp"

#include "superfx.hpp"

namespace SuperFamicom {

static const uint8_t vector[16] = {
  0x00, 0x01, 0x00, 0x01, 0x04, 0x01, 0x00, 0x01,
  0x00, 0x01, 0x08, 0x01, 0x00, 0x01, 0x0c, 0x01
};

//ROM / RAM access from the S-CPU

uint8_t* SuperFX::CPUROM::data() {
  return superfx.rom.data();
}

unsigned SuperFX::CPUROM::size() const {
  return superfx.rom.size();
}

uint8_t SuperFX::CPUROM::read(unsigned addr, uint8_t data) {
  if(superfx.regs.sfr.flag.g && superfx.regs.scmr.ron) {
    return vector[addr & 15];
  }
  return superfx.rom.read(addr, data);
}

void SuperFX::CPUROM::write(unsigned addr, uint8_t data) {
  superfx.rom.write(addr, data);
}

uint8_t* SuperFX::CPURAM::data() {
  return superfx.ram.data();
}

unsigned SuperFX::CPURAM::size() const {
  return superfx.ram.size();
}

uint8_t SuperFX::CPURAM::read(unsigned addr, uint8_t data) {
  if(superfx.regs.sfr.flag.g && superfx.regs.scmr.ran) return data;
  return superfx.ram.read(addr, data);
}

void SuperFX::CPURAM::write(unsigned addr, uint8_t data) {
  superfx.ram.write(addr, data);
}

void SuperFX::stop() {
  cpu.irq(1);
}

uint8_t SuperFX::color(uint8_t source) {
  if(regs.por.highnibble) return (regs.colr & 0xf0) | (source >> 4);
  if(regs.por.freezehigh) return (regs.colr & 0xf0) | (source & 0x0f);
  return source;
}

void SuperFX::plot(uint8_t x, uint8_t y) {
  Plot& p = plotState;
  if(p.phase == Plot::Start) {
    if(!regs.por.transparent) {
      if(regs.scmr.md == 3) {
        if(regs.por.freezehigh) {
          if((regs.colr & 0x0f) == 0) return;
        } else {
          if(regs.colr == 0) return;
        }
      } else {
        if((regs.colr & 0x0f) == 0) return;
      }
    }

    uint8_t color = regs.colr;
    if(regs.por.dither && regs.scmr.md != 3) {
      if((x ^ y) & 1) color >>= 4;
      color &= 0x0f;
    }

    p.x = x;
    p.color = color;
    p.offset = (y << 5) + (x >> 3);
    p.phase = p.offset != pixelcache[0].offset ? Plot::Flush1 : Plot::Set;
  }

  if(p.phase == Plot::Flush1) {
    flushPixelCache(pixelcache[1]); if(stalled) return;
    pixelcache[1] = pixelcache[0];
    pixelcache[0].bitpend = 0x00;
    pixelcache[0].offset = p.offset;
    p.phase = Plot::Set;
  }

  if(p.phase == Plot::Set) {
    unsigned bit = (p.x & 7) ^ 7;
    pixelcache[0].data[bit] = p.color;
    pixelcache[0].bitpend |= 1 << bit;
    p.phase = pixelcache[0].bitpend == 0xff ? Plot::Flush2 : Plot::Start;
  }

  if(p.phase == Plot::Flush2) {
    flushPixelCache(pixelcache[1]); if(stalled) return;
    pixelcache[1] = pixelcache[0];
    pixelcache[0].bitpend = 0x00;
    p.phase = Plot::Start;
  }
}

uint8_t SuperFX::rpix(uint8_t x, uint8_t y) {
  PixelRead& p = pixelRead;
  if(p.phase == PixelRead::Start) {
    p.x = x;
    p.y = y;
    p.phase = PixelRead::Flush1;
  }

  if(p.phase == PixelRead::Flush1) {
    flushPixelCache(pixelcache[1]); if(stalled) return 0;
    p.phase = PixelRead::Flush0;
  }

  if(p.phase == PixelRead::Flush0) {
    flushPixelCache(pixelcache[0]); if(stalled) return 0;

    unsigned cn = 0;  //character number
    switch(regs.por.obj ? 3 : regs.scmr.ht) {
    case 0: cn = ((p.x & 0xf8) << 1) + ((p.y & 0xf8) >> 3); break;
    case 1: cn = ((p.x & 0xf8) << 1) + ((p.x & 0xf8) >> 1) + ((p.y & 0xf8) >> 3); break;
    case 2: cn = ((p.x & 0xf8) << 1) + ((p.x & 0xf8) << 0) + ((p.y & 0xf8) >> 3); break;
    case 3: cn = ((p.y & 0x80) << 2) + ((p.x & 0x80) << 1) + ((p.y & 0x78) << 1) + ((p.x & 0x78) >> 3); break;
    }
    p.bpp = 2 << (regs.scmr.md - (regs.scmr.md >> 1));  // = [regs.scmr.md]{ 2, 4, 4, 8 };
    p.address = 0x700000 + (cn * (p.bpp << 3)) + (regs.scbr << 10) + ((p.y & 0x07) * 2);
    p.data = 0x00;
    p.index = 0;
    p.reading = false;
    p.phase = PixelRead::Read;
  }

  unsigned bit = (p.x & 7) ^ 7;
  while(p.index < p.bpp) {
    unsigned byte = ((p.index >> 1) << 4) + (p.index & 1);  // = [n]{ 0, 1, 16, 17, 32, 33, 48, 49 };
    if(!p.reading) { step(regs.clsr ? 5 : 6); if(stalled) return 0; p.reading = true; }
    uint8_t data = read(p.address + byte); if(stalled) return 0;
    p.data |= ((data >> bit) & 1) << p.index;
    p.reading = false;
    ++p.index;
  }

  p.phase = PixelRead::Start;
  return p.data;
}

void SuperFX::flushPixelCache(PixelCache& pcache) {
  PixelFlush& f = pixelFlush;
  if(f.phase == PixelFlush::Start) {
    if(pcache.bitpend == 0x00) return;

    uint8_t x = pcache.offset << 3;
    uint8_t y = pcache.offset >> 5;

    unsigned cn = 0;  //character number
    switch(regs.por.obj ? 3 : regs.scmr.ht) {
    case 0: cn = ((x & 0xf8) << 1) + ((y & 0xf8) >> 3); break;
    case 1: cn = ((x & 0xf8) << 1) + ((x & 0xf8) >> 1) + ((y & 0xf8) >> 3); break;
    case 2: cn = ((x & 0xf8) << 1) + ((x & 0xf8) << 0) + ((y & 0xf8) >> 3); break;
    case 3: cn = ((y & 0x80) << 2) + ((x & 0x80) << 1) + ((y & 0x78) << 1) + ((x & 0x78) >> 3); break;
    }
    f.bpp = 2 << (regs.scmr.md - (regs.scmr.md >> 1));  // = [regs.scmr.md]{ 2, 4, 4, 8 };
    f.address = 0x700000 + (cn * (f.bpp << 3)) + (regs.scbr << 10) + ((y & 0x07) * 2);
    f.index = 0;
    f.phase = PixelFlush::Plane;
  }

  while(f.index < f.bpp) {
    unsigned byte = ((f.index >> 1) << 4) + (f.index & 1);  // = [n]{ 0, 1, 16, 17, 32, 33, 48, 49 };
    if(f.phase == PixelFlush::Plane) {
      f.data = 0x00;
      for(unsigned i = 0; i < 8; ++i) f.data |= ((pcache.data[i] >> f.index) & 1) << i;
      f.phase = pcache.bitpend != 0xff ? PixelFlush::StepRead : PixelFlush::StepWrite;
    }
    if(f.phase == PixelFlush::StepRead) {
      step(regs.clsr ? 5 : 6); if(stalled) return;
      f.phase = PixelFlush::Read;
    }
    if(f.phase == PixelFlush::Read) {
      uint8_t data = read(f.address + byte); if(stalled) return;
      f.data &= pcache.bitpend;
      f.data |= data & ~pcache.bitpend;
      f.phase = PixelFlush::StepWrite;
    }
    if(f.phase == PixelFlush::StepWrite) {
      step(regs.clsr ? 5 : 6); if(stalled) return;
      f.phase = PixelFlush::Write;
    }
    write(f.address + byte, f.data); if(stalled) return;
    f.phase = PixelFlush::Plane;
    ++f.index;
  }

  pcache.bitpend = 0x00;
  f.phase = PixelFlush::Start;
}

//ROM and RAM are only available to the GSU while it has the bus
bool SuperFX::ready(unsigned addr) const {
  if((addr & 0xc00000) == 0x000000) return regs.scmr.ron;  //$00-3f:0000-7fff,:8000-ffff
  if((addr & 0xe00000) == 0x400000) return regs.scmr.ron;  //$40-5f:0000-ffff
  if((addr & 0xe00000) == 0x600000) return regs.scmr.ran;  //$60-7f:0000-ffff
  return true;
}

uint8_t SuperFX::readBus(unsigned addr, uint8_t data) {
  if((addr & 0xc00000) == 0x000000) {  //$00-3f:0000-7fff,:8000-ffff
    addr = (((addr & 0x3f0000) >> 1) | (addr & 0x7fff));
    addr = Bus::mirror(addr, rom.size());
    return rom.read(addr);
  }

  if((addr & 0xe00000) == 0x400000) {  //$40-5f:0000-ffff
    addr = Bus::mirror(addr, rom.size());
    return rom.read(addr);
  }

  if((addr & 0xe00000) == 0x600000) {  //$60-7f:0000-ffff
    return ram.read(addr & ramMask);
  }

  return data;
}

uint8_t SuperFX::read(unsigned addr, uint8_t data) {
  while(stepping() || !ready(addr)) { step(6); if(stalled) return 0; }
  return readBus(addr, data);
}

void SuperFX::write(unsigned addr, uint8_t data) {
  if((addr & 0xe00000) == 0x600000) {  //$60-7f:0000-ffff
    while(stepping() || !regs.scmr.ran) { step(6); if(stalled) return; }
    return ram.write(addr & ramMask, data);
  }
}

uint8_t SuperFX::readOpcode(uint16_t addr) {
  OpcodeRead& f = opcodeRead;
  if(f.phase == OpcodeRead::Start) {
    f.offset = addr - regs.cbr;
    if(f.offset < 512) {
      if(cache.valid[f.offset >> 4] == false) {
        f.address = (regs.pbr << 16) + ((regs.cbr + (f.offset & 0xfff0)) & 0xfff0);
        f.index = 0;
        f.reading = false;
        f.phase = OpcodeRead::Fill;
      } else {
        f.phase = OpcodeRead::Hit;
      }
    } else {
      f.address = regs.pbr << 16 | addr;
      //$00-5f:0000-ffff ROM, $60-7f:0000-ffff RAM
      f.phase = regs.pbr <= 0x5f ? OpcodeRead::SyncROM : OpcodeRead::SyncRAM;
    }
  }

  uint8_t data = 0x00;
  if(f.phase == OpcodeRead::Hit) {
    step(regs.clsr ? 1 : 2); if(stalled) return 0;
    data = cache.buffer[f.offset];
  }

  if(f.phase == OpcodeRead::Fill) {
    unsigned dp = f.offset & 0xfff0;
    while(f.index < 16) {
      if(!f.reading) { step(regs.clsr ? 5 : 6); if(stalled) return 0; f.reading = true; }
      uint8_t byte = read(f.address + f.index); if(stalled) return 0;
      cache.buffer[dp + f.index] = byte;
      f.reading = false;
      ++f.index;
    }
    cache.valid[f.offset >> 4] = true;
    data = cache.buffer[f.offset];
  }

  if(f.phase == OpcodeRead::SyncROM || f.phase == OpcodeRead::SyncRAM) {
    if(f.phase == OpcodeRead::SyncROM) syncROMBuffer(); else syncRAMBuffer();
    if(stalled) return 0;
    f.phase = OpcodeRead::Step;
  }

  if(f.phase == OpcodeRead::Step) {
    step(regs.clsr ? 5 : 6); if(stalled) return 0;
    f.phase = OpcodeRead::Read;
  }

  if(f.phase == OpcodeRead::Read) {
    data = read(f.address); if(stalled) return 0;
  }

  f.phase = OpcodeRead::Start;
  return data;
}

uint8_t SuperFX::peekpipe() {
  uint8_t data = readOpcode(regs.r[15]); if(stalled) return 0;
  uint8_t result = regs.pipeline;
  regs.pipeline = data;
  regs.r[15].modified = false;
  return result;
}

uint8_t SuperFX::pipe() {
  if(!piping) {
    ++regs.r[15];
    piping = true;
  }
  uint8_t data = readOpcode(regs.r[15]); if(stalled) return 0;
  piping = false;
  uint8_t result = regs.pipeline;
  regs.pipeline = data;
  regs.r[15].modified = false;
  return result;
}

void SuperFX::flushCache() {
  for(unsigned n = 0; n < 32; ++n) cache.valid[n] = false;
}

uint8_t SuperFX::readCache(uint16_t addr) {
  addr = (addr + regs.cbr) & 511;
  return cache.buffer[addr];
}

void SuperFX::writeCache(uint16_t addr, uint8_t data) {
  addr = (addr + regs.cbr) & 511;
  cache.buffer[addr] = data;
  if((addr & 15) == 15) cache.valid[addr >> 4] = true;
}

uint8_t SuperFX::readIO(unsigned addr, uint8_t) {
  cpu.synchronizeCoprocessors();
  addr = 0x3000 | (addr & 0x3ff);

  if(addr >= 0x3100 && addr <= 0x32ff) {
    return readCache(addr - 0x3100);
  }

  if(addr >= 0x3000 && addr <= 0x301f) {
    return regs.r[(addr >> 1) & 15] >> ((addr & 1) << 3);
  }

  switch(addr) {
  case 0x3030: {
    return regs.sfr.data >> 0;
  }

  case 0x3031: {
    uint8_t r = regs.sfr.data >> 8;
    regs.sfr.flag.irq = 0;
    cpu.irq(0);
    return r;
  }

  case 0x3034: {
    return regs.pbr;
  }

  case 0x3036: {
    return regs.rombr;
  }

  case 0x303b: {
    return regs.vcr;
  }

  case 0x303c: {
    return regs.rambr;
  }

  case 0x303e: {
    return regs.cbr >> 0;
  }

  case 0x303f: {
    return regs.cbr >> 8;
  }
  }

  return 0x00;
}

void SuperFX::writeIO(unsigned addr, uint8_t data) {
  cpu.synchronizeCoprocessors();
  addr = 0x3000 | (addr & 0x3ff);

  if(addr >= 0x3100 && addr <= 0x32ff) {
    return writeCache(addr - 0x3100, data);
  }

  if(addr >= 0x3000 && addr <= 0x301f) {
    unsigned n = (addr >> 1) & 15;
    if((addr & 1) == 0) {
      regs.r[n] = (regs.r[n] & 0xff00) | data;
    } else {
      regs.r[n] = (data << 8) | (regs.r[n] & 0xff);
    }
    if(n == 14) updateROMBuffer();

    if(addr == 0x301f) regs.sfr.flag.g = 1;
    return;
  }

  switch(addr) {
  case 0x3030: {
    bool g = regs.sfr.flag.g;
    regs.sfr.data = (regs.sfr.data & 0x9f00) | (data & 0x7e);
    if(g == 1 && regs.sfr.flag.g == 0) {
      regs.cbr = 0x0000;
      flushCache();
    }
  } break;

  case 0x3031: {
    regs.sfr.data = ((data << 8) & 0x9f00) | (regs.sfr.data & 0x007e);
  } break;

  case 0x3033: {
    regs.bramr = data & 0x01;
  } break;

  case 0x3034: {
    regs.pbr = data & 0x7f;
    flushCache();
  } break;

  case 0x3037: {
    regs.cfgr = data;
  } break;

  case 0x3038: {
    regs.scbr = data;
  } break;

  case 0x3039: {
    regs.clsr = data & 0x01;
  } break;

  case 0x303a: {
    regs.scmr = data;
  } break;
  }
}

void SuperFX::step(unsigned clocks) {
  if(steps[0].phase == Step::Done) {  //called again after stalling at its end
    steps[0].phase = Step::Start;
    return;
  }
  //no buffered access to finish, and not carrying on with a step: just time
  if(steps[0].phase == Step::Start && !regs.romcl && !regs.ramcl) {
    clock += clocks * (uint64_t)cpu.frequency;
    if(clock >= 0) {
      steps[0].phase = Step::Done;
      stalled = true;
    }
    return;
  }
  stepAt(0, clocks);
}

//true while a step is under way: it has stalled, and is to be called again
bool SuperFX::stepping() const {
  return steps[0].phase != Step::Start;
}

//a step stalls once it leaves the GSU level with the CPU. called again, it
//carries on: with the bus wait it was in, or by returning if it had finished
void SuperFX::stepAt(unsigned level, unsigned clocks) {
  Step& f = steps[level];
  bool nest = level + 1 < sizeof(steps) / sizeof(steps[0]);

  if(f.phase == Step::Start) {
    f.clocks = clocks;
    f.phase = Step::RAM;
    if(regs.romcl) {
      regs.romcl -= std::min(clocks, regs.romcl);
      if(regs.romcl == 0) {
        regs.sfr.flag.r = 0;
        f.phase = Step::ROMWait;
      }
    }
  }

  while(f.phase == Step::ROMWait) {
    unsigned addr = (regs.rombr << 16) + regs.r[14];
    if((!nest || steps[level + 1].phase == Step::Start) && ready(addr)) {
      regs.romdr = readBus(addr);
      f.phase = Step::RAM;
      break;
    }
    wait(level, nest); if(stalled) return;
  }

  if(f.phase == Step::RAM) {
    f.phase = Step::Tick;
    if(regs.ramcl) {
      regs.ramcl -= std::min((unsigned)f.clocks, regs.ramcl);
      if(regs.ramcl == 0) f.phase = Step::RAMWait;
    }
  }

  while(f.phase == Step::RAMWait) {
    unsigned addr = 0x700000 + (regs.rambr << 16) + regs.ramar;
    if((!nest || steps[level + 1].phase == Step::Start) && ready(addr)) {
      ram.write(addr & ramMask, regs.ramdr);
      f.phase = Step::Tick;
      break;
    }
    wait(level, nest); if(stalled) return;
  }

  if(f.phase == Step::Tick) {
    clock += f.clocks * (uint64_t)cpu.frequency;
    if(clock >= 0) {
      f.phase = Step::Done;
      stalled = true;
      return;
    }
  }

  f.phase = Step::Start;
}

//one step(6) of a bus wait during a step at level. the original nested
//these without limit; past the deepest level kept here (the CPU rewriting R14
//again and again while it has the bus) the step just takes the time
void SuperFX::wait(unsigned level, bool nest) {
  if(nest) return stepAt(level + 1, 6);
  clock += 6 * (uint64_t)cpu.frequency;
  if(clock >= 0) stalled = true;
}

void SuperFX::syncROMBuffer() {
  if(stepping() || regs.romcl) step(regs.romcl);
}

uint8_t SuperFX::readROMBuffer() {
  syncROMBuffer(); if(stalled) return 0;
  return regs.romdr;
}

void SuperFX::updateROMBuffer() {
  regs.sfr.flag.r = 1;
  regs.romcl = regs.clsr ? 5 : 6;
}

void SuperFX::syncRAMBuffer() {
  if(stepping() || regs.ramcl) step(regs.ramcl);
}

uint8_t SuperFX::readRAMBuffer(uint16_t addr) {
  BufferAccess& b = bufferAccess;
  if(b.phase == BufferAccess::Start) {
    b.address = addr;
    syncRAMBuffer(); if(stalled) return 0;
    b.phase = BufferAccess::Read;
  }
  uint8_t data = read(0x700000 + (regs.rambr << 16) + b.address); if(stalled) return 0;
  b.phase = BufferAccess::Start;
  return data;
}

void SuperFX::writeRAMBuffer(uint16_t addr, uint8_t data) {
  BufferAccess& b = bufferAccess;
  if(!stepping()) {
    b.address = addr;
    b.data = data;
  }
  syncRAMBuffer(); if(stalled) return;
  regs.ramcl = regs.clsr ? 5 : 6;
  regs.ramar = b.address;
  regs.ramdr = b.data;
}

void SuperFX::serialize(serializer& s) {
  GSU::serialize(s);
  Thread::serialize(s);

  s.array(ram.data(), ram.size());

  if(s.version >= 0x00020104) {
    s.integer(state);
    for(Step& f : steps) {
      s.integer(f.phase);
      s.integer(f.clocks);
    }
    s.integer(opcodeRead.phase);
    s.integer(opcodeRead.index);
    s.boolean(opcodeRead.reading);
    s.integer(opcodeRead.offset);
    s.integer(opcodeRead.address);
    s.boolean(piping);
    s.integer(pixelRead.phase);
    s.integer(pixelRead.x);
    s.integer(pixelRead.y);
    s.integer(pixelRead.index);
    s.boolean(pixelRead.reading);
    s.integer(pixelRead.bpp);
    s.integer(pixelRead.data);
    s.integer(pixelRead.address);
    s.integer(pixelFlush.phase);
    s.integer(pixelFlush.index);
    s.integer(pixelFlush.bpp);
    s.integer(pixelFlush.data);
    s.integer(pixelFlush.address);
    s.integer(plotState.phase);
    s.integer(plotState.x);
    s.integer(plotState.color);
    s.integer(plotState.offset);
    s.integer(bufferAccess.phase);
    s.integer(bufferAccess.address);
    s.integer(bufferAccess.data);
  }
}

SuperFX superfx;

static void Run() {
  superfx.main();
}

//runs the next instruction, or carries on with the one that stalled
void SuperFX::main() {
  stalled = false;
  if(state == State::Next) state = regs.sfr.flag.g ? State::Fetch : State::Idle;

  if(state == State::Idle) {
    step(6); if(stalled) return;
    state = State::Next;
    return;
  }

  if(state == State::Fetch) {
    in.opcode = peekpipe(); if(stalled) return;
    in.step = 0;
    state = State::Execute;
  }

  in.calls = 0;
  instruction(in.opcode);
  if(stalled) {
    in.step = in.calls - 1;
    return;
  }
  state = State::Next;

  if(regs.r[14].modified) {
    regs.r[14].modified = false;
    updateROMBuffer();
  }

  if(regs.r[15].modified) {
    regs.r[15].modified = false;
  } else {
    regs.r[15]++;
  }
}

void SuperFX::unload() {
  rom.reset();
  ram.reset();
  destroy();
}

void SuperFX::power() {
  GSU::power();
  attach(Run, Frequency);

  romMask = rom.size() - 1;
  ramMask = ram.size() - 1;

  for(unsigned n = 0; n < 512; ++n) cache.buffer[n] = 0x00;
  for(unsigned n = 0; n < 32; ++n) cache.valid[n] = false;
  for(unsigned n = 0; n < 2; ++n) {
    pixelcache[n].offset = ~0;
    pixelcache[n].bitpend = 0x00;
  }

  regs.romcl = 0;
  regs.romdr = 0;

  regs.ramcl = 0;
  regs.ramar = 0;
  regs.ramdr = 0;

  state = State::Next;
  for(Step& f : steps) f = {};
  opcodeRead = {};
  piping = false;
  pixelRead = {};
  pixelFlush = {};
  plotState = {};
  bufferAccess = {};
}

}
