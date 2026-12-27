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
