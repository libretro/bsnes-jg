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
#include "byuuML/byuuML_query.hpp"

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

// He bought? Dump eet.
static void dumpnode(std::ostream& out, const byuuML::document& document, const byuuML::node& node, int indent_level = 0) {
    for (int n = 0; n < indent_level; ++n) out << "  ";
    out << node.get_name();
    if (!node.get_data().empty()) out << ":" << node.get_data();
    out << "\n";

    for (auto&& child : byuuML::node_in_document(node, document)) {
        dumpnode(out, document, child, indent_level + 1);
    }
}

std::string gendoc(std::istream& is, std::string parent, std::string child, std::string val) {
    streamreader bmlreader(is);
    byuuML::document doc(bmlreader);

    for (auto&& node : doc) {
        byuuML::cursor p0 = node.query(doc, parent);
        if (p0) {
            byuuML::cursor p1 = node.query(doc, parent, child);
            if (p1) {
                std::string str(p1.value<std::string>());
                str.erase(0, str.find_first_not_of(' '));
                if (str == val) {
                    if (node.get_name() != parent) continue;
                    std::stringstream ss;
                    dumpnode(ss, doc, node);
                    return ss.str();
                }
            }
        }
    }

    return {};
}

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

std::string search(std::string text, std::vector<std::string> terms) {
    std::stringstream ss;
    ss << text;
    std::istream& is = ss;

    streamreader bmlreader(is);
    byuuML::document doc(bmlreader);

    for (auto&& node : doc) {
        byuuML::cursor c = node.query(doc, terms[0]);
        if (c) {
            for (size_t i = 1; i < terms.size(); ++i) {
                c = c.query(terms[i]);
            }
            if (c) {
                std::string str(c.value<std::string>());
                str.erase(0, str.find_first_not_of(' '));
                return str;
            }
        }
    }

    return {};
}

std::string searchNode(std::string text, std::vector<std::string> terms) {
    std::stringstream ss;
    ss << text;
    std::istream& is = ss;

    streamreader bmlreader(is);
    byuuML::document doc(bmlreader);

    for (auto&& node : doc) {
        byuuML::cursor c = node.query(doc, terms[0]);
        if (c) {
            for (size_t i = 1; i < terms.size(); ++i) {
                c = c.query(terms[i]);
            }
            if (c) {
                std::stringstream out;
                dumpnode(out, doc, c.get_node());
                return out.str();
            }
        }
    }

    return {};
}

static void traverse(std::vector<std::string>& ret, const byuuML::document& doc, const byuuML::node& node, std::string& term) {
    for (auto&& child : byuuML::node_in_document(node, doc)) {
        if (child.get_name() == term) {
            std::stringstream ss;
            dumpnode(ss, doc, child);
            ret.push_back(ss.str());
        }
        traverse(ret, doc, child, term);
    }
}

std::vector<std::string> searchList(std::string text, std::string term) {
    std::stringstream ss;
    ss << text;
    std::istream& is = ss;
    std::vector<std::string> ret;

    streamreader bmlreader(is);
    byuuML::document doc(bmlreader);

    for (auto&& node : doc) {
        traverse(ret, doc, node, term);
    }

    return ret;
}

bool exists(std::string text, std::vector<std::string> terms) {
    std::stringstream ss;
    ss << text;
    std::istream& is = ss;

    streamreader bmlreader(is);
    byuuML::document doc(bmlreader);

    for (auto&& node : doc) {
        byuuML::cursor c = node.query(doc, terms[0]);
        if (c) {
            for (size_t i = 1; i < terms.size(); ++i) {
                c = c.query(terms[i]);
            }
            if (c) {
                return true;
            }
        }
    }

    return false;
}

}
