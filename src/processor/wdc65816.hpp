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

//WDC 65C816 CPU core
//* Ricoh 5A22
//* Nintendo SA-1

#pragma once

#include "endian.hpp"

namespace Processor {

struct WDC65816 {
  virtual ~WDC65816() = 0;
  virtual void idle() = 0;
  virtual void idleBranch() {}
  virtual void idleJump() {}
  virtual uint8_t read(unsigned) = 0;
  virtual void write(unsigned, uint8_t) = 0;
  virtual void lastCycle() = 0;
  virtual bool interruptPending() const = 0;
  virtual void interrupt();
  virtual bool synchronizing() const = 0;

  inline bool irq() const { return r.irq; }
  inline void irq(bool line) { r.irq = line; }

  union r16 {
    inline r16() : w(0) {}
    inline r16(unsigned data) : w(data) {}
    inline r16& operator=(unsigned);

    uint16_t w;
    struct { uint8_t order_lsb2(l, h); } r16_lsb2;
  };

  union r24 {
    inline r24() : d(0) {}
    inline r24(unsigned data) : d(data) {}
    inline r24& operator=(unsigned data);

    uint32_t d;
    struct { uint16_t order_lsb2(w, x); } r24_lsb2;
    struct { uint8_t order_lsb4(l, h, b, y); } r24_lsb4;
  };

  void power();

  inline void idleIRQ();
  inline void idle2();
  inline void idle4(uint16_t, uint16_t);
  inline void idle6(uint16_t);
  inline uint8_t fetch();
  inline uint8_t pull();
  void push(uint8_t data);
  inline uint8_t pullN();
  inline void pushN(uint8_t data);
  inline uint8_t readDirect(unsigned);
  inline void writeDirect(unsigned, uint8_t);
  inline uint8_t readDirectX(unsigned, unsigned);
  inline uint8_t readDirectN(unsigned);
  inline uint8_t readBank(unsigned);
  inline void writeBank(unsigned, uint8_t);
  inline uint8_t readLong(unsigned);
  inline void writeLong(unsigned, uint8_t);
  inline uint8_t readStack(unsigned);
  inline void writeStack(unsigned, uint8_t);

  using  alu8 = uint8_t (WDC65816::*)( uint8_t);
  using alu16 = uint16_t (WDC65816::*)(uint16_t);

  uint8_t algorithmADC8(uint8_t);
  uint16_t algorithmADC16(uint16_t);
  uint8_t algorithmAND8(uint8_t);
  uint16_t algorithmAND16(uint16_t);
  uint8_t algorithmASL8(uint8_t);
  uint16_t algorithmASL16(uint16_t);
  uint8_t algorithmBIT8(uint8_t);
  uint16_t algorithmBIT16(uint16_t);
  uint8_t algorithmCMP8(uint8_t);
  uint16_t algorithmCMP16(uint16_t);
  uint8_t algorithmCPX8(uint8_t);
  uint16_t algorithmCPX16(uint16_t);
  uint8_t algorithmCPY8(uint8_t);
  uint16_t algorithmCPY16(uint16_t);
  uint8_t algorithmDEC8(uint8_t);
  uint16_t algorithmDEC16(uint16_t);
  uint8_t algorithmEOR8(uint8_t);
  uint16_t algorithmEOR16(uint16_t);
  uint8_t algorithmINC8(uint8_t);
  uint16_t algorithmINC16(uint16_t);
  uint8_t algorithmLDA8(uint8_t);
  uint16_t algorithmLDA16(uint16_t);
  uint8_t algorithmLDX8(uint8_t);
  uint16_t algorithmLDX16(uint16_t);
  uint8_t algorithmLDY8(uint8_t);
  uint16_t algorithmLDY16(uint16_t);
  uint8_t algorithmLSR8(uint8_t);
  uint16_t algorithmLSR16(uint16_t);
  uint8_t algorithmORA8(uint8_t);
  uint16_t algorithmORA16(uint16_t);
  uint8_t algorithmROL8(uint8_t);
  uint16_t algorithmROL16(uint16_t);
  uint8_t algorithmROR8(uint8_t);
  uint16_t algorithmROR16(uint16_t);
  uint8_t algorithmSBC8(uint8_t);
  uint16_t algorithmSBC16(uint16_t);
  uint8_t algorithmTRB8(uint8_t);
  uint16_t algorithmTRB16(uint16_t);
  uint8_t algorithmTSB8(uint8_t);
  uint16_t algorithmTSB16(uint16_t);

  void ImmediateRead8(alu8);
  void ImmediateRead16(alu16);
  void BankRead8(alu8);
  void BankRead16(alu16);
  void BankRead8(alu8, r16);
  void BankRead16(alu16, r16);
  void LongRead8(alu8, r16 = {});
  void LongRead16(alu16, r16 = {});
  void DirectRead8(alu8);
  void DirectRead16(alu16);
  void DirectRead8(alu8, r16);
  void DirectRead16(alu16, r16);
  void IndirectRead8(alu8);
  void IndirectRead16(alu16);
  void IndexedIndirectRead8(alu8);
  void IndexedIndirectRead16(alu16);
  void IndirectIndexedRead8(alu8);
  void IndirectIndexedRead16(alu16);
  void IndirectLongRead8(alu8, r16 = {});
  void IndirectLongRead16(alu16, r16 = {});
  void StackRead8(alu8);
  void StackRead16(alu16);
  void IndirectStackRead8(alu8);
  void IndirectStackRead16(alu16);

