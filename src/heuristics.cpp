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

#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

#include "heuristics.hpp"
#include "logger.hpp"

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
