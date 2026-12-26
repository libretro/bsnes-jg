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

#include <vector>

#include "memory.hpp"

namespace SuperFamicom {

bool Memory::GlobalWriteEnable = false;
Bus bus;

Memory::~Memory() {
  reset();
}

Bus::~Bus() {
  if(lookup) delete[] lookup;
  if(target) delete[] target;
}

void Bus::reset() {
  for(unsigned id = 0; id < 256; ++id) {
    reader[id] = nullptr;
    writer[id] = nullptr;
    counter[id] = 0;
  }

  if(lookup) delete[] lookup;
  if(target) delete[] target;

  lookup = new uint8_t [16 * 1024 * 1024]();
  target = new uint32_t[16 * 1024 * 1024]();

  for(unsigned page = 0; page < fastPageCount; ++page) {
    fastRead[page] = nullptr;
    fastWrite[page] = nullptr;
  }

  reader[0] = [](unsigned, uint8_t data) -> uint8_t { return data; };
  writer[0] = [](unsigned, uint8_t) -> void {};
}

unsigned Bus::map(
  const std::function<uint8_t (unsigned, uint8_t)>& read,
  const std::function<void  (unsigned, uint8_t)>& write,
  const std::vector<Range>& banks, const std::vector<Range>& addrs,
  unsigned size, unsigned base, unsigned mask,
  uint8_t* fastData, unsigned fastCapacity, bool fastWritable
) {
  unsigned id = 1;
  while(counter[id]) {
    if(++id >= 256) return printf("SFC error: bus map exhausted\n"), 0;
  }

  reader[id] = read;
  writer[id] = write;

  //rolling state for fast-page detection, updated as the range is walked
  unsigned fastPage = ~0u;   //page currently being examined
  unsigned fastBase = 0;     //target[] at the start of that page
  bool fastOk = false;       //page still a candidate

  for (const Range& bank : banks) {
    for (const Range& addr : addrs) {
      for(unsigned bank2 = bank.lo; bank2 <= bank.hi; ++bank2) {
        for(unsigned addr3 = addr.lo; addr3 <= addr.hi; ++addr3) {
          unsigned pid = lookup[bank2 << 16 | addr3];
          if(pid && --counter[pid] == 0) {
            reader[pid] = nullptr;
            writer[pid] = nullptr;
          }

          unsigned offset = reduce(bank2 << 16 | addr3, mask);
          if(size) base = mirror(base, size);
          if(size) offset = base + mirror(offset, size - base);
          unsigned full = bank2 << 16 | addr3;
          lookup[full] = id;
          target[full] = offset;
          ++counter[id];

          //A page qualifies only if this mapping supplies it from the first
          //byte to the last with target[] advancing by one each step, and the
          //whole page lies inside the backing store.
          if((full >> fastPageBits) != fastPage) {
            fastPage = full >> fastPageBits;
            fastRead[fastPage] = nullptr;
            fastWrite[fastPage] = nullptr;
            fastBase = offset;
            fastOk = fastData && (full & fastPageMask) == 0
                  && (uint64_t)offset + fastPageSize <= (uint64_t)fastCapacity;
          } else if(fastOk && offset != fastBase + (full & fastPageMask)) {
            fastOk = false;
          }

          if(fastOk && (full & fastPageMask) == fastPageMask) {
            fastRead[fastPage] = fastData + fastBase;
            if(fastWritable) fastWrite[fastPage] = fastData + fastBase;
          }
        }
      }
    }
  }

  return id;
}

void Bus::unmap(const std::vector<Range>& banks, const std::vector<Range>& addrs) {
  for (const Range& bank : banks) {
    for (const Range& addr : addrs) {
      for(unsigned bank2 = bank.lo; bank2 <= bank.hi; ++bank2) {
        for(unsigned addr3 = addr.lo; addr3 <= addr.hi; ++addr3) {
          unsigned pid = lookup[bank2 << 16 | addr3];
          if(pid && --counter[pid] == 0) {
            reader[pid] = nullptr;
            writer[pid] = nullptr;
          }

          lookup[bank2 << 16 | addr3] = 0;
          target[bank2 << 16 | addr3] = 0;
          fastRead[(bank2 << 16 | addr3) >> fastPageBits] = nullptr;
          fastWrite[(bank2 << 16 | addr3) >> fastPageBits] = nullptr;
        }
      }
    }
  }
}

}
