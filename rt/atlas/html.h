// The Atlas inside the game: the page's texts written in HTML (help boxes, the wiki's cards, toasts) drawn as rich
// text: h3 / h4 headings, paragraphs, lists, and inside them b / strong, code, kbd, small, em, links (as text).
#pragma once
#include "gfx.h"
#include <string>
#include <vector>

namespace atlas {

struct Run { std::string t; bool bold = false, code = false, kbd = false, small = false, em = false, muted = false; };
struct Block { int kind = 0; std::vector<Run> runs; };   // kind: 0 p, 1 h4, 2 li, 3 h3
std::vector<Block> parseHtml(const std::string& html);
std::string stripTags(const std::string& html);          // the text alone (entities decoded)
std::string decodeEntities(const std::string& s);
// draws blocks in width w from (x, y); returns the height. size: the body text's size
float drawBlocks(Gfx& g, const std::vector<Block>& b, float x, float y, float w, float size, Col c, bool draw = true);
// one paragraph of inline HTML (toasts, notes), wrapped
float drawRich(Gfx& g, const std::string& html, float x, float y, float w, float size, Col c, bool draw = true, int align = 0);

}  // namespace atlas
