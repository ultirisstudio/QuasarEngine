#include "panels/GamepadPanel.h"

#include "panels/GamepadDrawing.h"
#include "ui/EditorText.h"
#include "ui/EditorUI.h"

#include <quasar/input/GamepadCodes.h>
#include <quasar/input/GamepadState.h>
#include <quasar/input/Gamepads.h>

#include <glm/vec2.hpp>
#include <imgui.h>
#include <spdlog/fmt/fmt.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace Quasar::Editor
{
    namespace
    {
        constexpr float DetailsWidth = 290.0f;

        constexpr std::array<const char*, GamepadButtonCount> ButtonKeys{"gamepad.button.a",
                                                                         "gamepad.button.b",
                                                                         "gamepad.button.x",
                                                                         "gamepad.button.y",
                                                                         "gamepad.button.back",
                                                                         "gamepad.button.guide",
                                                                         "gamepad.button.start",
                                                                         "gamepad.button.left_stick",
                                                                         "gamepad.button.right_stick",
                                                                         "gamepad.button.left_bumper",
                                                                         "gamepad.button.right_bumper",
                                                                         "gamepad.button.dpad_up",
                                                                         "gamepad.button.dpad_down",
                                                                         "gamepad.button.dpad_left",
                                                                         "gamepad.button.dpad_right",
                                                                         "gamepad.button.misc1",
                                                                         "gamepad.button.right_paddle1",
                                                                         "gamepad.button.left_paddle1",
                                                                         "gamepad.button.right_paddle2",
                                                                         "gamepad.button.left_paddle2",
                                                                         "gamepad.button.touchpad",
                                                                         "gamepad.button.misc2",
                                                                         "gamepad.button.misc3",
                                                                         "gamepad.button.misc4",
                                                                         "gamepad.button.misc5",
                                                                         "gamepad.button.misc6"};

        constexpr std::array<const char*, GamepadTouchSensorCount> TouchSensorKeys{"gamepad.sensor.left_stick", "gamepad.sensor.right_stick",
                                                                                   "gamepad.sensor.left_grip", "gamepad.sensor.right_grip"};

        const char* GetTypeName(GamepadType type)
        {
            switch (type)
            {
                case GamepadType::Standard:
                    return Tr("gamepad.types.standard");
                case GamepadType::Xbox360:
                    return "Xbox 360";
                case GamepadType::XboxOne:
                    return "Xbox One";
                case GamepadType::PlayStation3:
                    return "PlayStation 3";
                case GamepadType::PlayStation4:
                    return "PlayStation 4";
                case GamepadType::PlayStation5:
                    return "PlayStation 5";
                case GamepadType::SwitchPro:
                    return "Switch Pro";
                case GamepadType::JoyConLeft:
                    return Tr("gamepad.types.joycon_left");
                case GamepadType::JoyConRight:
                    return Tr("gamepad.types.joycon_right");
                case GamepadType::JoyConPair:
                    return Tr("gamepad.types.joycon_pair");
                case GamepadType::GameCube:
                    return "GameCube";
                case GamepadType::SteamController:
                    return "Steam Controller";
                case GamepadType::Unknown:
                    break;
            }
            return Tr("gamepad.types.unknown");
        }

        std::string GetGamepadLabel(const Gamepads& gamepads, GamepadId gamepad)
        {
            return Tr("gamepad.label", {{"number", std::to_string(static_cast<unsigned>(gamepad))}, {"name", gamepads.GetName(gamepad)}});
        }

        void DisabledText(const char* text)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextUnformatted(text);
            ImGui::PopStyleColor();
        }

        void WrappedList(const std::vector<const char*>& names)
        {
            if (names.empty())
            {
                DisabledText(Tr("gamepad.none"));
                return;
            }
            UI::DrawText(UI::JoinList(names));
        }

        void DrawSticks(const GamepadState& state)
        {
            ImGui::SeparatorText(Tr("gamepad.sticks"));
            if (!ImGui::BeginTable("Sticks", 3, ImGuiTableFlags_SizingStretchSame))
            {
                return;
            }
            ImGui::TableSetupColumn("");
            ImGui::TableSetupColumn("X");
            ImGui::TableSetupColumn("Y");
            ImGui::TableHeadersRow();
            for (const auto& [name, x, y] :
                 {std::tuple{"gamepad.left", GamepadAxis::LeftX, GamepadAxis::LeftY}, std::tuple{"gamepad.right", GamepadAxis::RightX, GamepadAxis::RightY}})
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(Tr(name));
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(fmt::format("{:+.2f}", state.GetAxis(x)).c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(fmt::format("{:+.2f}", state.GetAxis(y)).c_str());
            }
            ImGui::EndTable();
        }

        void DrawTriggers(const GamepadState& state)
        {
            ImGui::SeparatorText(Tr("gamepad.triggers"));
            if (!ImGui::BeginTable("Triggers", 2, ImGuiTableFlags_SizingStretchSame))
            {
                return;
            }
            for (const auto& [name, axis] : {std::pair{"gamepad.left", GamepadAxis::LeftTrigger}, std::pair{"gamepad.right", GamepadAxis::RightTrigger}})
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(Tr(name));
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(fmt::format("{:.2f}", state.GetAxis(axis)).c_str());
            }
            ImGui::EndTable();
        }

        void DrawButtons(const GamepadState& state)
        {
            ImGui::SeparatorText(Tr("gamepad.buttons"));
            std::vector<const char*> pressed;
            for (std::size_t button = 0; button < GamepadButtonCount; ++button)
            {
                if (state.Buttons.at(button))
                {
                    pressed.push_back(Tr(ButtonKeys.at(button)));
                }
            }
            WrappedList(pressed);
        }

        void DrawTouchSensors(const GamepadState& state)
        {
            ImGui::SeparatorText(Tr("gamepad.touch_sensors"));
            std::vector<const char*> touched;
            for (std::size_t sensor = 0; sensor < GamepadTouchSensorCount; ++sensor)
            {
                if (state.TouchSensors.at(sensor))
                {
                    touched.push_back(Tr(TouchSensorKeys.at(sensor)));
                }
            }
            WrappedList(touched);
        }

        void DrawTouchpads(const GamepadState& state, std::size_t touchpadCount)
        {
            ImGui::SeparatorText(Tr("gamepad.touchpads"));
            bool anyFinger = false;
            if (ImGui::BeginTable("Fingers", 5, ImGuiTableFlags_SizingStretchSame))
            {
                for (const char* header : {Tr("gamepad.pad"), Tr("gamepad.finger"), "X", "Y", Tr("gamepad.pressure")})
                {
                    ImGui::TableSetupColumn(header);
                }
                ImGui::TableHeadersRow();
                for (std::size_t touchpad = 0; touchpad < touchpadCount; ++touchpad)
                {
                    for (std::size_t finger = 0; finger < MaxGamepadTouchpadFingers; ++finger)
                    {
                        const GamepadFinger& touch = state.Touchpads.at(touchpad).Fingers.at(finger);
                        if (!touch.Down)
                        {
                            continue;
                        }
                        anyFinger = true;
                        ImGui::TableNextRow();
                        for (const std::string& cell : {fmt::format("{}", touchpad), fmt::format("{}", finger), fmt::format("{:.2f}", touch.Position.x),
                                                        fmt::format("{:.2f}", touch.Position.y), fmt::format("{:.2f}", touch.Pressure)})
                        {
                            ImGui::TableNextColumn();
                            ImGui::TextUnformatted(cell.c_str());
                        }
                    }
                }
                ImGui::EndTable();
            }
            if (!anyFinger)
            {
                DisabledText(Tr("gamepad.no_finger"));
            }
        }

        GamepadState ReadState(const Gamepads& gamepads, GamepadId gamepad)
        {
            GamepadState state;
            for (std::size_t button = 0; button < GamepadButtonCount; ++button)
            {
                state.Buttons.at(button) = gamepads.IsButtonPressed(gamepad, static_cast<GamepadButton>(button));
            }
            for (std::size_t axis = 0; axis < GamepadAxisCount; ++axis)
            {
                state.Axes.at(axis) = gamepads.GetAxis(gamepad, static_cast<GamepadAxis>(axis));
            }
            for (std::size_t touchpad = 0; touchpad < MaxGamepadTouchpads; ++touchpad)
            {
                for (std::size_t finger = 0; finger < MaxGamepadTouchpadFingers; ++finger)
                {
                    state.Touchpads.at(touchpad).Fingers.at(finger) = gamepads.GetTouchpadFinger(gamepad, touchpad, finger);
                }
            }
            for (std::size_t sensor = 0; sensor < GamepadTouchSensorCount; ++sensor)
            {
                state.TouchSensors.at(sensor) = gamepads.IsTouched(gamepad, static_cast<GamepadTouchSensor>(sensor));
            }
            return state;
        }
    }

    GamepadPanel::GamepadPanel(EditorContext& context, Gamepads& gamepads)
        : EditorPanel("panel.gamepad", context, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse), m_Gamepads(&gamepads)
    {
        SetInitialSize({DetailsWidth + (GamepadDrawingWidth * 0.75f), GamepadDrawingHeight * 0.95f});
    }

    void GamepadPanel::OnImGuiRender()
    {
        const std::optional<GamepadId> gamepad = SelectGamepad();
        const GamepadState state = gamepad ? ReadState(*m_Gamepads, *gamepad) : GamepadState{};

        constexpr ImGuiTableFlags layoutFlags = ImGuiTableFlags_Resizable | ImGuiTableFlags_Reorderable | ImGuiTableFlags_BordersInnerV;
        if (!ImGui::BeginTable("Layout", 2, layoutFlags))
        {
            return;
        }
        ImGui::TableSetupColumn(Tr("gamepad.details"), ImGuiTableColumnFlags_WidthFixed, DetailsWidth);
        ImGui::TableSetupColumn(Tr("gamepad.drawing"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        ImGui::TableNextRow();

        ImGui::TableSetColumnIndex(0);
        ImGui::BeginChild("Details");
        if (gamepad)
        {
            DrawDetails(*gamepad, state);
        }
        else
        {
            DisabledText(Tr("gamepad.no_gamepad"));
        }
        ImGui::EndChild();

        ImGui::TableSetColumnIndex(1);
        DrawGamepad(state);

        ImGui::EndTable();
    }

    std::optional<GamepadId> GamepadPanel::SelectGamepad()
    {
        const Gamepads& gamepads = *m_Gamepads;
        if (!gamepads.IsConnected(m_Selected))
        {
            std::optional<GamepadId> first;
            for (std::size_t index = 0; index < MaxGamepads && !first; ++index)
            {
                if (gamepads.IsConnected(static_cast<GamepadId>(index)))
                {
                    first = static_cast<GamepadId>(index);
                }
            }
            if (!first)
            {
                return std::nullopt;
            }
            m_Selected = *first;
            m_RumbleFailed = false;
        }

        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::BeginCombo("##Gamepad", GetGamepadLabel(gamepads, m_Selected).c_str()))
        {
            for (std::size_t index = 0; index < MaxGamepads; ++index)
            {
                const auto gamepad = static_cast<GamepadId>(index);
                if (gamepads.IsConnected(gamepad) && ImGui::Selectable(GetGamepadLabel(gamepads, gamepad).c_str(), gamepad == m_Selected))
                {
                    m_Selected = gamepad;
                    m_RumbleFailed = false;
                }
            }
            ImGui::EndCombo();
        }
        return m_Selected;
    }

    void GamepadPanel::DrawDetails(GamepadId gamepad, const GamepadState& state)
    {
        Gamepads& gamepads = *m_Gamepads;
        ImGui::TextUnformatted(Tr("gamepad.type", {{"type", GetTypeName(gamepads.GetType(gamepad))}}).c_str());

        DrawSticks(state);
        DrawTriggers(state);
        DrawButtons(state);
        if (gamepads.GetType(gamepad) == GamepadType::SteamController)
        {
            DrawTouchSensors(state);
        }
        if (gamepads.GetTouchpadCount(gamepad) > 0)
        {
            DrawTouchpads(state, gamepads.GetTouchpadCount(gamepad));
        }

        ImGui::SeparatorText(Tr("gamepad.rumble"));
        if (ImGui::Button(TrLabel("gamepad.light").c_str()))
        {
            m_RumbleFailed = !gamepads.Rumble(gamepad, {.LowFrequency = 0.25f, .HighFrequency = 0.25f, .Duration = std::chrono::milliseconds(300)});
        }
        ImGui::SameLine();
        if (ImGui::Button(TrLabel("gamepad.strong").c_str()))
        {
            m_RumbleFailed = !gamepads.Rumble(gamepad, {.LowFrequency = 1.0f, .HighFrequency = 1.0f, .Duration = std::chrono::milliseconds(1000)});
        }
        ImGui::SameLine();
        if (ImGui::Button(TrLabel("gamepad.stop").c_str()))
        {
            m_RumbleFailed = !gamepads.Rumble(gamepad, {});
        }
        if (m_RumbleFailed)
        {
            DisabledText(Tr("gamepad.cannot_rumble"));
        }
    }
}
