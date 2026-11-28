#pragma once

#include "../settings_registry.h"
#include "../../../thirdparty/imgui/imgui.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace dev {
class SettingsPage {
    char search[128]{};
    int scope = -1;
    std::string category;
    std::vector<std::function<void()>> pending;

    static std::string Lower(std::string text)
    {
        std::transform(text.begin(), text.end(), text.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return text;
    }

    void Change(const std::string& key, settings::Value value)
    {
        pending.emplace_back([key, value = std::move(value)] { settings::Client().Set(key, value); });
    }

public:
    void Draw()
    {
        const auto& entries = settings::Client().Entries();
        ImGui::InputTextWithHint("Search", "Setting name or description", search, sizeof(search));
        const auto query = Lower(search);
        if (ImGui::BeginCombo("Scope", scope < 0 ? "All scopes" : settings::ScopeName(settings::Scope(scope))))
        {
            if (ImGui::Selectable("All scopes", scope < 0)) scope = -1;
            for (int i = 0; i < 3; ++i)
                if (ImGui::Selectable(settings::ScopeName(settings::Scope(i)), scope == i)) scope = i;
            ImGui::EndCombo();
        }
        if (ImGui::BeginCombo("Category", category.empty() ? "All categories" : category.c_str()))
        {
            if (ImGui::Selectable("All categories", category.empty())) category.clear();
            std::set<std::string> categories;
            for (const auto& entry : entries) categories.insert(entry.category);
            for (const auto& item : categories)
                if (ImGui::Selectable(item.c_str(), item == category)) category = item;
            ImGui::EndCombo();
        }
        if (!category.empty() && ImGui::Button("Reset category"))
        {
            pending.emplace_back([name = category] { settings::Client().Reset(name); });
            ImGui::SameLine();
        }
        if (ImGui::Button("Reset all")) ImGui::OpenPopup("Reset settings?");
        if (ImGui::BeginPopupModal("Reset settings?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("Restore the default player and developer settings?");
            if (ImGui::Button("Reset"))
            {
                pending.emplace_back([] { settings::Client().Reset(); });
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::BeginChild("Setting rows");
        for (const auto& entry : entries)
        {
            if ((scope >= 0 && int(entry.scope) != scope) ||
                (!category.empty() && entry.category != category) ||
                (!query.empty() && Lower(entry.label + entry.key + entry.description).find(query) == std::string::npos))
                continue;
            ImGui::PushID(entry.key.c_str());
            ImGui::SeparatorText(entry.label.c_str());
            ImGui::TextWrapped("%s", entry.description.c_str());
            if (entry.timing == settings::Timing::Restart)
                ImGui::TextUnformatted("Applies at restart");
            if (entry.storage == settings::Storage::GameData)
            {
                ImGui::Text("%s (game data)", settings::ToText(entry.value).c_str());
                ImGui::PopID();
                continue;
            }

            ImGui::SetNextItemWidth(220);
            if (const auto* current = std::get_if<bool>(&entry.value))
            {
                bool value = *current;
                if (ImGui::Checkbox("Enabled", &value)) Change(entry.key, value);
            }
            else if (const auto* current = std::get_if<double>(&entry.value))
            {
                float value = static_cast<float>(*current);
                if (ImGui::SliderFloat("Value", &value, float(entry.minimum), float(entry.maximum), "%.3f"))
                    Change(entry.key, static_cast<double>(value));
            }
            else if (const auto* current = std::get_if<int64_t>(&entry.value))
            {
                int64_t value = *current;
                if (ImGui::InputScalar("Value", ImGuiDataType_S64, &value, nullptr, nullptr, nullptr,
                                       ImGuiInputTextFlags_EnterReturnsTrue))
                    Change(entry.key, value);
            }
            else if (const auto* current = std::get_if<settings::Choice>(&entry.value))
            {
                if (ImGui::BeginCombo("Value", entry.choices[current->index].c_str()))
                {
                    for (int i = 0; i < int(entry.choices.size()); ++i)
                        if (ImGui::Selectable(entry.choices[i].c_str(), i == current->index))
                            Change(entry.key, settings::Choice{i});
                    ImGui::EndCombo();
                }
            }
            else if (entry.storage == settings::Storage::KeyMap)
                ImGui::Text("%s (edit in Controls)", settings::ToText(entry.value).c_str());
            else
            {
                char value[256]{};
                strncpy_s(value, settings::ToText(entry.value).c_str(), _TRUNCATE);
                if (ImGui::InputText("Value", value, sizeof(value), ImGuiInputTextFlags_EnterReturnsTrue))
                    pending.emplace_back([key = entry.key, text = std::string(value)] {
                        settings::Client().SetText(key, text);
                    });
            }
            if (entry.storage == settings::Storage::Profile || entry.storage == settings::Storage::Session)
            {
                ImGui::SameLine();
                if (ImGui::Button("Reset"))
                    pending.emplace_back([key = entry.key] { settings::Client().Reset({}, key); });
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
    }

    void Tick()
    {
        if (pending.empty())
            return;
        for (const auto& action : pending) action();
        pending.clear();
        settings::SaveClientSettings();
    }
};
}