  void BankWrite8(r16);
  void BankWrite16(r16);
  void BankWrite8(r16, r16);
  void BankWrite16(r16, r16);
  void LongWrite8(r16 = {});
  void LongWrite16(r16 = {});
  void DirectWrite8(r16);
  void DirectWrite16(r16);
  void DirectWrite8(r16, r16);
  void DirectWrite16(r16, r16);
  void IndirectWrite8();
  void IndirectWrite16();
  void IndexedIndirectWrite8();
  void IndexedIndirectWrite16();
  void IndirectIndexedWrite8();
  void IndirectIndexedWrite16();
  void IndirectLongWrite8(r16 = {});
  void IndirectLongWrite16(r16 = {});
  void StackWrite8();
  void StackWrite16();
  void IndirectStackWrite8();
  void IndirectStackWrite16();

  void ImpliedModify8(alu8, r16&);
  void ImpliedModify16(alu16, r16&);
  void BankModify8(alu8);
  void BankModify16(alu16);
  void BankIndexedModify8(alu8);
  void BankIndexedModify16(alu16);
  void DirectModify8(alu8);
  void DirectModify16(alu16);
  void DirectIndexedModify8(alu8);
  void DirectIndexedModify16(alu16);

  void Branch(bool = 1);
  void BranchLong();
  void JumpShort();
  void JumpLong();
  void JumpIndirect();
  void JumpIndexedIndirect();
  void JumpIndirectLong();
  void CallShort();
  void CallLong();
  void CallIndexedIndirect();
  void ReturnInterrupt();
  void ReturnShort();
  void ReturnLong();

  void BitImmediate8();
  void BitImmediate16();
  void NoOperation();
  void Prefix();
  void ExchangeBA();
  void BlockMove8(int);
  void BlockMove16(int);
  void Interrupt(r16);
  void instructionStop();
  void instructionWait();
  void ExchangeCE();
  void SetFlag(bool&);
  void ClearFlag(bool&);
  void ResetP();
  void SetP();
  void Transfer8(r16, r16&);
  void Transfer16(r16, r16&);
  void TransferCS();
  void TransferSX8();
  void TransferSX16();
  void TransferXS();
  void Push8(r16);
  void Push16(r16);
  void PushD();
  void Pull8(r16&);
  void Pull16(r16&);
  void PullD();
  void PullB();
  void PullP();
  void PushEffectiveAddress();
  void PushEffectiveIndirectAddress();
  void PushEffectiveRelativeAddress();

  void instruction();

  void serialize(serializer&);

  struct f8 {
    bool c = 0;  //carry
    bool z = 0;  //zero
    bool i = 0;  //interrupt disable
    bool d = 0;  //decimal mode
    bool x = 0;  //index register mode
    bool m = 0;  //accumulator mode
    bool v = 0;  //overflow
    bool n = 0;  //negative

    inline operator unsigned() const;
    inline f8& operator=(unsigned);
  };

  struct Registers {
    r24 pc;
    r16 a;
    r16 x;
    r16 y;
    r16 z;
    r16 s;
    r16 d;
     f8 p;

    uint8_t b;

    bool e   = 0;  //emulation mode
    bool irq = 0;  //IRQ pin (0 = low, 1 = trigger)
    bool wai = 0;  //raised during wai, cleared after interrupt triggered
    bool stp = 0;  //raised during stp, never cleared

    uint16_t vector;  //interrupt vector address
    uint32_t mar;     //memory address register
    uint8_t mdr;      //memory data register

    r24 u;  //temporary register
    r24 v;  //temporary register
    r24 w;  //temporary register
  } r;

  //the SA-1 stops at any step when it has caught up with the CPU: stalled is
  //set and everything returns. run again, an instruction skips the parts it
  //had finished, which it counts with next(), and resuming is set until the
  //access that stalled has finished. the CPU never stalls
  struct Temporaries {
    uint8_t step;    //parts the instruction finished before it stalled
    uint8_t calls;   //parts reached by the current run
    uint8_t opcode;
    bool pending;    //an idle cycle of WAI or STP stalled
  } in;
  bool stalled = false;
  bool resuming = false;

  inline bool next() { return in.calls++ >= in.step; }
};

WDC65816::r16& WDC65816::r16::operator=(unsigned data) {
  w = data;
  return *this;
}

WDC65816::r24& WDC65816::r24::operator=(unsigned data) {
  d = data;
  return *this;
}

WDC65816::f8::operator unsigned() const {
  return c << 0 | z << 1 | i << 2 | d << 3 | x << 4 | m << 5 | v << 6 | n << 7;
}

WDC65816::f8& WDC65816::f8::operator=(unsigned data) {
  c = data & 0x01;
  z = data & 0x02;
  i = data & 0x04;
  d = data & 0x08;
  x = data & 0x10;
  m = data & 0x20;
  v = data & 0x40;
  n = data & 0x80;
  return *this;
}

}
