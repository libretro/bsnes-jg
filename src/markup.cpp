/*
 * bsnes-jg - Super Nintendo emulator
 *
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

#include <sstream>
#include <vector>

#include "byuuML/byuuML.hpp"

#include "markup.hpp"

namespace BML {

class streamreader : public byuuML::reader {
    char buf[512];
    std::istream& is;
    void read_more(const char*& begin, const char*& end) override {
        begin = buf;
        if(!is) {
            end = begin;
            return;
        }
        is.read(buf, sizeof(buf));
        end = begin + is.gcount();
    }
public:
    streamreader(std::istream& _is) : is(_is) {}
};

//a child's value without the spaces before it, or nothing if there is no such child
static std::string value(const byuuML::document& doc, const byuuML::node& node, const char* name) {
    for (auto&& child : byuuML::node_in_document(node, doc)) {
        if (child.get_name() == name) {
            std::string str(child.get_data());
            str.erase(0, str.find_first_not_of(' '));
            return str;
        }
    }

    return {};
}

static unsigned hex(const std::string& str) {
    return str.empty() ? 0 : std::stoi(str, nullptr, 16);
}

//"00-3f,80-bf" as ranges; a single number is a range of one
static std::vector<SuperFamicom::Bus::Range> ranges(const std::string& list) {
    std::vector<SuperFamicom::Bus::Range> out;
    std::stringstream ss(list);

    for (std::string str; std::getline(ss, str, ',');) {
        size_t dash = str.find('-');
        unsigned lo = std::stoul(str, nullptr, 16);
        out.push_back({lo, dash == std::string::npos ? lo : (unsigned)std::stoul(str.substr(dash + 1), nullptr, 16)});
    }

    return out;
}

static void maps(std::vector<SuperFamicom::Board::Map>& out, const byuuML::document& doc, const byuuML::node& node) {
    for (auto&& child : byuuML::node_in_document(node, doc)) {
        if (child.get_name() != "map") continue;
        SuperFamicom::Board::Map map;
        const std::string address = value(doc, child, "address");
        size_t colon = address.find(':');
        map.banks = ranges(address.substr(0, colon));
        map.addresses = ranges(address.substr(colon + 1));
        map.size = hex(value(doc, child, "size"));
        map.base = hex(value(doc, child, "base"));
        map.mask = hex(value(doc, child, "mask"));
        out.push_back(map);
    }
}

static SuperFamicom::Board::Memory memory(const byuuML::document& doc, const byuuML::node& node) {
    SuperFamicom::Board::Memory mem;
    mem.type = value(doc, node, "type");
    mem.size = hex(value(doc, node, "size"));
    mem.content = value(doc, node, "content");
    mem.manufacturer = value(doc, node, "manufacturer");
    mem.architecture = value(doc, node, "architecture");
    mem.identifier = value(doc, node, "identifier");
    maps(mem.maps, doc, node);
    return mem;
}

static SuperFamicom::Board::Slot slot(const byuuML::document& doc, const byuuML::node& node) {
    SuperFamicom::Board::Slot s;
    s.type = value(doc, node, "type");
    maps(s.maps, doc, node);
    for (auto&& child : byuuML::node_in_document(node, doc)) {
        if (child.get_name() == "rom") maps(s.rom, doc, child);
        else if (child.get_name() == "ram") maps(s.ram, doc, child);
    }
    return s;
}

static void convert(SuperFamicom::Board& board, const byuuML::document& doc, const byuuML::node& node) {
    board = SuperFamicom::Board();

    for (auto&& child : byuuML::node_in_document(node, doc)) {
        const std::string& name = child.get_name();
        if (name == "memory") {
            board.memory.push_back(memory(doc, child));
        }
        else if (name == "slot") {
            board.slots.push_back(slot(doc, child));
        }
        else if (name == "rtc") {
            SuperFamicom::Board::RTC rtc;
            rtc.manufacturer = value(doc, child, "manufacturer");
            maps(rtc.maps, doc, child);
            for (auto&& c : byuuML::node_in_document(child, doc)) {
                if (c.get_name() == "memory") rtc.memory.push_back(memory(doc, c));
            }
            board.rtc.push_back(rtc);
        }
        else if (name == "processor") {
            SuperFamicom::Board::Processor p;
            p.architecture = value(doc, child, "architecture");
            p.identifier = value(doc, child, "identifier");
            maps(p.maps, doc, child);
            for (auto&& c : byuuML::node_in_document(child, doc)) {
                if (c.get_name() == "memory") {
                    p.memory.push_back(memory(doc, c));
                }
                else if (c.get_name() == "slot") {
                    board.slots.push_back(slot(doc, c));
                }
                else if (c.get_name() == "dip") {
                    //only the first processor is asked
                    if (board.processors.empty()) board.dip = true;
                }
                else if (c.get_name() == "mcu") {
                    maps(p.mcu.maps, doc, c);
                    for (auto&& m : byuuML::node_in_document(c, doc)) {
                        if (m.get_name() == "memory") {
                            p.mcu.memory.push_back(memory(doc, m));
                        }
                        else if (m.get_name() == "slot") {
                            p.mcu.slots.push_back(slot(doc, m));
                            board.slots.push_back(p.mcu.slots.back());
                        }
                    }
                }
            }
            board.processors.push_back(p);
        }
    }
}

bool board(const std::string& text, const std::string& name, SuperFamicom::Board& out) {
    std::stringstream ss;
    ss << text;
    std::istream& is = ss;

    streamreader bmlreader(is);
    byuuML::document doc(bmlreader);

    for (auto&& node : doc) {
        if (node.get_name() != "board") continue;

        std::string b = node.get_data();
        b.erase(0, b.find_first_not_of(' '));
        if (b == name) {
            convert(out, doc, node);
            return true;
        }
        else if (b.find("(") != std::string::npos) {
            std::string v = b;
            v.erase(0, v.find_first_of("(") + 1);
            v.erase(v.find_first_of(")"), v.length());
            b.erase(b.find_last_of('-') + 1, b.length());

            std::stringstream ss_ver(v);

            while(std::getline(ss_ver, v, ',')) {
                if (b + v == name) {
                    convert(out, doc, node);
                    return true;
                }
            }
        }
    }

    return false;
}

//every memory and oscillator below a node, in the order they are written
static void parts(SuperFamicom::Game& game, const byuuML::document& doc, const byuuML::node& node) {
    for (auto&& child : byuuML::node_in_document(node, doc)) {
        if (child.get_name() == "memory") {
            SuperFamicom::Game::Memory mem;
            mem.type = value(doc, child, "type");
            mem.size = std::stoi(value(doc, child, "size"), nullptr, 16);
            mem.content = value(doc, child, "content");
            mem.manufacturer = value(doc, child, "manufacturer");
            mem.architecture = value(doc, child, "architecture");
            mem.identifier = value(doc, child, "identifier");
            for (auto&& c : byuuML::node_in_document(child, doc)) {
                if (c.get_name() == "volatile") mem.nonVolatile = false;
            }
            game.memoryList.push_back(mem);
        }
        else if (child.get_name() == "oscillator") {
            game.oscillatorList.push_back({(unsigned)std::stoi(value(doc, child, "frequency"))});
        }
        parts(game, doc, child);
    }
}

bool game(std::istream& is, const std::string& sha256, SuperFamicom::Game& out) {
    streamreader bmlreader(is);
    byuuML::document doc(bmlreader);

    for (auto&& node : doc) {
        if (node.get_name() != "game" || value(doc, node, "sha256") != sha256) continue;

        out.title = value(doc, node, "title");
        out.region = value(doc, node, "region");
        out.revision = value(doc, node, "revision");
        out.board = value(doc, node, "board");
        parts(out, doc, node);
        return true;
    }

    return false;
}

}
