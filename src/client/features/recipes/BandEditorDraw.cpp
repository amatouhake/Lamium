#include "features/recipes/BandEditorDraw.h"
#include "app/Runtime.h"
#include "features/recipes/BandEditor.h"
#include "ui/HudEditorLayout.h"
#include "ui/ListViewWidgets.h"
#include "ui/Localization.h"
#include "ui/SettingsRows.h"
#include "ui/TextFit.h"
#include "ui/Widgets.h"
#include <algorithm>
#include <string>
#include <utility>

namespace lamium::recipes::bandEditor {
namespace {
using band::Box;
bool on = false;
bool armed = false; // "Reset layout" pressed once
struct Dragging {
    band::editor::Drag drag;
    band::Layout start;
    std::vector<band::Placed> startPlaced; // hits are taken on these, so the preview does not move the targets
    band::Regions regions;
    Box tray;
    band::editor::Aim aim;
};
std::optional<Dragging> dragging;
struct Sizing {
    int region = 0, first = 0, second = 0;
    float startShare = 0, startAt = 0, length = 0;
    band::Layout start, now;
};
std::optional<Sizing> sizing;
bool sliding = false; // the opacity's slider is held
// The last frame's controls, for this frame's press.
Box trayBox, resetBox, doneBox, trackBox;
std::vector<std::pair<band::Page, Box>> chips; // the tray's chips that can be dragged
Box settingsBox; // the off line's button, which asks for the switch of `settingsPage`
band::Page settingsPage = band::Page::Items;
std::optional<band::Page> switchAsked;
struct Line { int region, first, second; Box box; float length; };
std::vector<Line> lines;

std::string pageName(band::Page page) { return ui::translated("band.page." + std::string(band::pageNames[static_cast<size_t>(page)])); }
void save(band::Layout const& layout) {
    auto preferences = Runtime::instance().preferences();
    preferences.inventory.bands = band::normalized(layout);
    Runtime::instance().save(preferences);
}
// The panels' background opacity (L-470): the option the settings list does not show, set here.
settings::Option const* backdropOption() {
    static auto const* option = settings::find("inventory.recipesBackdrop");
    return option && option->numeric ? option : nullptr;
}
// The slider follows the pointer in the option's own steps; saved only when the value changes.
void slideTo(float px) {
    auto const* option = backdropOption();
    if (!option) return;
    float const value = settings::stepAt(option->numeric->steps(), ui::sliderFractionAt(px, trackBox.x, trackBox.w));
    if (option->read(*Runtime::instance().snapshot()) == settings::OptionValue{value}) return;
    auto preferences = Runtime::instance().preferences();
    option->numeric->write(preferences, value);
    preferences.normalize();
    Runtime::instance().save(preferences);
}
// "Reset layout": the default layout and the default opacity, in one save.
void resetAll() {
    auto preferences = Runtime::instance().preferences();
    preferences.inventory.bands = band::defaultLayout();
    if (auto const* option = backdropOption()) settings::resetOption(preferences, *option, Settings{});
    Runtime::instance().save(preferences);
}
void dashed(MinecraftUIRenderContext& context, Box box, ui::Rgb color, float opacity) {
    for (auto const& dash : ui::hud_editor::dashedFrame({box.x, box.y, box.w, box.h}, 3, 2))
        ui::fill(context, dash.x, dash.y, dash.horizontal ? dash.length : 1, dash.horizontal ? 1 : dash.length, color, opacity);
}
}
bool active() { return on; }
void start(band::Page) {
    on = true, armed = false, sliding = false;
    dragging.reset(), sizing.reset(), switchAsked.reset();
}
void stop() {
    on = false, armed = false, sliding = false;
    dragging.reset(), sizing.reset(), switchAsked.reset();
}
std::optional<band::Page> takeSwitchAsked() { return std::exchange(switchAsked, std::nullopt); }
band::Layout layout(band::Layout const& saved) {
    if (dragging && dragging->aim.preview) return *dragging->aim.preview;
    if (sizing) return sizing->now;
    return saved;
}
void draw(MinecraftUIRenderContext& context, Input const& input, band::Layout const& saved, band::Regions const& regions,
          std::array<bool, band::pageCount> const& pageOn, std::vector<band::Placed> const& placed, Box window, view::Late& late) {
    using namespace lamium::ui;
    if (!on) return;
    float const px = input.px, py = input.py;
    // Esc lets go of what is dragged; with nothing dragged it ends the editor.
    if (input.close) {
        if (dragging || sizing || sliding) dragging.reset(), sizing.reset(), sliding = false;
        else { stop(); return; }
    }
    if (sliding) {
        if (input.held) slideTo(px);
        else sliding = false;
    }
    // `saved` is this frame's copy of the settings: on the frame of a drop it is still the layout from before,
    // while the panels were placed by the preview. The layout just saved stands in for it, or the tray shows a
    // dropped page's chip for a frame.
    std::optional<band::Layout> dropped;
    if (dragging) {
        if (input.held)
            dragging->aim = band::editor::aim(dragging->startPlaced, dragging->regions, dragging->start, dragging->drag, px, py, dragging->tray);
        else {
            if (dragging->aim.preview) save(*dragging->aim.preview), dropped = dragging->aim.preview;
            dragging.reset();
        }
    }
    if (sizing) {
        auto const region = sizing->region;
        float const at = band::across(region) ? px : py;
        if (input.held) sizing->now = band::editor::resize(sizing->start, region, sizing->first, sizing->startShare, at - sizing->startAt, sizing->length, sizing->second);
        else {
            save(sizing->now), dropped = sizing->now;
            sizing.reset();
        }
    }
    if (input.press && !dragging && !sizing && !sliding) {
        bool const onReset = resetBox.has(px, py);
        if (doneBox.has(px, py)) { stop(); return; }
        if (onReset) {
            if (armed) resetAll();
            armed = !armed;
        } else if (trackBox.has(px, py)) {
            armed = false, sliding = true;
            slideTo(px);
        } else {
            armed = false;
            auto beginDrag = [&](band::editor::Drag drag) {
                dragging = Dragging{drag, saved, placed, regions, trayBox, band::editor::aim(placed, regions, saved, drag, px, py, trayBox)};
            };
            auto chip = std::find_if(chips.begin(), chips.end(), [&](auto const& c) { return c.second.has(px, py); });
            auto line = std::find_if(lines.begin(), lines.end(), [&](Line const& l) { return l.box.has(px, py); });
            if (settingsBox.has(px, py)) switchAsked = settingsPage;
            else if (chip != chips.end()) beginDrag({chip->first});
            else if (line != lines.end()) {
                float const share = static_cast<float>(saved.regions[static_cast<size_t>(line->region)][static_cast<size_t>(line->first)].share);
                sizing = Sizing{line->region, line->first, line->second, share, band::across(line->region) ? px : py, line->length, saved, saved};
            } else
                for (auto const& panel : placed)
                    if (panel.shownIn == panel.region && panel.box.has(px, py)) { beginDrag({panel.page, panel.region, panel.index}); break; }
        }
    }
    band::Layout const shown = dropped ? *dropped : layout(saved);

    // The game's window under it is not what is being arranged.
    fill(context, window.x, window.y, window.w, window.h, palette::shade, .45f);
    // Regions: an empty one is dotted (it takes a panel whole); one too low for a row says where its panels went.
    for (int r = 0; r < band::regionCount; ++r) {
        Box const box = regions.boxes[static_cast<size_t>(r)];
        bool const any = std::any_of(placed.begin(), placed.end(), [&](band::Placed const& p) { return p.shownIn == r; });
        if (regions.usable(r) && !any) {
            dashed(context, {box.x + 1, box.y + 1, box.w - 2, box.h - 2}, palette::white, .3f);
            label(context, box.x, box.y + box.h / 2 - 4, box.w, translated("band.empty"), palette::faint, Align::Center);
        }
        bool const lends = !regions.usable(r) && std::any_of(placed.begin(), placed.end(), [&](band::Placed const& p) { return p.region == r && p.shownIn != r; });
        if (lends) {
            float const y = r == band::Top ? std::max(0.f, window.y - 10) : window.y + window.h + 1;
            label(context, window.x, y, window.w, translated(r == band::Top ? "band.lentLeft" : "band.lentRight"), palette::warning, Align::Center);
        }
    }
    // Panels: each outlined; one lent on this screen in the warning color; the one being dragged in the accent.
    for (auto const& panel : placed) {
        bool const moving = dragging && panel.page == dragging->drag.page;
        if (moving) {
            frame(context, panel.box.x, panel.box.y, panel.box.w, panel.box.h, palette::accent, 1);
            frame(context, panel.box.x + 1, panel.box.y + 1, panel.box.w - 2, panel.box.h - 2, palette::accent, 1);
        } else if (panel.shownIn != panel.region) frame(context, panel.box.x, panel.box.y, panel.box.w, panel.box.h, palette::warning, .9f);
        else dashed(context, panel.box, palette::white, .55f);
    }
    // The lines between panels of a region, which size them.
    lines.clear();
    if (!dragging)
        for (size_t i = 0; i + 1 < placed.size(); ++i) {
            auto const& a = placed[i];
            auto const& b = placed[i + 1];
            // The next panel shown: pages switched off may lie between the two in the layout (L-478).
            if (a.shownIn != b.shownIn || a.region != a.shownIn || b.region != b.shownIn || b.index <= a.index) continue;
            bool const side = band::across(a.region);
            Box const box = side ? Box{b.box.x - 1, a.box.y + 2, 3, a.box.h - 4} : Box{a.box.x + 2, b.box.y - 1, a.box.w - 4, 3};
            Box const area = regions.boxes[static_cast<size_t>(a.region)];
            std::vector<int> showing;
            for (auto const& p : placed) if (p.region == a.region && p.shownIn == a.region) showing.push_back(p.index);
            lines.push_back({a.region, a.index, b.index, box, band::editor::shareLength(shown, a.region, showing, side ? area.w : area.h)});
            bool const lit = box.has(px, py) || (sizing && sizing->region == a.region && sizing->first == a.index);
            fill(context, box.x, box.y, box.w, box.h, lit ? palette::accent : palette::white, lit ? 1.f : .35f);
        }
    // The editor's own panel over the game's window: what to do, the pages not placed, the panels' opacity, Reset layout and Done.
    auto const* backdrop = backdropOption();
    auto backdropText = [&](float value) { return backdrop ? optionValueText(*backdrop, settings::OptionValue{value}, [](std::string_view key) { return translated(key); }) : std::string(); };
    // As wide as the widest value, so the track keeps its length while it is dragged.
    float valueWidth = 0;
    if (backdrop) {
        for (float each : settings::widestValues(*backdrop->numeric)) valueWidth = std::max(valueWidth, textWidth(context, backdropText(each)));
        valueWidth += 2;
    }
    // The tray's chips, the pages not placed, laid out first: a second row of them makes the panel taller.
    namespace be = band::editor;
    auto const trayPages = be::unplaced(shown);
    std::vector<std::string> chipNames;
    std::vector<float> chipWidths;
    for (auto page : trayPages) {
        chipNames.push_back(pageName(page));
        chipWidths.push_back(textWidth(context, chipNames.back()) + 10);
    }
    // The lines on as many lines as they need in this language and window.
    auto const narrow = be::ownPanel(window, valueWidth);
    auto wrapped = [&](std::string const& text, float width, size_t most) {
        return wrapLabel(text, width, most, [&](std::string_view part) { return textWidth(context, part); });
    };
    // The tray's line says what a drop there does only while a panel that can go there is carried.
    bool const carrying = dragging && !dragging->drag.fromTray();
    auto hintLines = wrapped(translated("band.hint"), narrow.box.w - 2 * be::hintInset, 3);
    auto trayLines = wrapped(translated(carrying ? "band.trayDrop" : "band.tray"), narrow.tray.w - 2 * be::trayInset, 3);
    // The pages whose feature is off, named on a line under the tray; its button leads to the first one's switch.
    auto const offPages = be::offPages(pageOn);
    std::string settingsText = translated("band.offSettings");
    float const settingsW = textWidth(context, settingsText) + 10;
    std::vector<std::string> offLines;
    if (!offPages.empty()) {
        std::string names;
        for (auto page : offPages) names += (names.empty() ? std::string() : translated("band.offJoin")) + pageName(page);
        offLines = wrapped(translated("band.off", names), narrow.tray.w - settingsW - 4, 2);
    }
    auto const chipRows = be::chipRows(chipWidths, 0, 0, narrow.tray.w - 2 * be::trayInset);
    auto const own = be::ownPanel(window, valueWidth, chipRows.rows, static_cast<int>(hintLines.size()), static_cast<int>(trayLines.size()),
                                  offPages.empty() ? 0 : std::max(1, static_cast<int>(offLines.size())));
    float const x = own.box.x, y = own.box.y, w = own.box.w, h = own.box.h;
    panel(context, x, y, w, h, opacity::floating);
    frame(context, x, y, w, h, palette::white, .14f);
    label(context, x, y + 4, w, translated("band.layoutLink"), palette::text, Align::Center);
    for (size_t i = 0; i < hintLines.size(); ++i)
        label(context, x + be::hintInset, y + 14 + static_cast<float>(i) * be::linePitch, w - 2 * be::hintInset, std::move(hintLines[i]), palette::faint, Align::Center);
    trackBox = backdrop ? own.track : Box{};
    if (backdrop) {
        float const value = std::get<float>(backdrop->read(*Runtime::instance().snapshot()));
        label(context, own.name.x, own.name.y, own.name.w, splitLabel(translated(backdrop->label)).name, palette::text);
        slider(context, own.track.x, own.track.y, own.track.w, settings::stepFraction(backdrop->numeric->steps(), value), sliding);
        label(context, own.value.x, own.value.y, own.value.w, backdropText(value), palette::text, Align::Right);
    }
    trayBox = own.tray;
    bool const trayLit = dragging && dragging->aim.target.kind == band::editor::Kind::Tray && dragging->aim.preview;
    frame(context, trayBox.x, trayBox.y, trayBox.w, trayBox.h, trayLit ? palette::warning : palette::white, trayLit ? 1.f : .2f);
    for (size_t i = 0; i < trayLines.size(); ++i)
        label(context, trayBox.x + be::trayInset, trayBox.y + 2 + static_cast<float>(i) * be::linePitch, trayBox.w - 2 * be::trayInset, std::move(trayLines[i]), palette::faint);
    chips.clear();
    for (size_t i = 0; i < trayPages.size(); ++i) {
        Box const chip{trayBox.x + be::trayInset + chipRows.boxes[i].x, own.chipsY + chipRows.boxes[i].y, chipRows.boxes[i].w, chipRows.boxes[i].h};
        drawButton(context, chip.x, chip.y, chip.w, chip.h, std::move(chipNames[i]), !dragging && chip.has(px, py));
        chips.push_back({trayPages[i], chip});
    }
    settingsBox = {};
    if (!offPages.empty()) {
        settingsBox = {own.off.x + own.off.w - settingsW, own.off.y, settingsW, 12};
        settingsPage = offPages.front();
        for (size_t i = 0; i < offLines.size(); ++i)
            label(context, own.off.x, own.off.y + 2 + static_cast<float>(i) * be::linePitch, own.off.w - settingsW - 4, std::move(offLines[i]), palette::dim);
        drawButton(context, settingsBox.x, settingsBox.y, settingsBox.w, settingsBox.h, std::move(settingsText), !dragging && settingsBox.has(px, py));
    }
    std::string const resetLabel = translated("hudEditor.resetAll"), resetConfirm = translated("confirm.resetLayout");
    std::string done = translated("hudEditor.done");
    float const resetW = armedWidth(context, resetLabel, resetConfirm, 10), doneW = textWidth(context, done) + 10;
    float const bx = x + (w - resetW - 4 - doneW) / 2;
    resetBox = {bx, own.buttonsY, resetW, 12};
    doneBox = {bx + resetW + 4, own.buttonsY, doneW, 12};
    drawDangerButton(context, resetBox.x, resetBox.y, resetBox.w, resetBox.h, armedLabel(context, resetLabel, resetConfirm, armed, resetW),
                     resetBox.has(px, py), armed);
    drawButton(context, doneBox.x, doneBox.y, doneBox.w, doneBox.h, std::move(done), doneBox.has(px, py), ButtonKind::Primary);
    // What is dragged follows the pointer; where a drop takes nothing it says so (nothing over its own place).
    if (dragging) {
        bool const warn = band::editor::refused(dragging->drag, dragging->aim);
        std::string text = pageName(dragging->drag.page);
        if (warn) text = translated("band.cannot", text);
        float const tw = textWidth(context, text) + 8;
        // A refusal, not a destructive action: the warning color, its text dark and without the shadow.
        fill(context, px + 6, py + 6, tw, 11, warn ? palette::warning : palette::accentDeep, .95f);
        labelScaled(context, px + 10, py + 7, tw - 8, std::move(text), 1.f, warn ? palette::panel : palette::text, Align::Left, !warn);
    }
    late.tip.clear(), late.tipLines.clear();
}
}
