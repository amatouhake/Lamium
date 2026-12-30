#include "ui/TextFit.h"
#include <limits>
#include <utility>
void check(bool, char const*);
void textFitTests() {
    using lamium::ui::fitLabel;
    using lamium::ui::wrapLabel;
    auto measure = [](std::string_view text) {
        float width = 0;
        for (unsigned char c : text) if ((c & 0xc0) != 0x80) width += c < 128 ? 1 : 2;
        return width;
    };
    check(fitLabel("abc",3,measure) == "abc", "exact fitting labels remain unchanged");
    check(fitLabel("abcdefgh",6,measure) == "abc...", "long labels reserve ellipsis width");
    check(fitLabel("日本語設定",7,measure) == "日本...", "Japanese truncation preserves whole characters");
    check(fitLabel("A🌿日本語",6,measure) == "A🌿...", "four-byte characters survive truncation");
    check(fitLabel("abcdef",2,measure).empty(), "too little space for ellipsis draws no text");
    check(fitLabel("a",0,measure).empty() && fitLabel("a",std::numeric_limits<float>::quiet_NaN(),measure).empty(),
          "invalid label width draws no text");
    check(wrapLabel("one two three",7,3,measure) == std::vector<std::string>{"one two", "three"},
          "paragraphs wrap at word boundaries");
    check(wrapLabel("one three",6,3,measure) == std::vector<std::string>{"one", "three"},
          "words move intact to the following line");
    check(wrapLabel("日本語設定",4,3,measure) == std::vector<std::string>{"日本", "語設", "定"},
          "Japanese descriptions wrap at complete characters");
    check(wrapLabel("A🌿日本語",3,3,measure) == std::vector<std::string>{"A🌿", "日", "..."},
          "bounded paragraphs preserve emoji and truncate the final line");
    check(wrapLabel("abcdefghi",4,2,measure) == std::vector<std::string>{"abcd", "e..."},
          "unbroken text wraps and reserves final ellipsis");
    check(wrapLabel("one\ntwo\nthree",7,2,measure) == std::vector<std::string>{"one", "two ..."},
          "explicit line breaks cannot escape the final line budget");
    check(wrapLabel("日本",1,3,measure).empty() && wrapLabel("abc",4,0,measure).empty(),
          "unrenderable paragraphs terminate without partial characters");
    using lamium::ui::wrapFullText;
    check(wrapFullText("日本語設定",4,measure) == std::vector<std::string>{"日本", "語設", "定"}
        && wrapFullText("a\n\nb",4,measure) == std::vector<std::string>{"a", "", "b"}
        && wrapFullText("🌿日本",1,measure) == std::vector<std::string>{"🌿", "日", "本"},
        "full help preserves blank lines and every complete UTF-8 codepoint without ellipsis");
    check(wrapFullText("Shift + ホイール1段で",12,measure) == std::vector<std::string>{"Shift + ホイ", "ール1段で"}
        && wrapFullText("設定ですMinecraft",10,measure) == std::vector<std::string>{"設定です", "Minecraft"},
        "Japanese breaks between characters, not back at an earlier space; a Latin word moves whole");
    check(wrapFullText("あいう。えお",6,measure) == std::vector<std::string>{"あい", "う。え", "お"}
        && wrapFullText("転送: 1個",4,measure) == std::vector<std::string>{"転", "送:", "1個"},
        "a line never begins with closing punctuation");
    check(wrapFullText("Каменная кирпичная стена",20,measure) == std::vector<std::string>{"Каменная", "кирпичная", "стена"}
        && wrapFullText("Würfel größer",12,measure) == std::vector<std::string>{"Würfel", "größer"},
        "Cyrillic and accented Latin words move whole: only Japanese and Chinese break between characters");
    using lamium::ui::RunKind;
    auto zero = [](std::string_view glyph) { return glyph == "件"; };
    auto runs = lamium::ui::labelRuns("10 件あり", zero);
    check(runs.size() == 3 && runs[0].text == "10 " && runs[0].kind == RunKind::Ascii && runs[1].text == "件"
              && runs[1].kind == RunKind::Zero && runs[2].text == "あり" && runs[2].kind == RunKind::Wide,
          "a zero-wide character is a run of its own between the ASCII and the other text");
    using lamium::ui::lineDraw;
    auto one = [](lamium::ui::LineDraw d, bool raised) { return d.oneCall && d.raiseWhole == raised; };
    check(one(lineDraw(false, true, true, false, false), false) && one(lineDraw(true, false, true, false, false), false)
              && one(lineDraw(true, true, true, false, false), false) && one(lineDraw(true, true, false, false, false), true)
              && one(lineDraw(true, true, false, false, true), true),
          "a centered or right-aligned line is one call, raised whole only when all Latin (L-425)");
    check(!lineDraw(true, true, true, false, true).oneCall && !lineDraw(true, true, true, true, false).oneCall
              && !lineDraw(false, false, true, true, false).oneCall,
          "a left-aligned mixed line keeps its raised runs; a zero-wide character always needs runs");
    auto pair = lamium::ui::labelRuns("件件", zero);
    check(pair.size() == 2 && pair[0].text == "件" && pair[1].text == "件", "zero-wide characters never share a run");
    check(lamium::ui::labelRuns("", zero).empty() && lamium::ui::labelRuns("条目", zero).size() == 1,
          "text without such a character keeps one run per script");
    check(lamium::ui::zeroGlyphs("条件 3 件", zero) == 2 && lamium::ui::zeroGlyphs("abc", zero) == 0,
          "zero-wide characters are counted for the width they are owed");
    auto code = [&](std::string_view glyph) { return glyph == "\xC2\xA7" || zero(glyph); };
    check(lamium::ui::zeroGlyphs("\xC2\xA7" "7件\xC2\xA7r", code) == 1, "a formatting code is owed no width");
    std::string const del = "Delete", confirm = "Confirm delete", brief = "Confirm";
    check(&lamium::ui::armedText(del, confirm, brief, false, 3, measure) == &del
              && &lamium::ui::armedText(del, confirm, brief, true, 14, measure) == &confirm
              && &lamium::ui::armedText(del, confirm, brief, true, 13, measure) == &brief,
          "an armed button says what a second press does, or just Confirm where that would be cut");
    check(lamium::ui::armedTextWidth("Delete", "Confirm delete", measure) == 14
              && lamium::ui::armedTextWidth("すべて既定に戻す", "Reset", measure) == 16,
          "a press-twice button sized by its text holds the longer of its two labels");
    std::string const every = "Ignore on every Lever", all = "Ignore on all";
    check(&lamium::ui::fittingText(every, all, 21, measure) == &every && &lamium::ui::fittingText(every, all, 20, measure) == &all,
          "a label takes its short form only where the full one would be cut");
}
