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
#include <vector>

#include <samplerate.h>

namespace SuperFamicom {

struct Interface;
struct Audio;
struct Stream;

struct Audio {
  ~Audio();
  Stream* createStream(double);
  void reset();
  void setFrequency(double);
  void setBuffer(float*);
  void setCallback(void*, void (*)(const void*, std::size_t));
  void setQuality(unsigned);
  void frame();

private:
  void (*audioFrame)(const void*, std::size_t);

  void *udata = nullptr;

  std::vector<Stream*> _streams;

  double _frequency = 48000.0;
  unsigned _rsqual = SRC_SINC_FASTEST;
  float *buffer = nullptr;

  friend struct Stream;
};

struct Stream {
  ~Stream();
  void reset(double);
  void setFrequency(double, double);
  void write(const int16_t samples[]);
  void process();

  template<typename... P> void sample(P&&... p) {
    int16_t samples[sizeof...(P)] = {std::forward<P>(p)...};
    write(samples);
  }

  SRC_STATE *srcstate = nullptr;
  SRC_DATA srcdata;
  std::vector<float> queue_in;
  std::vector<float> queue_out;
  std::size_t ahead = 0; // Samples at the end of queue_in from after this frame

private:
  double inputFrequency;
  double outputFrequency = 48000.0;
};

extern Audio audio;

}
