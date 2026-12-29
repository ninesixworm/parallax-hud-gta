#include "games/sa/ControlsTab.h"

// For the VK_ codes. The min and max macros of <windows.h> would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <format>
#include <optional>
#include <string>
#include <vector>

#include "core/Input.h"
#include "games/sa/Controller.h"
#include "games/sa/ControllerLayout.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "games/sa/Fonts.h"
#include "games/sa/GameSettings.h"
#include "games/sa/KeyBindings.h"
#include "games/sa/KeyboardPicture.h"
#include "games/sa/Localization.h"

namespace parallax::sa::controls_tab
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using game_settings::Option;
        using key_bindings::Block;
        using key_bindings::Group;
        using key_bindings::Input;
        using key_bindings::Inputs;
        using key_bindings::Line;
        using key_bindings::Situation;
        using keyboard_picture::CapStyle;
        using keyboard_picture::Emphasis;
        using localization::Text;
        using localization::Tr;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::Vec2;
        using widgets::kInk;
        using widgets::kMargin;
        using widgets::Prompt;

        constexpr Color kWhite = render::colors::kWhite;

        // --- Colors, after San Andreas' artwork: greens, the gold of the jewelry, the pink of the clothes ------

        constexpr Color kGreen = Color::FromHex(0x3E9147);
        constexpr Color kGold = Color::FromHex(0xF2C744);
        constexpr Color kPink = Color::FromHex(0xD24560);
        constexpr Color kBlue = Color::FromHex(0x66AEDD);

        struct GroupColors
        {
            Color face;
            Color letter;
        };

        GroupColors ColorsOf(Group group)
        {
            switch (group)
            {
            case Group::Movement:
                return {kGreen, kWhite};
            case Group::Actions:
                return {kGold, kInk};
            case Group::Combat:
                return {kPink, kWhite};
            case Group::Radio:
                return {kBlue, kInk};
            }
            return {kGreen, kWhite};
        }

        constexpr CapStyle kCap{kWhite, Color::FromHex(0x18141A), Color::FromHex(0x1C181E).WithAlpha(230)};
        constexpr CapStyle kSelectedCap{Color::FromHex(0x18141A), kWhite, Color::FromHex(0x18141A)};
        constexpr CapStyle kEmptyCap{Color::FromHex(0xE3E8E0), Color::FromHex(0x5A6358), Color::FromHex(0x8A9487)};

        // --- Layout, in virtual units (1920x1080 reference) ------------------------------------------------

        constexpr float kListWidth = 464.0f;
        constexpr float kListTop = 276.0f;
        constexpr float kSectionHeight = 48.0f;
        constexpr float kSectionGap = 14.0f;
        constexpr float kRowHeight = 46.0f;
        constexpr float kRowPitch = 48.0f;
        constexpr float kRowPadding = 16.0f;

        // The right side is laid out at this size and scaled down where the screen is narrower.
        constexpr float kPictureLeft = kMargin + kListWidth + 80.0f;
        constexpr float kPictureWidth = 1184.0f;
        constexpr float kTitleTop = 248.0f;
        constexpr float kKeyboardTop = 307.0f;
        constexpr float kMouseHeight = 262.0f;
        constexpr float kMouseGap = 36.0f;
        constexpr float kBlocksTop = 610.0f;
        constexpr float kBlockTitleHeight = 36.0f;
        constexpr float kBlockGap = 14.0f;
        constexpr float kLinePitch = 35.0f;
        constexpr float kColumnGap = 26.0f;
        constexpr int kColumnCount = 3;
        constexpr float kCapHeight = 28.0f;
        constexpr float kCapGap = 6.0f;

        // --- State ------------------------------------------------------------------------------------------

        enum class Focus
        {
            List,
            Keys,      // choosing a key to change
            Listening, // waiting for the new key
            Settling,  // waiting until the new key is let go, so it doesn't act in the menu too
        };

        constexpr auto kSettleTime = std::chrono::seconds(1); // at most
        constexpr auto kNoteTime = std::chrono::seconds(8);

        struct State
        {
            Focus focus = Focus::List;
            int row = 0; // in the list: the options first, then the situations
            int padRow = 0; // 0: scheme, 1: On Foot, 2: In Vehicle
            int situation = 0;
            int column = 0;
            int line = 0; // within the column
            int slot = 0; // within the line: its inputs, then the place for another one
            Clock::time_point listeningSince;
            Clock::time_point settlingSince;
            std::string note;
            Clock::time_point noteSince;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        void ShowNote(std::string text)
        {
            Current().note = std::move(text);
            Current().noteSince = Clock::now();
        }

        std::span<const Option> Options()
        {
            return game_settings::Tabs().front().sections.front().options;
        }

        const Situation& CurrentSituation()
        {
            return key_bindings::Situations()[Current().situation];
        }

        int RowCount()
        {
            return static_cast<int>(Options().size() + key_bindings::Situations().size());
        }

        // The option in the selected row, or nullptr on a situation.
        const Option* SelectedOption()
        {
            const std::span<const Option> options = Options();
            return Current().row < static_cast<int>(options.size()) ? &options[Current().row] : nullptr;
        }

        // --- The lines of a situation ---------------------------------------------------------------------

        struct PlacedLine
        {
            const Line* line;
            Group group;
            int column;
            float top; // from the top of the blocks
        };

        struct PlacedBlock
        {
            const Block* block;
            float top;
        };

        struct Placement
        {
            std::vector<PlacedBlock> blocks;
            std::vector<PlacedLine> lines;
        };

        Placement Place(const Situation& situation)
        {
            Placement placement;
            std::array<float, kColumnCount> bottoms{};
            for (const Block& block : situation.blocks)
            {
                float& y = bottoms[block.column];
                if (y > 0.0f)
                {
                    y += kBlockGap;
                }
                placement.blocks.push_back({&block, y});
                y += kBlockTitleHeight;
                for (const Line& line : block.lines)
                {
                    placement.lines.push_back({&line, block.group, block.column, y});
                    y += kLinePitch;
                }
            }
            return placement;
        }

        std::vector<PlacedLine> Column(const Placement& placement, int column)
        {
            std::vector<PlacedLine> lines;
            std::ranges::copy_if(placement.lines, std::back_inserter(lines),
                                 [column](const PlacedLine& line) { return line.column == column; });
            return lines;
        }

        const Line* SelectedLine()
        {
            const State& state = Current();
            const std::vector<PlacedLine> lines = Column(Place(CurrentSituation()), state.column);
            return state.line < static_cast<int>(lines.size()) ? lines[state.line].line : nullptr;
        }

        // How many places of a line can be selected: its inputs, and one more while there is room.
        int SlotCount(const Inputs& inputs)
        {
            return std::min(inputs.count + 1, key_bindings::kPlaceCount);
        }

        // --- Input ------------------------------------------------------------------------------------------

        void EnterKeys()
        {
            State& state = Current();
            state.focus = Focus::Keys;
            state.column = 0;
            state.line = 0;
            state.slot = 0;
            state.note.clear();
        }

        void Settle()
        {
            Current().focus = Focus::Settling;
            Current().settlingSince = Clock::now();
        }

        // To the next column in a direction that has lines; the selection stays at about the same height.
        bool MoveToColumn(int direction)
        {
            State& state = Current();
            const Placement placement = Place(CurrentSituation());
            const std::vector<PlacedLine> from = Column(placement, state.column);
            for (int column = state.column + direction; column >= 0 && column < kColumnCount; column += direction)
            {
                const std::vector<PlacedLine> lines = Column(placement, column);
                if (lines.empty())
                {
                    continue;
                }
                const float top = from[state.line].top;
                const auto nearest = std::ranges::min_element(
                    lines, {}, [top](const PlacedLine& line) { return std::abs(line.top - top); });
                state.column = column;
                state.line = static_cast<int>(nearest - lines.begin());
                const int count = key_bindings::InputsOf(nearest->line->action).count;
                state.slot = direction > 0 ? 0 : std::max(0, count - 1);
                return true;
            }
            return false;
        }

        void HandleKeys()
        {
            State& state = Current();
            const std::vector<PlacedLine> lines = Column(Place(CurrentSituation()), state.column);
            const int count = static_cast<int>(lines.size());
            const Inputs inputs = key_bindings::InputsOf(lines[state.line].line->action);
            state.slot = std::min(state.slot, SlotCount(inputs) - 1);

            if (controller::MenuPressed(VK_BACK) || controller::MenuPressed(VK_ESCAPE))
            {
                state.focus = Focus::List;
                state.note.clear();
                return;
            }
            if (controller::MenuRepeat(VK_UP) || controller::MenuRepeat(VK_DOWN))
            {
                state.line = (state.line + (controller::MenuRepeat(VK_DOWN) ? 1 : -1) + count) % count;
                state.slot = 0;
                return;
            }
            if (controller::MenuRepeat(VK_RIGHT))
            {
                if (state.slot + 1 < SlotCount(inputs))
                {
                    ++state.slot;
                }
                else
                {
                    MoveToColumn(1);
                }
                return;
            }
            if (controller::MenuRepeat(VK_LEFT))
            {
                if (state.slot > 0)
                {
                    --state.slot;
                }
                else if (!MoveToColumn(-1))
                {
                    state.focus = Focus::List;
                    state.note.clear();
                }
                return;
            }
            if (controller::MenuPressed(VK_DELETE) && state.slot < inputs.count)
            {
                key_bindings::Clear(lines[state.line].line->action, inputs.list[state.slot]);
                game_settings::MarkChanged();
                state.slot = std::max(0, state.slot - 1);
                state.note.clear();
                return;
            }
            if (controller::MenuPressed(VK_RETURN))
            {
                state.focus = Focus::Listening;
                state.listeningSince = Clock::now();
                state.note.clear();
                key_bindings::StartCapture();
            }
        }

        void Listen()
        {
            State& state = Current();
            const Line* line = SelectedLine();
            // Esc is also read directly, so it always works, even if the game believes some key is stuck.
            if (!line || controller::MenuPressed(VK_ESCAPE))
            {
                Settle();
                return;
            }
            Input taken;
            switch (key_bindings::UpdateCapture(taken))
            {
            case key_bindings::Capture::Waiting:
                return;
            case key_bindings::Capture::Cancelled:
                break;
            case key_bindings::Capture::Refused:
            {
                static constexpr Text kRefused{"The game keeps this key for itself.", "Le jeu se réserve cette touche.",
                                               "Diese Taste behält das Spiel für sich.",
                                               "Il gioco riserva questo tasto per sé.",
                                               "El juego se reserva esta tecla.", "Гра лишає цю клавішу за собою.",
                                               "Игра оставляет эту клавишу за собой."};
                ShowNote(std::string(Tr(kRefused)));
                break;
            }
            case key_bindings::Capture::Taken:
            {
                const Inputs inputs = key_bindings::InputsOf(line->action);
                const std::optional<Input> replaced =
                    state.slot < inputs.count ? std::optional(inputs.list[state.slot]) : std::nullopt;
                const std::string losers = key_bindings::Assign(line->action, replaced, taken);
                game_settings::MarkChanged();
                if (!losers.empty())
                {
                    static constexpr Text kTakenFrom{"Taken from: ", "Pris à : ", "Weggenommen von: ", "Tolto a: ",
                                                     "Quitado de: ", "Забрано в дії: ", "Снято с действия: "};
                    ShowNote(std::string(Tr(kTakenFrom)) + losers);
                }
                const Inputs now = key_bindings::InputsOf(line->action);
                state.slot = static_cast<int>(std::ranges::find(now, taken) - now.begin());
                break;
            }
            }
            Settle();
        }

        bool HandleList()
        {
            State& state = Current();
            const bool up = controller::MenuRepeat(VK_UP);
            const bool down = controller::MenuRepeat(VK_DOWN);
            if (up || down)
            {
                state.row = (state.row + (down ? 1 : -1) + RowCount()) % RowCount();
                const int situation = state.row - static_cast<int>(Options().size());
                if (situation >= 0)
                {
                    state.situation = situation;
                }
                return true;
            }
            const bool enter = controller::MenuPressed(VK_RETURN);
            const bool right = controller::MenuRepeat(VK_RIGHT);
            const bool left = controller::MenuRepeat(VK_LEFT);
            if (const Option* option = SelectedOption())
            {
                if (enter || right || left)
                {
                    game_settings::Change(*option, option->get() + (left ? -1 : 1));
                    return true;
                }
            }
            else if ((enter || right) && !controller::UsingPad())
            {
                EnterKeys();
                return true;
            }
            return false;
        }

        // --- Drawing ------------------------------------------------------------------------------------------

        void DrawSectionTitle(Painter& painter, float top, const Text& title, float opacity)
        {
            painter.DrawString({kMargin, top + 6.0f}, Tr(title), {fonts::Heading(), 36.0f, kWhite.Faded(opacity), 0.03f});
        }

        // A ring, filled for the situation the picture shows.
        void DrawDot(Painter& painter, float centerX, float centerY, bool filled, Color color, float opacity)
        {
            constexpr float kRadius = 11.0f;
            const Rect box{centerX - kRadius, centerY - kRadius, centerX + kRadius, centerY + kRadius};
            painter.StrokeRoundedRect(box, kRadius, 2.0f, color.Faded(opacity));
            if (filled)
            {
                painter.FillRoundedRect(box.Inset(4.5f), kRadius - 4.5f, color.Faded(opacity));
            }
        }

        void DrawList(Painter& painter, float opacity)
        {
            const State& state = Current();
            static constexpr Text kSchemeTitle{"CONTROL SCHEME", "MODE DE CONTRÔLE", "STEUERUNG", "SCHEMA DI CONTROLLO",
                                               "ESQUEMA DE CONTROL", "СХЕМА КЕРУВАННЯ", "СХЕМА УПРАВЛЕНИЯ"};
            static constexpr Text kSituationsTitle{"KEYS", "TOUCHES", "TASTEN", "TASTI", "TECLAS", "КЛАВІШІ",
                                                   "КЛАВИШИ"};

            const std::span<const Option> options = Options();
            const std::span<const Situation> situations = key_bindings::Situations();
            const float right = kMargin + kListWidth;
            float y = kListTop;
            int index = 0;

            const auto drawRow = [&](std::string_view label, const auto& drawValue)
            {
                const Rect row{kMargin, y, right, y + kRowHeight};
                const bool selected = index == state.row;
                if (selected)
                {
                    // Without the focus the bar is only a frame: the selection is among the keys.
                    if (state.focus == Focus::List)
                    {
                        widgets::DrawHighlight(painter, row, 0.55f, opacity);
                    }
                    else
                    {
                        painter.FillRect(row, kWhite.WithAlpha(40).Faded(opacity));
                        painter.StrokeRect(row, 1.5f, kWhite.WithAlpha(120).Faded(opacity));
                    }
                }
                else
                {
                    widgets::DrawLine(painter, row.left, row.right, row.bottom + 1.0f, opacity);
                }
                const bool inked = selected && state.focus == Focus::List;
                painter.DrawStringInRect({row.left + kRowPadding, row.top, row.right, row.bottom}, label,
                                         {fonts::TextMedium(), 26.0f, (inked ? kInk : kWhite).Faded(opacity), 0.0f},
                                         TextAlign::Left);
                drawValue(row, inked ? kInk : kWhite);
                y += kRowPitch;
                ++index;
            };

            DrawSectionTitle(painter, y, kSchemeTitle, opacity);
            y += kSectionHeight;
            for (const Option& option : options)
            {
                const int value = option.get();
                const bool scheme = &option == &options.front();
                // The scheme's row shows its name and number, as in GTA 6: "Default   1 / 3 < >".
                drawRow(scheme ? game_settings::ChoiceName(option, value) : std::string(Tr(option.label)),
                        [&](const Rect& row, Color ink)
                        {
                            const render::TextStyle style{fonts::TextMedium(), 26.0f, ink.Faded(opacity), 0.0f};
                            const float end = row.right - kRowPadding;
                            painter.DrawStringInRect({row.left, row.top, end, row.bottom}, ">", style, TextAlign::Right);
                            painter.DrawStringInRect({row.left, row.top, end - 26.0f, row.bottom}, "<", style,
                                                     TextAlign::Right);
                            painter.DrawStringInRect({row.left, row.top, end - 58.0f, row.bottom},
                                                     scheme ? std::format("{} / {}", value + 1,
                                                                          game_settings::ValueCount(option))
                                                            : game_settings::ValueName(option, value),
                                                     style, TextAlign::Right);
                        });
            }

            y += kSectionGap;
            DrawSectionTitle(painter, y, kSituationsTitle, opacity);
            y += kSectionHeight;
            for (const Situation& situation : situations)
            {
                const bool shown = &situation == &situations[state.situation];
                drawRow(Tr(situation.name),
                        [&](const Rect& row, Color ink)
                        {
                            const float centerY = (row.top + row.bottom) * 0.5f;
                            const float centerX = row.right - kRowPadding - 11.0f;
                            DrawDot(painter, centerX, centerY, shown, ink, opacity);
                            if (key_bindings::HasUnsetAction(situation))
                            {
                                const Rect badge = Rect::FromSize(centerX - 48.0f, centerY - 12.0f, 24.0f, 24.0f);
                                painter.FillRoundedRect(badge, 5.0f, kPink.Faded(opacity));
                                painter.DrawStringInRect(badge, "!", {fonts::HeadingBold(), 20.0f, kWhite.Faded(opacity), 0.0f});
                            }
                        });
            }

            painter.DrawString({kMargin, y + 14.0f}, std::format("{} / {}", state.row + 1, RowCount()),
                               {fonts::Text(), 24.0f, kWhite.WithAlpha(190).Faded(opacity), 0.0f});
        }

        // Where the right side starts and how much smaller than designed it is.
        struct Frame
        {
            float left;
            float scale;

            float X(float x) const
            {
                return left + x * scale;
            }
            // Vertical positions are designed for the whole screen and scaled from the top of the right side.
            float Y(float y) const
            {
                return kTitleTop + (y - kTitleTop) * scale;
            }
        };

        Frame FrameFor(const render::Canvas& canvas)
        {
            const float available = canvas.Width() - kMargin - kPictureLeft;
            const float scale = std::min(1.0f, available / kPictureWidth);
            return {kPictureLeft + (available - kPictureWidth * scale) * 0.5f, scale};
        }

        // 0 to 1 and back, about once a second: for whatever is waiting for a key.
        float Pulse()
        {
            const float seconds = std::chrono::duration<float>(Clock::now() - Current().listeningSince).count();
            return 0.5f + 0.5f * std::cos(seconds * 6.0f);
        }

        void DrawPicture(Painter& painter, const Frame& frame, const Placement& placement, float opacity)
        {
            struct Used
            {
                Input input;
                Group group;
                bool selected;
            };
            const State& state = Current();
            const Line* selected = state.focus == Focus::List ? nullptr : SelectedLine();
            std::vector<Used> used;
            for (const PlacedLine& line : placement.lines)
            {
                for (const Input& input : key_bindings::InputsOf(line.line->action))
                {
                    // A key can be on two lines; the selected one decides its color.
                    const auto same = std::ranges::find(used, input, &Used::input);
                    if (same == used.end())
                    {
                        used.push_back({input, line.group, line.line == selected});
                    }
                    else if (line.line == selected)
                    {
                        *same = {input, line.group, true};
                    }
                }
            }
            const auto marks = [&](const Input& input) -> std::optional<keyboard_picture::Mark>
            {
                const auto found = std::ranges::find(used, input, &Used::input);
                if (found == used.end())
                {
                    return std::nullopt;
                }
                const GroupColors colors = ColorsOf(found->group);
                const Emphasis emphasis = !selected         ? Emphasis::Normal
                                          : found->selected ? Emphasis::Strong
                                                            : Emphasis::Faint;
                return keyboard_picture::Mark{colors.face, colors.letter, emphasis};
            };

            const float mouseHeight = kMouseHeight * frame.scale;
            const float mouseWidth = mouseHeight * keyboard_picture::kMouseProportion;
            const float keyboardWidth = kPictureWidth * frame.scale - mouseWidth - kMouseGap * frame.scale;
            const float keyboardHeight = keyboard_picture::KeyboardHeight(keyboardWidth);
            const float top = frame.Y(kKeyboardTop);

            // The situation's name, tied to the keyboard by a line.
            const float center = frame.left + keyboardWidth * 0.5f;
            painter.DrawString({center, frame.Y(kTitleTop)}, localization::Upper(Tr(CurrentSituation().name)),
                               {fonts::Heading(), 38.0f * frame.scale, kWhite.Faded(opacity), 0.03f}, TextAlign::Center);
            painter.FillVerticalGradient({center - 1.0f, frame.Y(kTitleTop + 36.0f), center + 1.0f, top - 4.0f},
                                         kWhite.WithAlpha(190).Faded(opacity), kWhite.WithAlpha(90).Faded(opacity));

            keyboard_picture::DrawKeyboard(painter, {frame.left, top}, keyboardWidth, marks, opacity);
            keyboard_picture::DrawMouse(
                painter, {frame.left + kPictureWidth * frame.scale - mouseWidth, top + (keyboardHeight - mouseHeight) * 0.5f},
                mouseHeight, marks, opacity);
        }

        void DrawLine(Painter& painter, const Frame& frame, const PlacedLine& placed, bool selected, float opacity)
        {
            const State& state = Current();
            const float s = frame.scale;
            const float width = (kPictureWidth - kColumnGap * (kColumnCount - 1)) / kColumnCount;
            const float left = frame.X(placed.column * (width + kColumnGap));
            const float top = frame.Y(kBlocksTop + placed.top);
            const Rect row = Rect::FromSize(left, top, width * s, (kLinePitch - 2.0f) * s);
            if (selected)
            {
                painter.FillRect(row, kWhite.Faded(opacity));
            }
            else
            {
                widgets::DrawLine(painter, row.left, row.right, row.bottom + 1.0f, opacity * 0.7f);
            }

            // The caps, from the right edge inwards.
            const Inputs inputs = key_bindings::InputsOf(placed.line->action);
            const float capHeight = kCapHeight * s;
            const float capTop = row.top + (row.Height() - capHeight) * 0.5f;
            const bool listening = selected && state.focus == Focus::Listening;
            const int slots = selected ? SlotCount(inputs) : inputs.count;
            float right = row.right - 4.0f * s;
            for (int slot = slots - 1; slot >= 0; --slot)
            {
                const bool empty = slot >= inputs.count;
                const bool chosen = selected && slot == state.slot;
                const CapStyle& style = chosen ? kSelectedCap : empty ? kEmptyCap : kCap;
                if (chosen && listening)
                {
                    right -= keyboard_picture::TextCapWidth(painter, "...", capHeight);
                    keyboard_picture::DrawTextCap(painter, {right, capTop}, "...", capHeight, style,
                                                  opacity * (0.35f + 0.65f * Pulse()));
                }
                else if (empty)
                {
                    right -= keyboard_picture::TextCapWidth(painter, "+", capHeight);
                    keyboard_picture::DrawTextCap(painter, {right, capTop}, "+", capHeight, style, opacity);
                }
                else
                {
                    right -= keyboard_picture::CapWidth(painter, inputs.list[slot], capHeight);
                    keyboard_picture::DrawCap(painter, {right, capTop}, inputs.list[slot], capHeight, style, opacity);
                }
                right -= kCapGap * s;
            }
            if (slots == 0)
            {
                static constexpr Text kNotSet{"NOT SET", "NON DÉFINI", "NICHT BELEGT", "NON IMPOSTATO", "SIN ASIGNAR",
                                              "НЕ ЗАДАНО", "НЕ ЗАДАНО"};
                const render::TextStyle style{fonts::Heading(), 24.0f * s, kGold.Faded(opacity), 0.04f};
                painter.DrawStringInRect({row.left, row.top, right, row.bottom}, Tr(kNotSet), style, TextAlign::Right);
                right -= painter.MeasureString(Tr(kNotSet), style) + kCapGap * s;
            }

            // Long names shrink rather than run into the caps.
            const std::string_view label = Tr(placed.line->label);
            render::TextStyle style{fonts::Text(), 23.0f * s, (selected ? kInk : kWhite).Faded(opacity), 0.0f};
            const float labelLeft = row.left + 10.0f * s;
            const float room = right - labelLeft - 6.0f * s;
            const float needed = painter.MeasureString(label, style);
            if (needed > room)
            {
                style.size *= std::max(0.7f, room / needed);
            }
            painter.DrawStringInRect({labelLeft, row.top, right, row.bottom}, label, style, TextAlign::Left);
        }

        void DrawBlocks(Painter& painter, const Frame& frame, const Placement& placement, float opacity)
        {
            const float width = (kPictureWidth - kColumnGap * (kColumnCount - 1)) / kColumnCount;
            for (const PlacedBlock& placed : placement.blocks)
            {
                const float left = frame.X(placed.block->column * (width + kColumnGap));
                const float top = frame.Y(kBlocksTop + placed.top);
                // The square is the legend: the block's keys have this color at the bottom.
                const float size = 20.0f * frame.scale;
                const float ring = 2.5f * frame.scale;
                const Rect square = Rect::FromSize(left + 2.0f, top, size, size);
                painter.FillRoundedRect(square.Inset(-ring), 4.0f * frame.scale + ring, kWhite.Faded(opacity));
                painter.FillRoundedRect(square, 4.0f * frame.scale,
                                        ColorsOf(placed.block->group).face.Faded(opacity));
                painter.DrawString({left + size + 14.0f * frame.scale, top}, Tr(placed.block->title),
                                   {fonts::Heading(), 28.0f * frame.scale, kWhite.Faded(opacity), 0.04f});
            }
            const Line* selected = Current().focus == Focus::List ? nullptr : SelectedLine();
            for (const PlacedLine& line : placement.lines)
            {
                DrawLine(painter, frame, line, line.line == selected, opacity);
            }
        }

        // A separate, read-only gamepad view. The keyboard/mouse screen is unchanged.
        // Use the same typography, rows, group colors, dots and highlight as that view.
        Color PadCategoryColor(controller_layout::Category category)
        {
            using C = controller_layout::Category;
            switch (category)
            {
            case C::Movement: return kGreen;
            case C::Actions: return kGold;
            case C::Combat: return kPink;
            case C::Radio: return kBlue;
            }
            return kGold;
        }

        const char* PadFallback(controller::Button button)
        {
            using B = controller::Button;
            switch (button)
            {
            case B::A: return "A";
            case B::B: return "B";
            case B::X: return "X";
            case B::Y: return "Y";
            case B::LT: return "LT";
            case B::RT: return "RT";
            case B::LB: return "LB";
            case B::RB: return "RB";
            case B::LS: return "LS";
            case B::RS: return "RS";
            case B::Back: return "VIEW";
            case B::Start: return "MENU";
            case B::LeftStick: return "L STICK";
            case B::RightStickX: return "R STICK";
            case B::Up: return "UP";
            case B::Down: return "DOWN";
            case B::Left: return "LEFT";
            case B::Right: return "RIGHT";
            default: return "";
            }
        }

        void DrawPadSection(Painter& painter, const controller_layout::Section& section,
                            float left, float width, float& y, float opacity)
        {
            using B = controller::Button;
            if (!section.count) return;
            const Color white = kWhite.Faded(opacity);
            const Rect square = Rect::FromSize(left + 2.0f, y + 3.0f, 20.0f, 20.0f);
            painter.FillRoundedRect(square.Inset(-2.5f), 6.5f, white);
            painter.FillRoundedRect(square, 4.0f, PadCategoryColor(section.category).Faded(opacity));
            painter.DrawString({left + 36.0f, y}, section.title,
                               {fonts::Heading(), 28.0f, white, 0.04f});
            y += 34.0f;

            for (std::size_t i = 0; i < section.count; ++i)
            {
                const auto& binding = section.rows[i];
                constexpr float kPitch = 41.0f;
                const Rect row = Rect::FromSize(left, y, width, kPitch);
                const float cy = y + kPitch * 0.5f;
                float right = row.right - 4.0f;
                if (binding.second != B::None)
                {
                    right -= widgets::DrawKey(painter, right, cy, PadFallback(binding.second), opacity, binding.second) + 5.0f;
                    const render::TextStyle plus{fonts::TextMedium(), 23.0f, white, 0.0f};
                    const float plusWidth = painter.MeasureString("+", plus) + 4.0f;
                    painter.DrawStringInRect({right - plusWidth, y, right, row.bottom}, "+", plus, TextAlign::Center);
                    right -= plusWidth + 5.0f;
                }
                right -= widgets::DrawKey(painter, right, cy, PadFallback(binding.first), opacity, binding.first) + 12.0f;
                render::TextStyle style{fonts::Text(), 24.0f, white, 0.0f};
                const float labelLeft = left + 10.0f;
                const float room = std::max(1.0f, right - labelLeft);
                const float needed = painter.MeasureString(binding.label, style);
                if (needed > room) style.size *= room / needed;
                painter.DrawStringInRect({labelLeft, y, right, row.bottom}, binding.label, style, TextAlign::Left);
                widgets::DrawLine(painter, row.left, row.right, row.bottom, opacity * 0.7f);
                y += kPitch;
            }
            y += 14.0f;
        }

        void DrawPadControls(Painter& painter, float opacity)
        {
            const bool vehicle = Current().situation == 3;
            const int scheme = controller::Scheme();
            const bool supported = scheme == 1 || scheme == 2;
            const bool iv = scheme == 2;
            // Center the same 1920-unit design on ultrawide screens. Canvas always fits
            // at least this reference area, including 720p and 4:3 displays.
            const float offset = (painter.GetCanvas().Width() - 1920.0f) * 0.5f;
            const float left = offset + kMargin;
            constexpr float leftWidth = 560.0f;
            const float bodyLeft = offset + 728.0f;
            constexpr float gap = 34.0f;
            constexpr float columnWidth = (1920.0f - 728.0f - kMargin - gap) * 0.5f;
            const Color white = kWhite.Faded(opacity);

            const auto title = [&](float y, const char* label) {
                painter.DrawString({left, y}, label, {fonts::Heading(), 36.0f, white, 0.03f});
            };
            title(kListTop, "CONTROL SCHEME");
            const Rect schemeRow = Rect::FromSize(left, kListTop + kSectionHeight, leftWidth, kRowHeight);
            const bool schemeFocused = Current().padRow == 0;
            if (schemeFocused)
                widgets::DrawHighlight(painter, schemeRow, 0.55f, opacity);
            else
                widgets::DrawLine(painter, schemeRow.left, schemeRow.right, schemeRow.bottom + 1.0f, opacity);
            const Color schemeInk = (schemeFocused ? kInk : kWhite).Faded(opacity);
            painter.DrawStringInRect({schemeRow.left + kRowPadding, schemeRow.top, schemeRow.right, schemeRow.bottom},
                                     scheme == 1 ? "Classic" : iv ? "Modern" : "Unavailable",
                                     {fonts::TextMedium(), 26.0f, schemeInk, 0.0f}, TextAlign::Left);
            if (supported)
                painter.DrawStringInRect({schemeRow.left, schemeRow.top, schemeRow.right - kRowPadding, schemeRow.bottom},
                                         "<   >", {fonts::TextMedium(), 25.0f, schemeInk, 0.0f}, TextAlign::Right);

            title(390.0f, "CONTROLS");
            for (int i = 0; i < 2; ++i)
            {
                const bool selected = vehicle == (i == 1);
                const Rect row = Rect::FromSize(left, 436.0f + i * kRowPitch, leftWidth, kRowHeight);
                const bool focused = Current().padRow == i + 1;
                if (focused)
                    widgets::DrawHighlight(painter, row, 0.55f, opacity);
                else
                    widgets::DrawLine(painter, row.left, row.right, row.bottom + 1.0f, opacity);
                const Color color = focused ? kInk : kWhite;
                painter.DrawStringInRect({row.left + kRowPadding, row.top, row.right, row.bottom},
                                         i == 0 ? "On Foot" : "In Vehicle",
                                         {fonts::TextMedium(), 26.0f, color.Faded(opacity), 0.0f}, TextAlign::Left);
                DrawDot(painter, row.right - kRowPadding - 11.0f, (row.top + row.bottom) * 0.5f,
                        selected, color, opacity);
            }

            // One continuous transparent illustration; no more improvised rounded
            // rectangles or overlapping floating buttons. Asset proportions are preserved.
            const Rect art = Rect::FromSize(left, 553.0f, leftWidth, 360.0f);
            if (!widgets::DrawControllerPicture(painter, art, opacity))
                painter.DrawStringInRect(art, "Controller Image Unavailable",
                                         {fonts::Text(), 24.0f, white, 0.0f}, TextAlign::Center);

            // The layout above always describes the *confirmed live* scheme. A saved
            // change is shown separately until GInput confirms the reload.
            const auto change = controller::SchemeStatus();
            const char* status = nullptr;
            switch (change)
            {
            case controller::SchemeChange::Applying:
                status = controller::RequestedScheme() == 2 ? "Applying Modern..." : "Applying Classic...";
                break;
            case controller::SchemeChange::NeedsFocus:
                status = controller::RequestedScheme() == 2 ? "Modern saved. Alt+Tab to apply." : "Classic saved. Alt+Tab to apply.";
                break;
            case controller::SchemeChange::Failed:
                status = "Could not change GInput settings.";
                break;
            case controller::SchemeChange::Idle:
                break;
            }
            if (status)
                painter.DrawStringInRect(Rect::FromSize(left, 919.0f, leftWidth, 32.0f), status,
                                         {fonts::Text(), 23.0f, kGold.Faded(opacity), 0.0f}, TextAlign::Center);

            const float center = bodyLeft + columnWidth + gap * 0.5f;
            painter.DrawString({center, kTitleTop}, vehicle ? "IN VEHICLE" : "ON FOOT",
                               {fonts::Heading(), 38.0f, white, 0.03f}, TextAlign::Center);
            if (!supported)
            {
                painter.DrawString({center, 318.0f}, "Controller Layout Unavailable",
                                   {fonts::Text(), 26.0f, white, 0.0f}, TextAlign::Center);
                return;
            }

            const auto layout = controller_layout::Make(vehicle, iv, controller::Southpaw(), controller::SwapAim());
            float ly = 306.0f;
            float ry = ly;
            for (const auto& section : layout.left)
                DrawPadSection(painter, section, bodyLeft, columnWidth, ly, opacity);
            for (const auto& section : layout.right)
                DrawPadSection(painter, section, bodyLeft + columnWidth + gap, columnWidth, ry, opacity);
        }
    }

    void Reset()
    {
        Current() = {};
    }

    bool HandleInput()
    {
        State& state = Current();
        if (controller::UsingPad())
        {
            state.focus = Focus::List;
            const bool up = controller::MenuPressed(VK_UP);
            const bool down = controller::MenuPressed(VK_DOWN);
            if (up || down)
            {
                state.padRow = (state.padRow + (down ? 1 : 2)) % 3;
                if (state.padRow > 0)
                    state.situation = state.padRow == 2 ? 3 : 0;
                return true;
            }
            const bool left = controller::MenuPressed(VK_LEFT);
            const bool right = controller::MenuPressed(VK_RIGHT);
            const bool choose = controller::MenuPressed(VK_RETURN);
            if (left || right || choose)
            {
                if (state.padRow == 0)
                {
                    const int live = controller::Scheme();
                    const int selected = controller::RequestedScheme() ? controller::RequestedScheme() : live;
                    if (live == 1 || live == 2)
                    {
                        // Either horizontal direction or A cycles the two schemes.
                        // A single press writes one change; no held-button repeat.
                        controller::SetScheme(selected == 1 ? 2 : 1);
                    }
                }
                else
                {
                    if (left || right)
                        state.padRow = state.padRow == 1 ? 2 : 1;
                    state.situation = state.padRow == 2 ? 3 : 0;
                }
                return true;
            }
            return false;
        }
        switch (state.focus)
        {
        case Focus::List:
            return HandleList();
        case Focus::Keys:
            HandleKeys();
            return true;
        case Focus::Listening:
            Listen();
            return true;
        case Focus::Settling:
            if ((!key_bindings::AnythingDown() && !input::IsDown(VK_ESCAPE) && !controller::Down(controller::Button::A) && !controller::Down(controller::Button::B) && !controller::Down(controller::Button::X)) ||
                Clock::now() - state.settlingSince > kSettleTime)
            {
                state.focus = Focus::Keys;
            }
            return true;
        }
        return false;
    }

    void Draw(Painter& painter, float opacity)
    {
        if (controller::UsingPad())
        {
            DrawPadControls(painter, opacity);
            return;
        }
        DrawList(painter, opacity);
        const Frame frame = FrameFor(painter.GetCanvas());
        const Placement placement = Place(CurrentSituation());
        DrawPicture(painter, frame, placement, opacity);
        DrawBlocks(painter, frame, placement, opacity);

        // A note about the last change, on the line of the prompts.
        const State& state = Current();
        if (!state.note.empty() && Clock::now() - state.noteSince < kNoteTime)
        {
            const float bottom = painter.GetCanvas().Height() - kMargin;
            painter.DrawStringInRect({frame.left, bottom - widgets::kKeyHeight, frame.left + 700.0f, bottom}, state.note,
                                     {fonts::TextMedium(), 24.0f, kGold.Faded(opacity), 0.0f}, TextAlign::Left);
        }
    }

    std::span<const Prompt> Prompts()
    {
        static constexpr Text kChangeKeys{"CHANGE KEYS", "CHANGER LES TOUCHES", "TASTEN ÄNDERN", "CAMBIA TASTI",
                                          "CAMBIAR TECLAS", "ЗМІНИТИ КЛАВІШІ", "ИЗМЕНИТЬ КЛАВИШИ"};
        static constexpr Text kChange{"CHANGE", "CHANGER", "ÄNDERN", "CAMBIA", "CAMBIAR", "ЗМІНИТИ", "ИЗМЕНИТЬ"};
        static constexpr Text kAdd{"ADD", "AJOUTER", "HINZUFÜGEN", "AGGIUNGI", "AÑADIR", "ДОДАТИ", "ДОБАВИТЬ"};
        static constexpr Text kClear{"CLEAR", "EFFACER", "LÖSCHEN", "RIMUOVI", "QUITAR", "ОЧИСТИТИ", "ОЧИСТИТЬ"};
        static constexpr Text kRestoreAll{"RESTORE ALL", "TOUT RÉINITIALISER", "ALLES ZURÜCKSETZEN", "RIPRISTINA TUTTO",
                                          "RESTABLECER TODO", "СКИНУТИ ВСЕ", "СБРОСИТЬ ВСЁ"};
        static constexpr Text kRestoreDefaults{"RESTORE DEFAULTS", "VALEURS PAR DÉFAUT", "STANDARDWERTE",
                                               "VALORI PREDEFINITI", "VALORES PREDETERMINADOS", "СКИНУТИ ВКЛАДКУ",
                                               "СБРОСИТЬ ВКЛАДКУ"};
        static constexpr Text kBack{"BACK", "RETOUR", "ZURÜCK", "INDIETRO", "ATRÁS", "НАЗАД", "НАЗАД"};
        static constexpr Text kPressKey{"PRESS A KEY OR A MOUSE BUTTON", "APPUYEZ SUR UNE TOUCHE OU UN BOUTON",
                                        "TASTE ODER MAUSTASTE DRÜCKEN", "PREMI UN TASTO O UN PULSANTE DEL MOUSE",
                                        "PULSA UNA TECLA O UN BOTÓN DEL RATÓN", "НАТИСНІТЬ КЛАВІШУ АБО КНОПКУ МИШІ",
                                        "НАЖМИТЕ КЛАВИШУ ИЛИ КНОПКУ МЫШИ"};
        static constexpr Text kCancel{"CANCEL", "ANNULER", "ABBRECHEN", "ANNULLA", "CANCELAR", "СКАСУВАТИ", "ОТМЕНА"};

        static constexpr std::array<Prompt, 3> kOnOption{{
            {kRestoreAll, "R"},
            {kRestoreDefaults, "DEL"},
            {kBack, "BACKSPACE"},
        }};
        static constexpr std::array<Prompt, 4> kOnSituation{{
            {kChangeKeys, "ENTER"},
            {kRestoreAll, "R"},
            {kRestoreDefaults, "DEL"},
            {kBack, "BACKSPACE"},
        }};
        static constexpr std::array<Prompt, 3> kOnKey{{
            {kChange, "ENTER"},
            {kClear, "DEL"},
            {kBack, "BACKSPACE"},
        }};
        static constexpr std::array<Prompt, 2> kOnFreePlace{{
            {kAdd, "ENTER"},
            {kBack, "BACKSPACE"},
        }};
        static constexpr std::array<Prompt, 2> kListening{{
            {kPressKey},
            {kCancel, "ESC"},
        }};

        if (controller::UsingPad())
        {
            static constexpr Text kNavigate{"NAVIGATE", "NAVIGUER", "NAVIGIEREN", "NAVIGA", "NAVEGAR", "НАВІГАЦІЯ", "НАВИГАЦИЯ"};
            static constexpr std::array<Prompt, 3> padPrompts{{
                {kNavigate, nullptr, controller::Button::NavDown},
                {kChange, nullptr, controller::Button::A},
                {kBack, "BACKSPACE"}
            }};
            return padPrompts;
        }
        const State& state = Current();
        if (state.focus == Focus::Listening)
        {
            return kListening;
        }
        if (state.focus == Focus::List)
        {
            if (SelectedOption())
            {
                return kOnOption;
            }
            return kOnSituation;
        }
        const Line* line = SelectedLine();
        if (line && state.slot < key_bindings::InputsOf(line->action).count)
        {
            return kOnKey;
        }
        return kOnFreePlace;
    }
}
