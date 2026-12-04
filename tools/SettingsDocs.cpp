// Writes docs/settings/<language>.md: every row of the settings screen in its order, in each of the
// game's languages, from the same strings and defaults the game build uses (L-451). CI regenerates the
// files and fails on a difference, so the list cannot drift from the screen.
// Usage: LamiumSettingsDocs [output directory]  (default docs/settings, run from the repository)
#include "input/Actions.h"
#include "input/Binding.h"
#include "input/FixedPresses.h"
#include "settings/Options.h"
#include "settings/Settings.h"
#include "ui/SettingsRows.h"
#include "ui/Translations.h"
#include <format>
#include <fstream>
#include <iostream>
#include <set>
#include <string>

using namespace lamium;

namespace {
struct Language {
    std::string_view locale, file, name, intro;
};
// The page's own two sentences are not game strings: they live here, one per language.
constexpr Language languages[] = {
    {"en_US", "en", "English",
        "Every setting on the Lamium Settings screen (`L`), in the screen's order. In parentheses: the default key, "
        "if there is one, and the state after a fresh install. Generated from the game's own texts; how features are "
        "used and their limits are in [Features](../FEATURES.md)."},
    {"ja_JP", "ja", "日本語",
        "Lamium の設定画面（`L`）の全項目を、画面と同じ順に並べています。かっこ内は既定のキー（あるもの）と、"
        "入れた直後の状態です。ゲーム内の文言から生成しています。使い方と制限は [Features](../FEATURES.md)（英語）にあります。"},
    {"zh_CN", "zh-CN", "简体中文",
        "Lamium 设置界面（`L`）中的全部设置，按界面顺序排列。括号内为默认按键（如有）和初次安装后的状态。"
        "本页由游戏内文本生成；用法和限制见 [Features](../FEATURES.md)（英文）。"},
    {"zh_TW", "zh-TW", "繁體中文",
        "Lamium 設定畫面（`L`）中的全部設定，依畫面順序排列。括號內為預設按鍵（如有）與初次安裝後的狀態。"
        "本頁由遊戲內文字產生；用法與限制見 [Features](../FEATURES.md)（英文）。"},
};

struct Page {
    std::string_view locale;
    std::string tr(std::string_view key) const { return std::string(ui::translations::find(key, locale)); }
    // Sentences are joined by a space in English and directly in Chinese and Japanese.
    std::string join(std::string a, std::string const& b) const {
        if (a.empty()) return b;
        if (b.empty()) return a;
        return a + (locale == "en_US" ? " " : "") + b;
    }
};

// Game text as Markdown: no emphasis, code, links or HTML of its own; one line.
std::string text(std::string_view in) {
    std::string out;
    for (char c : in) {
        if (c == '\n') { out += ' '; continue; }
        if (std::string_view("\\`*_[]<").find(c) != std::string_view::npos) out += '\\';
        out += c;
    }
    return out;
}

// Keyboard keys by their printed names (the same in every language); mouse and wheel by the game's words.
std::string keyName(input::Token token, Page const& page) {
    if (token.device == input::Device::Wheel) return page.tr(token.code > 0 ? "wheelUp" : "wheelDown");
    if (token.device == input::Device::Mouse) {
        if (token.code == 1) return page.tr("mouse.left");
        if (token.code == 2) return page.tr("mouse.right");
        if (token.code == 3) return page.tr("mouse.middle");
        auto pattern = page.tr("mouseButton");
        return std::vformat(pattern, std::make_format_args(token.code));
    }
    int const code = token.code;
    if ((code >= 0x30 && code <= 0x39) || (code >= 0x41 && code <= 0x5A)) return std::string(1, static_cast<char>(code));
    if (code >= 0x70 && code <= 0x87) return std::format("F{}", code - 0x6F);
    switch (code) {
    case 0x08: return "Backspace";
    case 0x09: return "Tab";
    case 0x0D: return "Enter";
    case 0x10: return "Shift";
    case 0x11: return "Ctrl";
    case 0x12: return "Alt";
    case 0x1B: return "Esc";
    case 0x20: return "Space";
    case 0x21: return "Page Up";
    case 0x22: return "Page Down";
    case 0x23: return "End";
    case 0x24: return "Home";
    case 0x25: return "Left";
    case 0x26: return "Up";
    case 0x27: return "Right";
    case 0x28: return "Down";
    case 0x2D: return "Insert";
    case 0x2E: return "Delete";
    case 0xBA: return ";";
    case 0xBB: return "=";
    case 0xBC: return ",";
    case 0xBD: return "-";
    case 0xBE: return ".";
    case 0xBF: return "/";
    case 0xC0: return "`";
    case 0xDB: return "[";
    case 0xDC: return "\\";
    case 0xDD: return "]";
    case 0xDE: return "'";
    }
    return std::format("#{}", code);
}
std::string keys(input::Chord const& chord, Page const& page) {
    std::string out;
    for (auto token : chord) out += (out.empty() ? "" : "+") + keyName(token, page);
    return out.empty() ? std::string{} : "`" + out + "`";
}
std::string fixedKeys(input::FixedPress const& press, Page const& page) {
    std::string out;
    for (int i = 0; i < input::fixedCapCount(press); ++i) {
        auto const& cap = press.caps[static_cast<size_t>(i)];
        out += (out.empty() ? "" : "+") + (cap.text.empty() ? keyName(cap.token, page) : page.tr(cap.text));
    }
    return out.empty() ? std::string{} : "`" + out + "`";
}
std::string behavior(input::Action action, Page const& page) {
    auto b = input::actions[static_cast<size_t>(action)].behavior;
    return page.tr(b == input::Behavior::Hold ? "behavior.hold" : b == input::Behavior::Toggle ? "behavior.toggle" : "behavior.press");
}
// "(a · b)" from the parts that are present.
std::string facts(std::initializer_list<std::string> parts) {
    std::string out;
    for (auto const& part : parts)
        if (!part.empty()) out += (out.empty() ? "" : " · ") + part;
    return out.empty() ? std::string{} : " (" + out + ")";
}
std::string onOff(bool on, Page const& page) { return page.tr(on ? "on" : "off"); }

// One row as a list line, or nothing for a row that only opens a screen.
std::string row(ui::SettingsRow const& r, Settings const& value, Page const& page) {
    switch (r.kind) {
    case ui::RowKind::Feature: {
        auto const& f = *r.feature;
        std::string state;
        if (auto option = settings::find(f.toggle)) state = onOff(std::get<bool>(option->read(value)), page);
        else if (isSessionFeature(f.id)) state = onOff(false, page);
        std::string key, help = page.tr(f.description);
        if (auto primary = ui::primaryAction(f)) {
            key = keys(input::defaultChord(*primary), page);
            // How its key acts, said only where a key is bound by default.
            if (!key.empty()) help = page.join(help, behavior(*primary, page));
        }
        std::string name = "**" + text(page.tr(f.name)) + "**";
        if (f.experimental) name += " *" + text(page.tr("experimental")) + "*";
        return "- " + name + facts({key, state}) + ": " + text(help);
    }
    case ui::RowKind::Option: {
        auto const& o = *r.option;
        auto v = o.read(value);
        std::string shown;
        if (auto flag = std::get_if<bool>(&v)) shown = onOff(*flag, page);
        else shown = ui::optionValueText(o, v, [&](std::string_view key) { return page.tr(key); });
        std::string key;
        if (auto linked = ui::optionAction(o.id)) key = keys(input::defaultChord(*linked), page);
        else if (auto press = ui::fixedPressOf(o.id)) key = fixedKeys(*press, page);
        auto help = page.tr("help." + std::string(o.id));
        if (help.empty()) help = page.tr(r.feature->description);
        if (o.numeric && !o.numeric->names) {
            auto pattern = page.tr("numberRangeLine");
            help = page.join(help, std::vformat(pattern, std::make_format_args(o.numeric->minimum, o.numeric->maximum)));
        }
        return "  - **" + text(ui::splitLabel(page.tr(o.label)).name) + "**" + facts({key, shown}) + ": " + text(help);
    }
    case ui::RowKind::Action: {
        auto const action = *r.action;
        auto name = ui::actionName(page.tr(ui::actionTranslationKey(action, true)));
        auto help = page.join(page.tr("help.key." + std::string(input::actions[static_cast<size_t>(action)].id)), behavior(action, page));
        return "  - **" + text(name) + "**" + facts({keys(input::defaultChord(action), page)}) + ": " + text(help);
    }
    case ui::RowKind::Fixed: {
        auto const& press = input::fixedPresses[static_cast<size_t>(r.press)];
        std::string name = page.tr(press.name);
        if (auto option = settings::find(press.option)) name = ui::splitLabel(page.tr(option->label)).name;
        return "  - **" + text(name) + "**" + facts({fixedKeys(press, page)});
    }
    default:
        return {};
    }
}

std::string pageText(Language const& language) {
    Page const page{language.locale};
    std::string out = "<!-- Generated by tools/SettingsDocs.cpp from src/ "
                      "(xmake build LamiumSettingsDocs && xmake run LamiumSettingsDocs). Do not edit. -->\n\n";
    out += "# Lamium " + page.tr("settingsTitle") + "\n\n";
    std::string links;
    for (auto const& other : languages)
        links += (links.empty() ? "" : " · ")
            + (&other == &language ? std::string(other.name) : std::format("[{}]({}.md)", other.name, other.file));
    out += links + "\n\n" + std::string(language.intro) + "\n";

    std::set<std::string_view> all;
    for (auto const& f : ui::features) all.insert(f.id);
    Settings const value{};
    auto english = [](std::string_view key) { return std::string(ui::translations::find(key, "en_US")); };
    for (auto section : ui::sections) {
        auto const sectionName = page.tr(section);
        out += "\n## " + text(sectionName) + "\n";
        for (auto const& r : ui::buildSettingsRows(false, section, ui::SearchQuery{}, all, english)) {
            if (r.kind == ui::RowKind::Section) {
                auto const groupName = page.tr(r.group);
                if (groupName != sectionName) out += "\n### " + text(groupName) + "\n";
                out += "\n";
                continue;
            }
            auto line = row(r, value, page);
            if (!line.empty()) out += line + "\n";
        }
    }
    return out;
}
}

int main(int argc, char** argv) {
    if (argc > 2) {
        std::cerr << "usage: LamiumSettingsDocs [output directory]\n";
        return 2;
    }
    std::string const dir = argc == 2 ? argv[1] : "docs/settings";
    for (auto const& language : languages) {
        std::ofstream file(dir + "/" + std::string(language.file) + ".md", std::ios::binary);
        file << pageText(language);
        if (!file) {
            std::cerr << "cannot write " << dir << "/" << language.file << ".md\n";
            return 1;
        }
    }
    return 0;
}
