#pragma once
// A Mod Settings tab's rows and section headings as menu/modpage.cpp builds them from the settings registry, for the
// layout's unit tests (tests/test_modpage.cpp) and the layout preview (tools/modpreview): section by section, sections
// in the order they first appear in the registry, a heading before each named section.

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "modpagelogic.h"
#include "settings.h"

namespace modpagelogic {
struct TabItem : Item {
    std::string name;   // the row's page text (settings::PageText at the default value) or the heading
    std::string label;  // the setting's label (Setting::label) or the heading
    int setting = -1;   // index in settings::All(); -1 = heading
    bool button = false;  // an Action or Key row (a checkbox row without a checkbox)
    int padButton = -1;   // a controller button row (Setting::padButton): icons at both ends of its label line
};

// hudCustom: the HUD layout X / Y / size rows shown (Setting::visible: only with the HUD layout preset Custom), else
// hidden. Headings without a shown row are hidden by Arrange.
inline std::vector<TabItem> TabItems(std::string_view tab, bool hudCustom) {
    auto& all = settings::All();
    std::vector<std::string_view> sections;
    for (auto& s : all)
        if (settings::TabOf(s.group) == tab && s.page) {
            auto sec = settings::SectionOf(s.group);
            if (std::find(sections.begin(), sections.end(), sec) == sections.end()) sections.push_back(sec);
        }
    std::vector<TabItem> rows;
    for (auto sec : sections) {
        if (!sec.empty()) {
            TabItem h;
            h.kind = Kind::Heading;
            h.name = h.label = std::string(sec);
            rows.push_back(h);
        }
        for (int i = 0; i < static_cast<int>(all.size()); ++i) {
            auto& s = all[i];
            if (settings::TabOf(s.group) != tab || settings::SectionOf(s.group) != sec || !s.page) continue;
            TabItem r;
            bool slider = s.kind == settings::Kind::Float || s.kind == settings::Kind::Int ||
                          s.kind == settings::Kind::Choice;
            slider = slider && s.padAction < 0;  // a controller action row is a checkbox-style row (modpage.cpp)
            r.kind = slider ? Kind::Slider : Kind::Toggle;
            r.button = s.kind == settings::Kind::Action || s.kind == settings::Kind::Key || s.padAction >= 0;
            r.hidden = s.visible != nullptr && !hudCustom;
            r.focusable = !r.hidden;
            r.setting = i;
            r.name = settings::PageText(s, settings::Default(s));
            r.label = s.label;
            r.padButton = s.padButton;
            rows.push_back(r);
        }
    }
    return rows;
}
}  // namespace modpagelogic
