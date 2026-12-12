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

#include <bitset>
#include <cassert>
#include <exception>

#include "arm7tdmi.hpp"
#include "function.hpp"

namespace Processor {

ARM7TDMI::~ARM7TDMI() {}

ARM7TDMI::GPR::operator uint32_t() const {
  return data;
}

ARM7TDMI::GPR& ARM7TDMI::GPR::operator=(const GPR& value) {
  return operator=(value.data);
}

ARM7TDMI::GPR& ARM7TDMI::GPR::operator=(uint32_t value) {
  data = value;
  if(modify) modify();
  return *this;
}

ARM7TDMI::GPR& ARM7TDMI::r(uint8_t index) {
  switch(index) {
  case  0: return processor.r0;
  case  1: return processor.r1;
  case  2: return processor.r2;
  case  3: return processor.r3;
  case  4: return processor.r4;
  case  5: return processor.r5;
  case  6: return processor.r6;
  case  7: return processor.r7;
  case  8: return processor.cpsr.m == PSR::FIQ ? processor.fiq.r8  : processor.r8;
  case  9: return processor.cpsr.m == PSR::FIQ ? processor.fiq.r9  : processor.r9;
  case 10: return processor.cpsr.m == PSR::FIQ ? processor.fiq.r10 : processor.r10;
  case 11: return processor.cpsr.m == PSR::FIQ ? processor.fiq.r11 : processor.r11;
  case 12: return processor.cpsr.m == PSR::FIQ ? processor.fiq.r12 : processor.r12;
  case 13: switch(processor.cpsr.m) {
    case PSR::FIQ: return processor.fiq.r13;
    case PSR::IRQ: return processor.irq.r13;
    case PSR::SVC: return processor.svc.r13;
    case PSR::ABT: return processor.abt.r13;
    case PSR::UND: return processor.und.r13;
    default: return processor.r13;
  }
  case 14: switch(processor.cpsr.m) {
    case PSR::FIQ: return processor.fiq.r14;
    case PSR::IRQ: return processor.irq.r14;
    case PSR::SVC: return processor.svc.r14;
    case PSR::ABT: return processor.abt.r14;
    case PSR::UND: return processor.und.r14;
    default: return processor.r14;
  }
  case 15: return processor.r15;
  }
  throw std::terminate;
}

ARM7TDMI::PSR& ARM7TDMI::cpsr() {
  return processor.cpsr;
}

ARM7TDMI::PSR& ARM7TDMI::spsr() {
  switch(processor.cpsr.m) {
  case PSR::FIQ: return processor.fiq.spsr;
  case PSR::IRQ: return processor.irq.spsr;
  case PSR::SVC: return processor.svc.spsr;
  case PSR::ABT: return processor.abt.spsr;
  case PSR::UND: return processor.und.spsr;
  }
  throw std::terminate;
}

bool ARM7TDMI::privileged() const {
  return processor.cpsr.m != PSR::USR;
}

bool ARM7TDMI::exception() const {
  return privileged() && processor.cpsr.m != PSR::SYS;
}

void ARM7TDMI::idle() {
  pipeline.nonsequential = true;
  sleep();
}

//in.index idle cycles, counting down
void ARM7TDMI::idles() {
  for(; in.index; --in.index) { idle(); if(stalled) return; }
}

uint32_t ARM7TDMI::read(unsigned mode, uint32_t address) {
  return get(mode, address);
}

uint32_t ARM7TDMI::load(unsigned mode, uint32_t address) {
  pipeline.nonsequential = true;
  uint32_t word = get(Load | mode, address);
  if(stalled) return 0;
  if(mode & Half) {
    address &= 1;
    word = mode & Signed ? (uint32_t)(int16_t)word : (uint32_t)(uint16_t)word;
  }
  if(mode & Byte) {
    address &= 0;
    word = mode & Signed ? (uint32_t)(int8_t)word : (uint32_t)(uint8_t)word;
  }
  if(mode & Signed) {
    word = ASR(word, (address & 3) << 3);
  } else {
    word = ROR(word, (address & 3) << 3);
  }
  return word;
}

void ARM7TDMI::write(unsigned mode, uint32_t address, uint32_t word) {
  pipeline.nonsequential = true;
  return set(mode, address, word);
}

void ARM7TDMI::store(unsigned mode, uint32_t address, uint32_t word) {
  pipeline.nonsequential = true;
  if(mode & Half) { word &= 0xffff; word |= word << 16; }
  if(mode & Byte) { word &= 0xff; word |= word << 8; word |= word << 16; }
  return set(Store | mode, address, word);
}

uint32_t ARM7TDMI::ADD(uint32_t source, uint32_t modify, bool flagc) {
  uint32_t result = source + modify + flagc;
  if(opcode & 1 << 20) {
    uint32_t overflow = ~(source ^ modify) & (source ^ result);
    cpsr().v = (unsigned{1} << 31) & (overflow);
    cpsr().c = (unsigned{1} << 31) & (overflow ^ source ^ modify ^ result);
    cpsr().z = result == 0;
    cpsr().n = result >> 31;
  }
  return result;
}

uint32_t ARM7TDMI::ASR(uint32_t source, uint8_t shift) {
  carry = cpsr().c;
  if(shift == 0) return source;
  carry = shift > 32 ? source & (unsigned{1} << 31) : source & 1 << (shift - 1);
  source = shift > 31 ? (int32_t)source >> 31 : (int32_t)source >> shift;
  return source;
}

uint32_t ARM7TDMI::BIT(uint32_t result) {
  if(opcode & 1 << 20) {
    cpsr().c = carry;
    cpsr().z = result == 0;
    cpsr().n = result >> 31;
  }
  return result;
}

uint32_t ARM7TDMI::LSL(uint32_t source, uint8_t shift) {
  carry = cpsr().c;
  if(shift == 0) return source;
  carry = shift > 32 ? 0 : source & 1 << (32 - shift);
  source = shift > 31 ? 0 : source << shift;
  return source;
}

uint32_t ARM7TDMI::LSR(uint32_t source, uint8_t shift) {
  carry = cpsr().c;
  if(shift == 0) return source;
  carry = shift > 32 ? 0 : source & 1 << (shift - 1);
  source = shift > 31 ? 0 : source >> shift;
  return source;
}

uint32_t ARM7TDMI::ROR(uint32_t source, uint8_t shift) {
  carry = cpsr().c;
  if(shift == 0) return source;
  if(shift &= 31) source = source << (32 - shift) | source >> shift;
  carry = source & (unsigned{1} << 31);
  return source;
}

uint32_t ARM7TDMI::RRX(uint32_t source) {
  carry = source & 1;
  return cpsr().c << 31 | source >> 1;
}

uint32_t ARM7TDMI::SUB(uint32_t source, uint32_t modify, bool flagc) {
  return ADD(source, ~modify, flagc);
}

bool ARM7TDMI::TST(uint8_t mode) {
  switch(mode) {
  case  0: return cpsr().z == 1;                          //EQ (equal)
  case  1: return cpsr().z == 0;                          //NE (not equal)
  case  2: return cpsr().c == 1;                          //CS (carry set)
  case  3: return cpsr().c == 0;                          //CC (carry clear)
  case  4: return cpsr().n == 1;                          //MI (negative)
  case  5: return cpsr().n == 0;                          //PL (positive)
  case  6: return cpsr().v == 1;                          //VS (overflow)
  case  7: return cpsr().v == 0;                          //VC (no overflow)
  case  8: return cpsr().c == 1 && cpsr().z == 0;         //HI (unsigned higher)
  case  9: return cpsr().c == 0 || cpsr().z == 1;         //LS (unsigned lower or same)
  case 10: return cpsr().n == cpsr().v;                   //GE (signed greater than or equal)
  case 11: return cpsr().n != cpsr().v;                   //LT (signed less than)
  case 12: return cpsr().z == 0 && cpsr().n == cpsr().v;  //GT (signed greater than)
  case 13: return cpsr().z == 1 || cpsr().n != cpsr().v;  //LE (signed less than or equal)
  case 14: return true;                                   //AL (always)
  case 15: return false;                                  //NV (never)
  }
  return 0; // unreachable
}

void ARM7TDMI::fetch() {
  if(next()) {
    pipeline.execute = pipeline.decode;
    pipeline.decode = pipeline.fetch;
    in.access = Sequential;
    if(pipeline.nonsequential) {
      pipeline.nonsequential = false;
      in.access = Nonsequential;
    }
    r(15).data += 4;
    pipeline.fetch.address = r(15) & ~3;
  }
  if(next()) {
    pipeline.fetch.instruction = read(Prefetch | Word | in.access, pipeline.fetch.address);
  }
}

void ARM7TDMI::instruction() {
  if(next()) {
    in.reload = pipeline.reload;
    if(pipeline.reload) {
      pipeline.reload = false;
      r(15).data &= ~3;
      pipeline.fetch.address = r(15);
    }
  }
  if(in.reload) {
    if(next()) {
      pipeline.fetch.instruction = read(Prefetch | Word | Nonsequential, pipeline.fetch.address);
      if(stalled) return;
    }
    fetch(); if(stalled) return;
  }
  fetch(); if(stalled) return;

  if(next()) {
    in.skip = irq && !cpsr().i;
    if(in.skip) {
      exception(PSR::IRQ, 0x18);
    } else {
      opcode = pipeline.execute.instruction;
      in.skip = !TST(opcode >> 28);
    }
  }
  if(in.skip) return;
  uint16_t index = (opcode & 0x0ff00000) >> 16 | (opcode & 0x000000f0) >> 4;
  armInstruction[index](opcode);
}

void ARM7TDMI::exception(unsigned mode, uint32_t address) {
  PSR psr = cpsr();
  cpsr().m = mode;
  spsr() = psr;
  cpsr().t = 0;
  if(cpsr().m == PSR::FIQ) cpsr().f = 1;
  cpsr().i = 1;
  r(14) = pipeline.decode.address;
  r(15) = address;
}

void ARM7TDMI::armInitialize() {
  #define pattern(s) \
    std::integral_constant<uint32_t, s>::value
    //std::integral_constant<uint32_t, nall::test(s)>::value

  #define bit1(value, index) (value >> index & 1)
  #define bits(value, lo, hi) (value >> lo & ((1ull << (hi - lo + 1)) - 1))

  #define arguments \
    bits(opcode, 0,23),  /* displacement */ \
    bit1(opcode,24)      /* link */
  for(unsigned displacementLo = 0; displacementLo < 16; ++displacementLo)
  for(unsigned displacementHi = 0; displacementHi < 16; ++displacementHi)
  for(unsigned link = 0; link < 2; ++link) {
    //uint32_t op = pattern(".... 101? ???? ???? ???? ???? ???? ????")
    uint32_t op = pattern(0xa000000)
                | displacementLo << 4 | displacementHi << 20 | link << 24;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionBranch(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0, 3)   /* m */
  {
    //uint32_t op = pattern(".... 0001 0010 ---- ---- ---- 0001 ????");
    uint32_t op = pattern(0x1200010);
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionBranchExchangeRegister(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0, 7),  /* immediate */ \
    bits(opcode, 8,11),  /* shift */ \
    bits(opcode,12,15),  /* d */ \
    bits(opcode,16,19),  /* n */ \
    bit1(opcode,20),     /* save */ \
    bits(opcode,21,24)   /* mode */
  for(unsigned shiftHi = 0; shiftHi < 16; ++shiftHi)
  for(unsigned save = 0; save < 2; ++save)
  for(unsigned mode = 0; mode < 16; ++mode) {
    if(mode >= 8 && mode <= 11 && !save) continue;  //TST, TEQ, CMP, CMN
    //uint32_t op = pattern(".... 001? ???? ???? ???? ???? ???? ????") | shiftHi << 4 | save << 20 | mode << 21;
    uint32_t op = pattern(0x2000000) | shiftHi << 4 | save << 20 | mode << 21;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionDataImmediate(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0, 3),  /* m */ \
    bits(opcode, 5, 6),  /* type */ \
    bits(opcode, 7,11),  /* shift */ \
    bits(opcode,12,15),  /* d */ \
    bits(opcode,16,19),  /* n */ \
    bit1(opcode,20),     /* save */ \
    bits(opcode,21,24)   /* mode */
  for(unsigned type = 0; type < 4; ++type)
  for(unsigned shiftLo = 0; shiftLo < 2; ++shiftLo)
  for(unsigned save = 0; save < 2; ++save)
  for(unsigned mode = 0; mode < 16; ++mode) {
    if(mode >= 8 && mode <= 11 && !save) continue;  //TST, TEQ, CMP, CMN
    //uint32_t op = pattern(".... 000? ???? ???? ???? ???? ???0 ????") | type << 5 | shiftLo << 7 | save << 20 | mode << 21;
    uint32_t op = pattern(0x0000000) | type << 5 | shiftLo << 7 | save << 20 | mode << 21;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionDataImmediateShift(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0, 3),  /* m */ \
    bits(opcode, 5, 6),  /* type */ \
    bits(opcode, 8,11),  /* s */ \
    bits(opcode,12,15),  /* d */ \
    bits(opcode,16,19),  /* n */ \
    bit1(opcode,20),     /* save */ \
    bits(opcode,21,24)   /* mode */
  for(unsigned type = 0; type < 4; ++type)
  for(unsigned save = 0; save < 2; ++save)
  for(unsigned mode = 0; mode < 16; ++mode) {
    if(mode >= 8 && mode <= 11 && !save) continue;  //TST, TEQ, CMP, CMN
    //uint32_t op = pattern(".... 000? ???? ???? ???? ???? 0??1 ????") | type << 5 | save << 20 | mode << 21;
    uint32_t op = pattern(0x0000010) | type << 5 | save << 20 | mode << 21;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionDataRegisterShift(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0, 3) | bits(opcode, 8,11) << 4,  /* immediate */ \
    bit1(opcode, 5),     /* half */ \
    bits(opcode,12,15),  /* d */ \
    bits(opcode,16,19),  /* n */ \
    bit1(opcode,21),     /* writeback */ \
    bit1(opcode,23),     /* up */ \
    bit1(opcode,24)      /* pre */
  for(unsigned half = 0; half < 2; ++half)
  for(unsigned writeback = 0; writeback < 2; ++writeback)
  for(unsigned up = 0; up < 2; ++up)
  for(unsigned pre = 0; pre < 2; ++pre) {
    //uint32_t op = pattern(".... 000? ?1?1 ???? ???? ???? 11?1 ????") | half << 5 | writeback << 21 | up << 23 | pre << 24;
    uint32_t op = pattern(0x05000d0) | half << 5 | writeback << 21 | up << 23 | pre << 24;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionLoadImmediate(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0, 3),  /* m */ \
    bit1(opcode, 5),     /* half */ \
    bits(opcode,12,15),  /* d */ \
    bits(opcode,16,19),  /* n */ \
    bit1(opcode,21),     /* writeback */ \
    bit1(opcode,23),     /* up */ \
    bit1(opcode,24)      /* pre */
  for(unsigned half = 0; half < 2; ++half)
  for(unsigned writeback = 0; writeback < 2; ++writeback)
  for(unsigned up = 0; up < 2; ++up)
  for(unsigned pre = 0; pre < 2; ++pre) {
    //uint32_t op = pattern(".... 000? ?0?1 ???? ???? ---- 11?1 ????") | half << 5 | writeback << 21 | up << 23 | pre << 24;
    uint32_t op = pattern(0x01000d0) | half << 5 | writeback << 21 | up << 23 | pre << 24;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionLoadRegister(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0, 3),  /* m */ \
    bits(opcode,12,15),  /* d */ \
    bits(opcode,16,19),  /* n */ \
    bit1(opcode,22)      /* byte */
  for(unsigned byte = 0; byte < 2; ++byte) {
    //uint32_t op = pattern(".... 0001 0?00 ???? ???? ---- 1001 ????") | byte << 22;
    uint32_t op = pattern(0x1000090) | byte << 22;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionMemorySwap(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0, 3) | bits(opcode, 8,11) << 4,  /* immediate */ \
    bits(opcode,12,15),  /* d */ \
    bits(opcode,16,19),  /* n */ \
    bit1(opcode,20),     /* mode */ \
    bit1(opcode,21),     /* writeback */ \
    bit1(opcode,23),     /* up */ \
    bit1(opcode,24)      /* pre */
  for(unsigned mode = 0; mode < 2; ++mode)
  for(unsigned writeback = 0; writeback < 2; ++writeback)
  for(unsigned up = 0; up < 2; ++up)
  for(unsigned pre = 0; pre < 2; ++pre) {
    //uint32_t op = pattern(".... 000? ?1?? ???? ???? ???? 1011 ????") | mode << 20 | writeback << 21 | up << 23 | pre << 24;
    uint32_t op = pattern(0x04000b0) | mode << 20 | writeback << 21 | up << 23 | pre << 24;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionMoveHalfImmediate(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0, 3),  /* m */ \
    bits(opcode,12,15),  /* d */ \
    bits(opcode,16,19),  /* n */ \
    bit1(opcode,20),     /* mode */ \
    bit1(opcode,21),     /* writeback */ \
    bit1(opcode,23),     /* up */ \
    bit1(opcode,24)      /* pre */
  for(unsigned mode = 0; mode < 2; ++mode)
  for(unsigned writeback = 0; writeback < 2; ++writeback)
  for(unsigned up = 0; up < 2; ++up)
  for(unsigned pre = 0; pre < 2; ++pre) {
    //uint32_t op = pattern(".... 000? ?0?? ???? ???? ---- 1011 ????") | mode << 20 | writeback << 21 | up << 23 | pre << 24;
    uint32_t op = pattern(0x00000b0) | mode << 20 | writeback << 21 | up << 23 | pre << 24;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionMoveHalfRegister(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0,11),  /* immediate */ \
    bits(opcode,12,15),  /* d */ \
    bits(opcode,16,19),  /* n */ \
    bit1(opcode,20),     /* mode */ \
    bit1(opcode,21),     /* writeback */ \
    bit1(opcode,22),     /* byte */ \
    bit1(opcode,23),     /* up */ \
    bit1(opcode,24)      /* pre */
  for(unsigned immediatePart = 0; immediatePart < 16; ++immediatePart)
  for(unsigned mode = 0; mode < 2; ++mode)
  for(unsigned writeback = 0; writeback < 2; ++writeback)
  for(unsigned byte = 0; byte < 2; ++byte)
  for(unsigned up = 0; up < 2; ++up)
  for(unsigned pre = 0; pre < 2; ++pre) {
    //uint32_t op = pattern(".... 010? ???? ???? ???? ???? ???? ????")
    uint32_t op = pattern(0x4000000)
                | immediatePart << 4 | mode << 20 | writeback << 21 | byte << 22 | up << 23 | pre << 24;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionMoveImmediateOffset(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0,15),  /* list */ \
    bits(opcode,16,19),  /* n */ \
    bit1(opcode,20),     /* mode */ \
    bit1(opcode,21),     /* writeback */ \
    bit1(opcode,22),     /* type */ \
    bit1(opcode,23),     /* up */ \
    bit1(opcode,24)      /* pre */
  for(unsigned listPart = 0; listPart < 16; ++listPart)
  for(unsigned mode = 0; mode < 2; ++mode)
  for(unsigned writeback = 0; writeback < 2; ++writeback)
  for(unsigned type = 0; type < 2; ++type)
  for(unsigned up = 0; up < 2; ++up)
  for(unsigned pre = 0; pre < 2; ++pre) {
    //uint32_t op = pattern(".... 100? ???? ???? ???? ???? ???? ????")
    uint32_t op = pattern(0x8000000)
                | listPart << 4 | mode << 20 | writeback << 21 | type << 22 | up << 23 | pre << 24;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionMoveMultiple(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0, 3),  /* m */ \
    bits(opcode, 5, 6),  /* type */ \
    bits(opcode, 7,11),  /* shift */ \
    bits(opcode,12,15),  /* d */ \
    bits(opcode,16,19),  /* n */ \
    bit1(opcode,20),     /* mode */ \
    bit1(opcode,21),     /* writeback */ \
    bit1(opcode,22),     /* byte */ \
    bit1(opcode,23),     /* up */ \
    bit1(opcode,24)      /* pre */
  for(unsigned type = 0; type < 4; ++type)
  for(unsigned shiftLo = 0; shiftLo < 2; ++shiftLo)
  for(unsigned mode = 0; mode < 2; ++mode)
  for(unsigned writeback = 0; writeback < 2; ++writeback)
  for(unsigned byte = 0; byte < 2; ++byte)
  for(unsigned up = 0; up < 2; ++up)
  for(unsigned pre = 0; pre < 2; ++pre) {
    //uint32_t op = pattern(".... 011? ???? ???? ???? ???? ???0 ????")
    uint32_t op = pattern(0x6000000)
                | type << 5 | shiftLo << 7 | mode << 20 | writeback << 21 | byte << 22 | up << 23 | pre << 24;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionMoveRegisterOffset(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode,12,15),  /* d */ \
    bit1(opcode,22)      /* mode */
  for(unsigned mode = 0; mode < 2; ++mode) {
    //uint32_t op = pattern(".... 0001 0?00 ---- ???? ---- 0000 ----") | mode << 22;
    uint32_t op = pattern(0x1000000) | mode << 22;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionMoveToRegisterFromStatus(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0, 7),  /* immediate */ \
    bits(opcode, 8,11),  /* rotate */ \
    bits(opcode,16,19),  /* field */ \
    bit1(opcode,22)      /* mode */
  for(unsigned immediateHi = 0; immediateHi < 16; ++immediateHi)
  for(unsigned mode = 0; mode < 2; ++mode) {
    //uint32_t op = pattern(".... 0011 0?10 ???? ---- ???? ???? ????") | immediateHi << 4 | mode << 22;
    uint32_t op = pattern(0x3200000) | immediateHi << 4 | mode << 22;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionMoveToStatusFromImmediate(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0, 3),  /* m */ \
    bits(opcode,16,19),  /* field */ \
    bit1(opcode,22)      /* mode */
  for(unsigned mode = 0; mode < 2; ++mode) {
    //uint32_t op = pattern(".... 0001 0?10 ???? ---- ---- 0000 ????") | mode << 22;
    uint32_t op = pattern(0x1200000) | mode << 22;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionMoveToStatusFromRegister(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0, 3),  /* m */ \
    bits(opcode, 8,11),  /* s */ \
    bits(opcode,12,15),  /* n */ \
    bits(opcode,16,19),  /* d */ \
    bit1(opcode,20),     /* save */ \
    bit1(opcode,21)      /* accumulate */
  for(unsigned save = 0; save < 2; ++save)
  for(unsigned accumulate = 0; accumulate < 2; ++accumulate) {
    //uint32_t op = pattern(".... 0000 00?? ???? ???? ???? 1001 ????") | save << 20 | accumulate << 21;
    uint32_t op = pattern(0x0000090) | save << 20 | accumulate << 21;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionMultiply(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0, 3),  /* m */ \
    bits(opcode, 8,11),  /* s */ \
    bits(opcode,12,15),  /* l */ \
    bits(opcode,16,19),  /* h */ \
    bit1(opcode,20),     /* save */ \
    bit1(opcode,21),     /* accumulate */ \
    bit1(opcode,22)      /* sign */
  for(unsigned save = 0; save < 2; ++save)
  for(unsigned accumulate = 0; accumulate < 2; ++accumulate)
  for(unsigned sign = 0; sign < 2; ++sign) {
    //uint32_t op = pattern(".... 0000 1??? ???? ???? ???? 1001 ????") | save << 20 | accumulate << 21 | sign << 22;
    uint32_t op = pattern(0x0800090) | save << 20 | accumulate << 21 | sign << 22;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionMultiplyLong(arguments); };
  }
  #undef arguments

  #define arguments \
    bits(opcode, 0,23)  /* immediate */
  for(unsigned immediateLo = 0; immediateLo < 16; ++immediateLo)
  for(unsigned immediateHi = 0; immediateHi < 16; ++immediateHi) {
    //uint32_t op = pattern(".... 1111 ???? ???? ???? ???? ???? ????") | immediateLo << 4 | immediateHi << 20;
    uint32_t op = pattern(0xf000000) | immediateLo << 4 | immediateHi << 20;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionSoftwareInterrupt(arguments); };
  }
  #undef arguments

  #define arguments
  for(unsigned id = 0; id < 4096; ++id) {
    if(armInstruction[id]) continue;
    //uint32_t op = pattern(".... ???? ???? ---- ---- ---- ???? ----") | bits(id,0,3) << 4 | bits(id,4,11) << 20;
    uint32_t op = pattern(0x0000000) | bits(id,0,3) << 4 | bits(id,4,11) << 20;
    unsigned index = (op & 0x0ff00000) >> 16 | (op & 0x000000f0) >> 4;
    assert(!armInstruction[index]);
    armInstruction[index] = [&](uint32_t) { return armInstructionUndefined(arguments); };
  }
  #undef arguments

  #undef bit1
  #undef bits
  #undef pattern
}

void ARM7TDMI::armALU(uint8_t mode, uint8_t d, uint8_t n, uint32_t rm) {
  uint32_t rn = r(n);

  switch(mode) {
  case  0: r(d) = BIT(rn & rm); break;  //AND
  case  1: r(d) = BIT(rn ^ rm); break;  //EOR
  case  2: r(d) = SUB(rn, rm, 1); break;  //SUB
  case  3: r(d) = SUB(rm, rn, 1); break;  //RSB
  case  4: r(d) = ADD(rn, rm, 0); break;  //ADD
  case  5: r(d) = ADD(rn, rm, cpsr().c); break;  //ADC
  case  6: r(d) = SUB(rn, rm, cpsr().c); break;  //SBC
  case  7: r(d) = SUB(rm, rn, cpsr().c); break;  //RSC
  case  8:        BIT(rn & rm); break;  //TST
  case  9:        BIT(rn ^ rm); break;  //TEQ
  case 10:        SUB(rn, rm, 1); break;  //CMP
  case 11:        ADD(rn, rm, 0); break;  //CMN
  case 12: r(d) = BIT(rn | rm); break;  //ORR
  case 13: r(d) = BIT(rm); break;  //MOV
  case 14: r(d) = BIT(rn & ~rm); break;  //BIC
  case 15: r(d) = BIT(~rm); break;  //MVN
  }

  if(exception() && d == 15 && (opcode & 1 << 20)) {
    cpsr() = spsr();
  }
}

void ARM7TDMI::armMoveToStatus(uint8_t field, uint8_t mode, uint32_t data) {
  if(mode && (cpsr().m == PSR::USR || cpsr().m == PSR::SYS)) return;
  PSR& psr = mode ? spsr() : cpsr();

  if(field & 1) {
    if(mode || privileged()) {
      psr.m = data >> 0 & 31;
      psr.t = data >> 5 & 1;
      psr.f = data >> 6 & 1;
      psr.i = data >> 7 & 1;
      if(!mode && psr.t) r(15).data += 2;
    }
  }

  if(field & 8) {
    psr.v = data >> 28 & 1;
    psr.c = data >> 29 & 1;
    psr.z = data >> 30 & 1;
    psr.n = data >> 31 & 1;
  }
}

void ARM7TDMI::armInstructionBranch
(uint32_t displacement, uint8_t link) {
  if(link) r(14) = r(15) - 4;
  r(15) = r(15) + signextend<int32_t,24>(displacement) * 4;
}

void ARM7TDMI::armInstructionBranchExchangeRegister(uint8_t m) {
  uint32_t address = r(m);
  cpsr().t = address & 1;
  r(15) = address;
}

void ARM7TDMI::armInstructionDataImmediate
(uint8_t immediate, uint8_t shift, uint8_t d, uint8_t n, uint8_t save, uint8_t mode) {
  if (save) {}
  uint32_t data = immediate;
  carry = cpsr().c;
  if(shift) data = ROR(data, shift << 1);
  armALU(mode, d, n, data);
}

void ARM7TDMI::armInstructionDataImmediateShift
(uint8_t m, uint8_t type, uint8_t shift, uint8_t d, uint8_t n, uint8_t save, uint8_t mode) {
  if (save) {}
  uint32_t rm = r(m);
  carry = cpsr().c;

  switch(type) {
  case 0: rm = LSL(rm, shift); break;
  case 1: rm = LSR(rm, shift ? (unsigned)shift : 32); break;
  case 2: rm = ASR(rm, shift ? (unsigned)shift : 32); break;
  case 3: rm = shift ? ROR(rm, shift) : RRX(rm); break;
  }

  armALU(mode, d, n, rm);
}

void ARM7TDMI::armInstructionDataRegisterShift
(uint8_t m, uint8_t type, uint8_t s, uint8_t d, uint8_t n, uint8_t save, uint8_t mode) {
  if (save) {}
  uint8_t rs = r(s) + (s == 15 ? 4 : 0);
  uint32_t rm = r(m) + (m == 15 ? 4 : 0);
  carry = cpsr().c;

  switch(type) {
  case 0: rm = LSL(rm, rs < 33 ? rs : (uint8_t)33); break;
  case 1: rm = LSR(rm, rs < 33 ? rs : (uint8_t)33); break;
  case 2: rm = ASR(rm, rs < 32 ? rs : (uint8_t)32); break;
  case 3: if(rs) rm = ROR(rm, rs & 31 ? unsigned(rs & 31) : 32); break;
  }

  armALU(mode, d, n, rm);
}

void ARM7TDMI::armInstructionLoadImmediate
(uint8_t immediate, uint8_t half, uint8_t d, uint8_t n, uint8_t writeback, uint8_t up, uint8_t pre) {
  uint32_t rn = r(n);

  if(pre == 1) rn = up ? rn + immediate : rn - immediate;
  if(next()) { in.data = load((half ? Half : Byte) | Nonsequential | Signed, rn); if(stalled) return; }
  if(next()) { idle(); if(stalled) return; }
  if(pre == 0) rn = up ? rn + immediate : rn - immediate;

  if(pre == 0 || writeback) r(n) = rn;
  r(d) = in.data;
}

void ARM7TDMI::armInstructionLoadRegister
(uint8_t m, uint8_t half, uint8_t d, uint8_t n, uint8_t writeback, uint8_t up, uint8_t pre) {
  uint32_t rn = r(n);
  uint32_t rm = r(m);

  if(pre == 1) rn = up ? rn + rm : rn - rm;
  if(next()) { in.data = load((half ? Half : Byte) | Nonsequential | Signed, rn); if(stalled) return; }
  if(next()) { idle(); if(stalled) return; }
  if(pre == 0) rn = up ? rn + rm : rn - rm;

  if(pre == 0 || writeback) r(n) = rn;
  r(d) = in.data;
}

void ARM7TDMI::armInstructionMemorySwap
(uint8_t m, uint8_t d, uint8_t n, uint8_t byte) {
  if(next()) { in.data = load((byte ? Byte : Word) | Nonsequential, r(n)); if(stalled) return; }
  if(next()) { idle(); if(stalled) return; }
  if(next()) { store((byte ? Byte : Word) | Nonsequential, r(n), r(m)); if(stalled) return; }
  r(d) = in.data;
}

void ARM7TDMI::armInstructionMoveHalfImmediate
(uint8_t immediate, uint8_t d, uint8_t n, uint8_t mode, uint8_t writeback, uint8_t up, uint8_t pre) {
  uint32_t rn = r(n);

  if(pre == 1) rn = up ? rn + immediate : rn - immediate;
  if(mode == 1) {
    if(next()) { in.data = load(Half | Nonsequential, rn); if(stalled) return; }
    if(next()) { idle(); if(stalled) return; }
  }
  if(mode == 0 && next()) { store(Half | Nonsequential, rn, r(d)); if(stalled) return; }
  if(pre == 0) rn = up ? rn + immediate : rn - immediate;

  if(pre == 0 || writeback) r(n) = rn;
  if(mode == 1) r(d) = in.data;
}

void ARM7TDMI::armInstructionMoveHalfRegister
(uint8_t m, uint8_t d, uint8_t n, uint8_t mode, uint8_t writeback, uint8_t up, uint8_t pre) {
  uint32_t rn = r(n);
  uint32_t rm = r(m);

  if(pre == 1) rn = up ? rn + rm : rn - rm;
  if(mode == 1) {
    if(next()) { in.data = load(Half | Nonsequential, rn); if(stalled) return; }
    if(next()) { idle(); if(stalled) return; }
  }
  if(mode == 0 && next()) { store(Half | Nonsequential, rn, r(d)); if(stalled) return; }
  if(pre == 0) rn = up ? rn + rm : rn - rm;

  if(pre == 0 || writeback) r(n) = rn;
  if(mode == 1) r(d) = in.data;
}

void ARM7TDMI::armInstructionMoveImmediateOffset
(uint16_t immediate, uint8_t d, uint8_t n, uint8_t mode, uint8_t writeback, uint8_t byte, uint8_t up, uint8_t pre) {
  uint32_t rn = r(n);

  if(pre == 1) rn = up ? rn + immediate : rn - immediate;
  if(mode == 1) {
    if(next()) { in.data = load((byte ? Byte : Word) | Nonsequential, rn); if(stalled) return; }
    if(next()) { idle(); if(stalled) return; }
  }
  if(mode == 0 && next()) { store((byte ? Byte : Word) | Nonsequential, rn, r(d)); if(stalled) return; }
  if(pre == 0) rn = up ? rn + immediate : rn - immediate;

  if(pre == 0 || writeback) r(n) = rn;
  if(mode == 1) r(d) = in.data;
}

void ARM7TDMI::armInstructionMoveMultiple
(uint16_t list, uint8_t n, uint8_t mode, uint8_t writeback, uint8_t type, uint8_t up, uint8_t pre) {
  size_t bcount = std::bitset<16>(list).count();
  if(next()) {
    uint32_t rn = r(n);
    if(pre == 0 && up == 1) rn = rn + 0;  //IA
    if(pre == 1 && up == 1) rn = rn + 4;  //IB
    if(pre == 1 && up == 0) rn = rn - bcount * 4 + 0;  //DB
    if(pre == 0 && up == 0) rn = rn - bcount * 4 + 4;  //DA
    in.address = rn;

    if(writeback && mode == 1) {
      if(up == 1) r(n) = r(n) + bcount * 4;  //IA,IB
      if(up == 0) r(n) = r(n) - bcount * 4;  //DA,DB
    }

    in.mode = cpsr().m;
    in.usr = false;
    if(type && mode == 1 && !(list & 0x8000)) in.usr = true;
    if(type && mode == 0) in.usr = true;
    if(in.usr) cpsr().m = PSR::USR;

    in.index = 0;
    in.access = Nonsequential;
  }

  //in.index is the next register, in.address its address
  if(next()) {
    for(; in.index < 16; ++in.index) {
      if(!(list & 1 << in.index)) continue;
      if(mode == 1) {
        uint32_t word = read(Word | in.access, in.address);
        if(stalled) return;
        r(in.index) = word;
      }
      if(mode == 0) { write(Word | in.access, in.address, r(in.index)); if(stalled) return; }
      in.address += 4;
      in.access = Sequential;
    }
  }

  if(next() && in.usr) cpsr().m = in.mode;

  if(mode) {
    if(next()) { idle(); if(stalled) return; }
    if(type && (list & 0x8000) && cpsr().m != PSR::USR && cpsr().m != PSR::SYS) {
      cpsr() = spsr();
    }
  } else {
    pipeline.nonsequential = true;
  }

  if(writeback && mode == 0) {
    if(up == 1) r(n) = r(n) + bcount * 4;  //IA,IB
    if(up == 0) r(n) = r(n) - bcount * 4;  //DA,DB
  }
}

void ARM7TDMI::armInstructionMoveRegisterOffset
(uint8_t m, uint8_t type, uint8_t shift, uint8_t d, uint8_t n, uint8_t mode, uint8_t writeback, uint8_t byte, uint8_t up, uint8_t pre) {
  uint32_t rn = r(n);
  if(next()) {
    uint32_t rm = r(m);
    carry = cpsr().c;

    switch(type) {
    case 0: rm = LSL(rm, shift); break;
    case 1: rm = LSR(rm, shift ? (unsigned)shift : 32); break;
    case 2: rm = ASR(rm, shift ? (unsigned)shift : 32); break;
    case 3: rm = shift ? ROR(rm, shift) : RRX(rm); break;
    }
    in.offset = rm;
  }
  uint32_t rm = in.offset;

  if(pre == 1) rn = up ? rn + rm : rn - rm;
  if(mode == 1) {
    if(next()) { in.data = load((byte ? Byte : Word) | Nonsequential, rn); if(stalled) return; }
    if(next()) { idle(); if(stalled) return; }
  }
  if(mode == 0 && next()) { store((byte ? Byte : Word) | Nonsequential, rn, r(d)); if(stalled) return; }
  if(pre == 0) rn = up ? rn + rm : rn - rm;

  if(pre == 0 || writeback) r(n) = rn;
  if(mode == 1) r(d) = in.data;
}

void ARM7TDMI::armInstructionMoveToRegisterFromStatus
(uint8_t d, uint8_t mode) {
  if(mode && (cpsr().m == PSR::USR || cpsr().m == PSR::SYS)) return;
  r(d) = mode ? spsr() : cpsr();
}

void ARM7TDMI::armInstructionMoveToStatusFromImmediate
(uint8_t immediate, uint8_t rotate, uint8_t field, uint8_t mode) {
  uint32_t data = immediate;
  if(rotate) data = ROR(data, rotate << 1);
  armMoveToStatus(field, mode, data);
}

void ARM7TDMI::armInstructionMoveToStatusFromRegister
(uint8_t m, uint8_t field, uint8_t mode) {
  armMoveToStatus(field, mode, r(m));
}

void ARM7TDMI::armInstructionMultiply
(uint8_t m, uint8_t s, uint8_t n, uint8_t d, uint8_t save, uint8_t accumulate) {
  if (save) {}
  uint32_t multiplier = r(s);
  if(next()) {
    in.index = accumulate + 1;
    if(multiplier >>  8 && multiplier >>  8 != 0xffffff) ++in.index;
    if(multiplier >> 16 && multiplier >> 16 !=   0xffff) ++in.index;
    if(multiplier >> 24 && multiplier >> 24 !=     0xff) ++in.index;
  }
  if(next()) { idles(); if(stalled) return; }

  uint32_t product = (accumulate ? r(n) : 0) + r(m) * multiplier;
  if(opcode & 1 << 20) {
    cpsr().z = product == 0;
    cpsr().n = product >> 31;
  }
  r(d) = product;
}

void ARM7TDMI::armInstructionMultiplyLong
(uint8_t m, uint8_t s, uint8_t l, uint8_t h, uint8_t save, uint8_t accumulate, uint8_t sign) {
  uint64_t rm = r(m);
  uint64_t rs = r(s);

  if(next()) {
    in.index = accumulate + 2;
    if(sign) {
      if(rs >>  8 && rs >>  8 != 0xffffff) ++in.index;
      if(rs >> 16 && rs >> 16 !=   0xffff) ++in.index;
      if(rs >> 24 && rs >> 24 !=     0xff) ++in.index;
    } else {
      if(rs >>  8) ++in.index;
      if(rs >> 16) ++in.index;
      if(rs >> 24) ++in.index;
    }
  }
  if(next()) { idles(); if(stalled) return; }

  if(sign) {
    rm = (int32_t)rm;
    rs = (int32_t)rs;
  }

  uint64_t rd = rm * rs;
  if(accumulate) rd += (uint64_t)r(h) << 32 | (uint64_t)r(l);

  r(h) = rd >> 32;
  r(l) = rd >>  0;

  if(save) {
    cpsr().z = rd == 0;
    cpsr().n = rd >> 63 & 1;
  }
}

void ARM7TDMI::armInstructionSoftwareInterrupt(uint32_t immediate) {
  if (immediate) {}
  exception(PSR::SVC, 0x08);
}

void ARM7TDMI::armInstructionUndefined() {
  exception(PSR::UND, 0x04);
}

void ARM7TDMI::serialize(serializer& s) {
  processor.serialize(s);
  pipeline.serialize(s);
  s.boolean(carry);
  s.boolean(irq);

  if(s.version >= 0x00020104) {
    s.integer(opcode);
    s.integer(in.address);
    s.integer(in.data);
    s.integer(in.offset);
    s.integer(in.step);
    s.integer(in.index);
    s.integer(in.mode);
    s.integer(in.access);
    s.boolean(in.reload);
    s.boolean(in.skip);
    s.boolean(in.usr);
  }
}

void ARM7TDMI::Processor::serialize(serializer& s) {
  s.integer(r0.data);
  s.integer(r1.data);
  s.integer(r2.data);
  s.integer(r3.data);
  s.integer(r4.data);
  s.integer(r5.data);
  s.integer(r6.data);
  s.integer(r7.data);
  s.integer(r8.data);
  s.integer(r9.data);
  s.integer(r10.data);
  s.integer(r11.data);
  s.integer(r12.data);
  s.integer(r13.data);
  s.integer(r14.data);
  s.integer(r15.data);
  cpsr.serialize(s);
  s.integer(fiq.r8.data);
  s.integer(fiq.r9.data);
  s.integer(fiq.r10.data);
  s.integer(fiq.r11.data);
  s.integer(fiq.r12.data);
  s.integer(fiq.r13.data);
  s.integer(fiq.r14.data);
  fiq.spsr.serialize(s);
  s.integer(irq.r13.data);
  s.integer(irq.r14.data);
  irq.spsr.serialize(s);
  s.integer(svc.r13.data);
  s.integer(svc.r14.data);
  svc.spsr.serialize(s);
  s.integer(abt.r13.data);
  s.integer(abt.r14.data);
  abt.spsr.serialize(s);
  s.integer(und.r13.data);
  s.integer(und.r14.data);
  und.spsr.serialize(s);
}

ARM7TDMI::PSR::operator uint32_t() const {
  return m << 0 | t << 5 | f << 6 | i << 7 | v << 28 | c << 29 | z << 30 | n << 31;
}

ARM7TDMI::PSR& ARM7TDMI::PSR::operator=(uint32_t data) {
  m = data >>  0 & 31;
  t = data >>  5 & 1;
  f = data >>  6 & 1;
  i = data >>  7 & 1;
  v = data >> 28 & 1;
  c = data >> 29 & 1;
  z = data >> 30 & 1;
  n = data >> 31 & 1;
  return *this;
}

void ARM7TDMI::PSR::serialize(serializer& s) {
  s.integer(m);
  s.boolean(t);
  s.boolean(f);
  s.boolean(i);
  s.boolean(v);
  s.boolean(c);
  s.boolean(z);
  s.boolean(n);
}

void ARM7TDMI::Pipeline::serialize(serializer& s) {
  //older states have a THUMB flag after each instruction, always clear
  bool thumb = false;
  s.integer(reload);
  s.integer(nonsequential);
  s.integer(fetch.address);
  s.integer(fetch.instruction);
  if(s.version < 0x00020104) s.boolean(thumb);
  s.integer(decode.address);
  s.integer(decode.instruction);
  if(s.version < 0x00020104) s.boolean(thumb);
  s.integer(execute.address);
  s.integer(execute.instruction);
  if(s.version < 0x00020104) s.boolean(thumb);
}

#undef _s
#undef _move
#undef _comp
#undef _save

ARM7TDMI::ARM7TDMI() {
  armInitialize();
}

void ARM7TDMI::power() {
  processor = {};
  processor.r15.modify = [&] { pipeline.reload = true; };
  pipeline = {};
  carry = 0;
  irq = 0;
  in = {};
  stalled = false;
  cpsr().f = 1;
  exception(PSR::SVC, 0x00);
}

}
