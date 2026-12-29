#include "games/sa/map/BugReport.h"

// <plugin.h> brings in <windows.h>, whose min and max macros would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <plugin.h>
#include <extensions/Screen.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "core/Input.h"
#include "core/Log.h"
#include "core/Module.h"
#include "core/Version.h"
#include "core/render/Canvas.h"
#include "core/render/Color.h"
#include "core/render/Pixels.h"
#include "core/render/PngFile.h"
#include "games/sa/Fonts.h"
#include "games/sa/FrameCapture.h"
#include "games/sa/Widgets.h"

namespace parallax::sa::bug_report
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::TextStyle;
        using render::Vec2;

        constexpr std::array<std::string_view, 9> kKinds{"Roads",           "Ground",  "Water",
                                                         "Buildings",       "Flicker", "Names and icons",
                                                         "Route",           "Fog and territories", "Other"};
        constexpr std::array<std::string_view, 3> kPriorities{"High", "Normal", "Low"};
        constexpr int kNormal = 1;

        constexpr std::size_t kMostLetters = 300;
        constexpr float kDegrees = 180.0f / std::numbers::pi_v<float>;
        constexpr float kNoteSeconds = 2.5f;

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kQuiet = kWhite.WithAlpha(165);
        constexpr Color kPanel = widgets::kInk;
        constexpr Color kGold = Color::FromHex(0xF2C744);
        constexpr Color kCircle = Color::FromHex(0xFF3B30);

        enum class Step
        {
            Closed,
            Picture, // is taken at the end of this frame
            Writing,
            Saving, // at the end of this frame
        };

        struct State
        {
            Step step = Step::Closed;
            int number = 0;
            int kind = 0;
            int priority = kNormal;
            std::string text;
            bool typing = false; // the key that opened the form is up, so letters belong to the text
            Spot spot;
            render::Pixels picture;
            std::string note;
            Clock::time_point noteSince;
        };

        // A function-local static, constructed on first use (see Log.cpp for why).
        State& Current()
        {
            static State state;
            return state;
        }

        // --- Files ----------------------------------------------------------------------------------

        std::filesystem::path Folder()
        {
            return AssetDirectory() / "bugs";
        }

        // One more than the highest number among the pictures, so a report never replaces an older one.
        int NextNumber()
        {
            constexpr std::string_view kPrefix = "bug-";
            int highest = 0;
            std::error_code error;
            for (const auto& file : std::filesystem::directory_iterator(Folder(), error))
            {
                const std::string name = log::ToUtf8(file.path().stem());
                int number = 0;
                if (name.starts_with(kPrefix) &&
                    std::from_chars(name.data() + kPrefix.size(), name.data() + name.size(), number).ec == std::errc())
                {
                    highest = std::max(highest, number);
                }
            }
            return highest + 1;
        }

        std::string LocalTime()
        {
            SYSTEMTIME now;
            GetLocalTime(&now);
            return std::format("{:04}-{:02}-{:02} {:02}:{:02}", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute);
        }

        // JSON has only double numbers, and a float turned into one gets a long tail of digits.
        double Rounded(float value, double steps)
        {
            return std::round(value * steps) / steps;
        }

        bool AppendToList(const State& state, const std::string& picture, const std::string& time)
        {
            const Spot& spot = state.spot;
            const map::View& view = spot.view;
            nlohmann::ordered_json report;
            report["number"] = state.number;
            report["kind"] = kKinds[state.kind];
            report["priority"] = kPriorities[state.priority];
            report["text"] = state.text;
            report["picture"] = picture;
            report["place"] = {Rounded(spot.place.x, 10.0), Rounded(spot.place.y, 10.0), Rounded(spot.place.z, 10.0)};
            report["district"] = spot.district;
            report["mark"] = spot.mark;
            report["view"] = {{"x", Rounded(view.x, 10.0)},
                              {"y", Rounded(view.y, 10.0)},
                              {"distance", Rounded(view.distance, 10.0)},
                              {"turn", Rounded(view.turn, 10000.0)},
                              {"tilt", Rounded(view.tilt, 10000.0)},
                              {"flat", spot.flat}};
            report["screen"] = {static_cast<int>(SCREEN_WIDTH), static_cast<int>(SCREEN_HEIGHT)};
            report["version"] = std::format("{} {}", kVersion, kBuildConfiguration);
            report["time"] = time;

            std::ofstream file(Folder() / "bugs.jsonl", std::ios::app | std::ios::binary);
            file << report.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace) << '\n';
            return file.good();
        }

        // --- Texts ----------------------------------------------------------------------------------

        // Lines no wider than `width`, broken between words.
        std::vector<std::string> Wrap(const Painter& painter, std::string_view text, const TextStyle& style, float width)
        {
            std::vector<std::string> lines(1);
            while (!text.empty())
            {
                // A word with the spaces after it, so that the caret stands where the next letter will be.
                const std::size_t space = text.find(' ');
                const std::size_t next = space == std::string_view::npos ? space : text.find_first_not_of(' ', space);
                const std::string_view word = text.substr(0, next);
                const std::string_view letters = text.substr(0, space);
                if (!lines.back().empty() &&
                    painter.MeasureString(lines.back() + std::string(letters), style) > width)
                {
                    lines.emplace_back();
                }
                lines.back() += word;
                text.remove_prefix(word.size());
            }
            return lines;
        }

        bool IsMiddleOfLetter(char byte)
        {
            return (static_cast<unsigned char>(byte) & 0xC0) == 0x80;
        }

        std::size_t CountLetters(std::string_view text)
        {
            return text.size() - static_cast<std::size_t>(std::ranges::count_if(text, IsMiddleOfLetter));
        }

        void RemoveLastLetter(std::string& text)
        {
            while (!text.empty() && IsMiddleOfLetter(text.back()))
            {
                text.pop_back();
            }
            if (!text.empty())
            {
                text.pop_back();
            }
        }

        void ShowNote(std::string note)
        {
            log::Info("{}", note);
            Current().note = std::move(note);
            Current().noteSince = Clock::now();
        }

        // --- The form -------------------------------------------------------------------------------

        TextStyle TitleStyle()
        {
            return {fonts::Heading(), 42.0f, kGold, 0.03f};
        }

        // "KIND   < Roads >   [LEFT] [RIGHT]". The arrows are keys, so the form explains itself.
        void DrawChoice(Painter& painter, const Rect& row, std::string_view label, std::string_view value,
                        const char* firstKey, const char* secondKey)
        {
            constexpr float kKeyGap = 6.0f;
            const float centerY = (row.top + row.bottom) * 0.5f;
            painter.DrawStringInRect(row, label, {fonts::Heading(), 26.0f, kQuiet, 0.04f}, TextAlign::Left);
            painter.DrawStringInRect({row.left + 130.0f, row.top, row.right, row.bottom}, value,
                                     {fonts::TextBold(), 28.0f, kWhite, 0.0f}, TextAlign::Left);
            const float width = widgets::DrawKey(painter, row.right, centerY, secondKey, 1.0f);
            widgets::DrawKey(painter, row.right - width - kKeyGap, centerY, firstKey, 1.0f);
        }

        void DrawTextField(Painter& painter, const Rect& box, const std::vector<std::string>& lines, const TextStyle& style,
                      float pitch)
        {
            const State& state = Current();
            painter.FillRoundedRect(box, 6.0f, kWhite.WithAlpha(22));
            painter.StrokeRoundedRect(box, 6.0f, 2.0f, kWhite.WithAlpha(90));
            const float left = box.left + 18.0f;
            float y = box.top + 20.0f;
            if (state.text.empty())
            {
                painter.DrawString({left, y}, "What is wrong?", {style.font, style.size, kWhite.WithAlpha(90), 0.0f});
            }
            for (std::size_t i = 0; i < lines.size(); ++i, y += pitch)
            {
                painter.DrawString({left, y}, lines[i], style);
                const auto halfSeconds = std::chrono::duration_cast<std::chrono::milliseconds>(
                                             Clock::now().time_since_epoch()).count() / 500;
                if (i + 1 == lines.size() && halfSeconds % 2 == 0)
                {
                    const float x = left + painter.MeasureString(lines[i], style) + 2.0f;
                    painter.FillRect({x, y - 6.0f, x + 2.0f, y + style.size * 0.7f + 6.0f}, kGold);
                }
            }
        }

        void DrawForm(Painter& painter)
        {
            constexpr float kWidth = 680.0f;
            constexpr float kMargin = 52.0f;
            constexpr float kPadding = 28.0f;
            constexpr float kTop = 146.0f; // below the bar of the map
            constexpr float kRow = 52.0f;
            constexpr float kPitch = 38.0f;

            const State& state = Current();
            const TextStyle style{fonts::Text(), 28.0f, kWhite, 0.0f};
            const float inner = kWidth - kPadding * 2.0f;
            const std::vector<std::string> lines = Wrap(painter, state.text, style, inner - 40.0f);
            const float textHeight = 28.0f + kPitch * static_cast<float>(std::max<std::size_t>(lines.size(), 4));

            // On the other half of the screen than the flaw, so that it can be seen while writing about it.
            const float screenWidth = painter.GetCanvas().Width();
            const bool atLeft = state.spot.cursor.x > screenWidth * 0.5f;
            const float height = kPadding * 2.0f + 50.0f + kRow * 3.0f + textHeight + 34.0f;
            const Rect panel = Rect::FromSize(atLeft ? kMargin : screenWidth - kMargin - kWidth, kTop, kWidth, height);
            painter.FillRoundedRect(panel, 10.0f, kPanel.WithAlpha(242));

            Rect row = Rect::FromSize(panel.left + kPadding, panel.top + kPadding, inner, 40.0f);
            const auto next = [&row](float distance)
            {
                row.top += distance;
                row.bottom += distance;
            };
            painter.DrawStringInRect(row, std::format("BUG {}", state.number), TitleStyle(), TextAlign::Left);
            painter.DrawStringInRect(row, std::format("{:.0f}, {:.0f}", state.spot.place.x, state.spot.place.y),
                                     {fonts::Text(), 24.0f, kQuiet, 0.0f}, TextAlign::Right);
            next(60.0f);
            DrawChoice(painter, row, "KIND", kKinds[state.kind], "←", "→");
            next(kRow);
            DrawChoice(painter, row, "PRIORITY", kPriorities[state.priority], "↑", "↓");
            next(kRow + 6.0f);
            DrawTextField(painter, Rect::FromSize(row.left, row.top, inner, textHeight), lines, style, kPitch);
            next(textHeight + 18.0f);

            const float centerY = (row.top + row.bottom) * 0.5f;
            const TextStyle label{fonts::Heading(), 28.0f, kWhite, 0.04f};
            float right = row.right;
            for (const auto& [text, key] : {std::pair{"SAVE", "ENTER"}, std::pair{"CANCEL", "ESC"}})
            {
                right -= widgets::DrawKey(painter, right, centerY, key, 1.0f) + 12.0f;
                painter.DrawStringInRect({row.left, row.top, right, row.bottom}, text, label, TextAlign::Right);
                right -= painter.MeasureString(text, label) + 32.0f;
            }
        }

        // --- The picture ----------------------------------------------------------------------------

        // The whole frame, at its own size.
        std::optional<render::Pixels> CaptureScreen()
        {
            return CaptureFrame(std::numeric_limits<int>::max());
        }

        void DrawCircle(Painter& painter)
        {
            constexpr float kRadius = 74.0f;
            constexpr float kFull = 2.0f * std::numbers::pi_v<float>;
            const Vec2 center = Current().spot.cursor;
            painter.StrokeArc(center, kRadius, 9.0f, 0.0f, kFull, render::colors::kBlack.WithAlpha(150));
            painter.StrokeArc(center, kRadius, 5.0f, 0.0f, kFull, kCircle);
        }

        void TakePicture(Painter& painter, const Spot& spot)
        {
            State& state = Current();
            state.spot = spot;
            DrawCircle(painter);
            std::optional<render::Pixels> picture = CaptureScreen();
            if (!picture)
            {
                Cancel();
                ShowNote("No picture of the bug: see the log");
                return;
            }
            state.picture = std::move(*picture);
            state.step = Step::Writing;
        }

        // Draws the report over the top of the screen, from edge to edge. Returns how high it is.
        float DrawStrip(Painter& painter, const std::string& time)
        {
            constexpr float kMargin = 52.0f;
            constexpr float kPitch = 48.0f;
            const State& state = Current();
            const Spot& spot = state.spot;
            const float width = painter.GetCanvas().Width();
            const TextStyle style{fonts::TextMedium(), 36.0f, kWhite, 0.0f};
            const TextStyle quiet{fonts::Text(), 25.0f, kQuiet, 0.0f};
            const std::vector<std::string> lines =
                Wrap(painter, state.text.empty() ? "(no description)" : state.text, style, width - kMargin * 2.0f);

            constexpr float kLinesTop = 92.0f;
            const float factsTop = kLinesTop + kPitch * static_cast<float>(lines.size()) + 8.0f;
            const float height = factsTop + 44.0f;
            painter.FillRect({0.0f, 0.0f, width, height}, kPanel);
            painter.FillRect({0.0f, height - 4.0f, width, height}, kGold);

            const std::string title = std::format("BUG {}", state.number);
            painter.DrawString({kMargin, 28.0f}, title, TitleStyle());
            painter.DrawString({kMargin + painter.MeasureString(title, TitleStyle()) + 28.0f, 28.0f},
                               std::format("{}  ·  {} priority", kKinds[state.kind], kPriorities[state.priority]),
                               {fonts::Heading(), 42.0f, kWhite, 0.03f});
            painter.DrawString({width - kMargin, 32.0f}, std::format("{}  ·  v{} {}", time, kVersion, kBuildConfiguration),
                               quiet, TextAlign::Right);
            for (std::size_t i = 0; i < lines.size(); ++i)
            {
                painter.DrawString({kMargin, kLinesTop + kPitch * static_cast<float>(i)}, lines[i], style);
            }

            std::string facts = std::format("Place {:.1f}, {:.1f}, {:.1f}", spot.place.x, spot.place.y, spot.place.z);
            for (const std::string& name : {spot.district, spot.mark})
            {
                facts += name.empty() ? std::string() : "  ·  " + name;
            }
            facts += std::format("  ·  {} view from {:.0f} m, turn {:.0f}°, tilt {:.0f}°", spot.flat ? "2D" : "3D",
                                 spot.view.distance, spot.view.turn * kDegrees, spot.view.tilt * kDegrees);
            painter.DrawString({kMargin, factsTop}, facts, quiet);
            return height;
        }

        // Puts the upper `rows` rows of one picture above another one of the same width.
        void PutAbove(const render::Pixels& strip, int rows, render::Pixels& picture)
        {
            const auto size = static_cast<std::ptrdiff_t>(strip.width) * rows * 4;
            picture.rgba.insert(picture.rgba.begin(), strip.rgba.begin(), strip.rgba.begin() + size);
            picture.height += rows;
        }

        // The strip is drawn on the screen for one frame, because only the game's renderer has the fonts. Nothing of the
        // map is lost under it: the picture of the map was taken before.
        bool WriteReport(Painter& painter)
        {
            const State& state = Current();
            const std::string time = LocalTime();
            const float height = DrawStrip(painter, time);
            const std::optional<render::Pixels> strip = CaptureScreen();
            if (!strip || strip->width != state.picture.width)
            {
                log::Warning("Bug report: no picture of the text");
                return false;
            }
            const int rows = std::min(static_cast<int>(std::ceil(painter.GetCanvas().ToScreen(height))), strip->height);
            render::Pixels picture = state.picture;
            PutAbove(*strip, rows, picture);

            std::error_code error;
            std::filesystem::create_directories(Folder(), error);
            const std::string name = std::format("bug-{:03}.png", state.number);
            return render::SavePng(Folder() / name, picture) && AppendToList(state, name, time);
        }

        void Save(Painter& painter)
        {
            State& state = Current();
            if (!WriteReport(painter))
            {
                state.step = Step::Writing; // the text isn't lost, and Enter tries again
                ShowNote(std::format("Bug {} can't be saved: see the log", state.number));
                return;
            }
            Cancel();
            ShowNote(std::format("Bug {} saved", state.number));
        }

        void DrawNote(Painter& painter)
        {
            const State& state = Current();
            const float seconds = std::chrono::duration<float>(Clock::now() - state.noteSince).count();
            if (state.note.empty() || seconds > kNoteSeconds)
            {
                return;
            }
            const TextStyle style{fonts::TextMedium(), 30.0f, kWhite, 0.0f};
            const float width = painter.MeasureString(state.note, style) + 56.0f;
            const Rect box = painter.GetCanvas().Place(render::Anchor::Top, {0.0f, 146.0f}, {width, 60.0f});
            painter.FillRoundedRect(box, 8.0f, kPanel.WithAlpha(242));
            painter.DrawStringInRect(box, state.note, style);
        }
    }

    void Open()
    {
        State& state = Current();
        state.step = Step::Picture;
        state.number = NextNumber();
        state.kind = 0;
        state.priority = kNormal;
        state.text.clear();
        state.typing = false;
        state.note.clear();
    }

    void Cancel()
    {
        State& state = Current();
        state.step = Step::Closed;
        state.picture = {};
        input::CollectText(false);
    }

    bool IsOpen()
    {
        return Current().step != Step::Closed;
    }

    bool IsWriting()
    {
        return Current().step == Step::Writing;
    }

    void HandleInput()
    {
        State& state = Current();
        if (state.step != Step::Writing)
        {
            return;
        }
        if (input::Pressed(VK_ESCAPE))
        {
            Cancel();
            input::Consume(); // the map would take the same key for "back"
            return;
        }
        if (input::Pressed(VK_RETURN))
        {
            state.step = Step::Saving;
            return;
        }

        const auto choose = [](int& index, std::size_t count, int previous, int next)
        {
            const int size = static_cast<int>(count);
            const int step = (input::PressedOrRepeated(next) ? 1 : 0) - (input::PressedOrRepeated(previous) ? 1 : 0);
            index = (index + step + size) % size;
        };
        choose(state.kind, kKinds.size(), VK_LEFT, VK_RIGHT);
        choose(state.priority, kPriorities.size(), VK_UP, VK_DOWN);

        // Windows reports a key as pressed before the game gets its letter. The M that opened the form would be the
        // first letter of the text, so the text begins when that key is up.
        if (!state.typing)
        {
            state.typing = !input::IsDown('M');
            if (state.typing)
            {
                input::CollectText(true);
            }
            return;
        }
        if (input::PressedOrRepeated(VK_BACK))
        {
            RemoveLastLetter(state.text);
        }
        const std::string_view typed = input::TypedText();
        if (CountLetters(state.text) + CountLetters(typed) <= kMostLetters)
        {
            state.text += typed;
        }
    }

    void Draw(Painter& painter, const Spot& spot)
    {
        switch (Current().step)
        {
        case Step::Closed:
            break;
        case Step::Picture:
            TakePicture(painter, spot);
            break;
        case Step::Writing:
            DrawCircle(painter);
            DrawForm(painter);
            break;
        case Step::Saving:
            Save(painter);
            break;
        }
        DrawNote(painter);
    }
}
