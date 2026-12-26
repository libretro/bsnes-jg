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

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

#include "audio.hpp"

namespace SuperFamicom {

void Audio::setFrequency(double frequency) {
  _frequency = frequency;
}

void Audio::setBuffer(float *b) {
  buffer = b;
}

void Audio::setCallback(void *ptr, void (*cb)(const void*, size_t)) {
  udata = ptr;
  audioFrame = cb;
}

// Low to High
void Audio::setQuality(unsigned rsqual) {
  _rsqual = 2 - rsqual;
}

Stream* Audio::createStream(double frequency) {
  Stream *stream = new Stream;
  stream->reset(frequency);
  _streams.push_back(stream);
  return stream;
}

Stream::~Stream() {
  src_delete(srcstate);
}

void Stream::reset(double freq_in) {
  if (srcstate == nullptr) {
    int err;
    srcstate = src_new(audio._rsqual, 2, &err); // 2 channels
    memset(&srcdata, 0, sizeof(SRC_DATA)); // MUST be zero initialized
  }

  src_reset(srcstate);
  setFrequency(freq_in, audio._frequency);
}

void Stream::setFrequency(double freq_in, double freq_out) {
  process(); // What is already waiting was sampled at the old frequency
  inputFrequency = freq_in;
  if (freq_out) {
    outputFrequency = freq_out;
  }
  srcdata.src_ratio = outputFrequency / inputFrequency;
  src_set_ratio(srcstate, srcdata.src_ratio); // At once, not over a frame
}

void Stream::write(const int16_t samples[]) {
  queue_in.push_back(samples[0] / 32768.0f);
  queue_in.push_back(samples[1] / 32768.0f);
}

// Resample everything written since the last call, but for what is ahead
void Stream::process() {
  const size_t frames = (queue_in.size() - std::min(ahead, queue_in.size())) >> 1;
  if (!frames) return;

  const size_t held = queue_out.size();
  queue_out.resize(held + ((size_t(frames * srcdata.src_ratio) + 8) << 1));

  srcdata.data_in = queue_in.data();
  srcdata.data_out = queue_out.data() + held;
  srcdata.input_frames = frames;
  srcdata.output_frames = (queue_out.size() - held) >> 1;
  src_process(srcstate, &srcdata);

  queue_in.erase(queue_in.begin(),
    queue_in.begin() + (srcdata.input_frames_used << 1));
  queue_out.resize(held + (srcdata.output_frames_gen << 1));
}

Audio audio;

Audio::~Audio() {
  reset();
}

void Audio::reset() {
  for (Stream*& stream : _streams) {
    delete stream;
  }
  _streams.clear();
}

// Called at the end of a video frame: pass on the audio it came with, mixed
void Audio::frame() {
  for (Stream*& stream : _streams) {
    stream->process();
  }

  size_t samples = _streams.empty() ? 0 : _streams[0]->queue_out.size();

  for (Stream*& stream : _streams) {
    samples = std::min(samples, stream->queue_out.size());
  }

  // The streams may differ by a sample: what the shortest one has is output,
  // and whatever another has beyond that leads its next frame
  memset(buffer, 0, samples * sizeof(float));

  for (Stream*& stream : _streams) {
    for (size_t i = 0; i < samples; ++i) {
      buffer[i] += stream->queue_out[i];
    }
    stream->queue_out.erase(stream->queue_out.begin(),
      stream->queue_out.begin() + samples);
  }

  if (samples) {
    audioFrame(udata, samples);
  }
}

}
