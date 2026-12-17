/*
 * bsnes-jg - Super Nintendo emulator
 *
 * Copyright (C) 2004-2020 byuu
 * Copyright (C) 2020-2024 Rupert Carmichael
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

namespace SuperFamicom {

// SNES controller port pinout:
//  -------------------------------
// | (1) (2) (3) (4) | (5) (6) (7) )
//  -------------------------------
// pin    name     port1                            port2
//  1:    +5v
//  2:    clock    $4016 read                       $4017 read
//  3:    latch    $4016.d0 write                   $4016.d0 write
//  4:    data1    $4016.d0 read                    $4017.d0 read
//  5:    data2    $4016.d1 read                    $4017.d1 read
//  6:    iobit    $4201.d6 write; $4213.d6 read    $4201.d7 write; $4213.d7 read
//  7:    gnd

struct Controller {
  Controller(unsigned);
  virtual ~Controller();

  bool iobit();
  void iobit(bool);

  void setPoll(void *ptr, int (*cb)(const void*, unsigned, unsigned)) {
    udata = ptr;
    poll = cb;
  }

  virtual uint8_t data() { return 0; }
  virtual void latch(bool) {}
  virtual void latch() {}  // light guns
  virtual void serialize(serializer&) {}

  const unsigned port;
  void *udata = nullptr;
  int (*poll)(const void*, unsigned, unsigned);
};

struct ControllerPort {
  void connect(unsigned, void*, int (*)(const void*, unsigned, unsigned));

  void power(unsigned);
  void unload();
  void serialize(serializer&);

  unsigned port;
  unsigned type = 0;
  Controller* device = nullptr;
};

extern ControllerPort controllerPort1;
extern ControllerPort controllerPort2;

}
