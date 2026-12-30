#include "games/sa/Widgets.h"

#include <algorithm>
#include <format>
#include <string>
#include <utility>

#include "core/render/Color.h"
#include "games/sa/ActiveTheme.h"
#include "games/sa/Fonts.h"
#include "core/Module.h"
#include "core/render/Image.h"
#include <plugin.h>
#include <cstring>

namespace parallax::sa::widgets
{
    namespace
    {
        using render::Color;
        using render::Painter;
        using render::Rect;
        using render::TextAlign;
        using render::TextStyle;

        constexpr Color kWhite = render::colors::kWhite;
        constexpr Color kKeyFace = kWhite;
        constexpr Color kKeyRingColor = Color::FromHex(0x1C181E).WithAlpha(230);
        constexpr Color kKeyLabel = Color::FromHex(0x18141A);

        constexpr float kKeyRadius = 7.0f;
        constexpr float kKeyRingWidth = 2.0f;
        constexpr float kKeyPadding = 12.0f;

        using controller::Button;
        constexpr std::array<const char*, controller::Count> kButtonNames{
            "a", "b", "x", "y", "lb", "rb", "lt", "rt", "ls", "rs", "start", "back",
            "up", "down", "left", "right", "nav-up", "nav-down", "nav-left", "nav-right",
            "right-stick-x", "right-stick-y", "left-stick"
        };
        using Pictures = std::array<std::array<std::unique_ptr<render::Image>, controller::Count>, 2>;
        Pictures& Images()
        {
            static Pictures pictures;
            return pictures;
        }
        std::array<std::unique_ptr<render::Image>, 2>& ControllerPictures()
        {
            static std::array<std::unique_ptr<render::Image>, 2> pictures;
            return pictures;
        }
        Button DefaultButton(const char* key)
        {
            if (!key) return Button::None;
            if (std::strcmp(key, "ENTER") == 0) return Button::A;
            if (std::strcmp(key, "BACKSPACE") == 0 || std::strcmp(key, "ESC") == 0) return Button::B;
            if (std::strcmp(key, "DEL") == 0) return Button::X;
            if (key[0] && !key[1]) return controller::MenuButton(key[0]);
            return Button::None;
        }
        const render::Image* ButtonImage(const char* key, Button button)
        {
            if (!controller::UsingPad()) return nullptr;
            if (button == Button::None) button = DefaultButton(key);
            if (button == Button::None) return nullptr;
            return Images()[controller::PlayStationButtons() ? 1 : 0][controller::Index(button)].get();
        }
        float ImageWidth(const render::Image& image)
        {
            return kKeyHeight * static_cast<float>(image.Width()) / static_cast<float>(image.Height());
        }

        TextStyle KeyLabelStyle(float opacity)
        {
            return {fonts::HeadingBold(), 26.0f, kKeyLabel.Faded(opacity), 0.02f};
        }

        TextStyle PromptStyle(float opacity)
        {
            return {fonts::Heading(), 30.0f, kWhite.Faded(opacity), 0.04f};
        }
    }

    void Install()
    {
        const auto root = AssetDirectory() / "ui" / "input" / "controller";
        for (std::size_t style = 0; style < Images().size(); ++style)
            for (std::size_t i = 0; i < kButtonNames.size(); ++i)
                Images()[style][i] = render::Image::Load(root / (style == 0 ? "xbox" : "playstation") /
                                                       (std::string(kButtonNames[i]) + ".png"));
        for (std::size_t style = 0; style < ControllerPictures().size(); ++style)
            ControllerPictures()[style] = render::Image::Load(root / (style == 0 ? "xbox" : "playstation") / "controller.png");
        plugin::Events::shutdownRwEvent += []
        {
            for (const auto& style : Images())
                for (const auto& image : style)
                    if (image) image->ReleaseTexture();
            for (const auto& image : ControllerPictures())
                if (image) image->ReleaseTexture();
        };
    }
    bool DrawControllerPicture(Painter& painter, const Rect& bounds, float opacity)
    {
        const auto& image = ControllerPictures()[controller::PlayStationButtons() ? 1 : 0];
        if (!image || image->Width() <= 0 || image->Height() <= 0)
            return false;
        const float scale = std::min(bounds.Width() / static_cast<float>(image->Width()),
                                     bounds.Height() / static_cast<float>(image->Height()));
        const float width = image->Width() * scale;
        const float height = image->Height() * scale;
        painter.DrawImage(Rect::FromSize(bounds.left + (bounds.Width() - width) * 0.5f,
                                         bounds.top + (bounds.Height() - height) * 0.5f, width, height),
                          *image, kWhite.Faded(opacity));
        return true;
    }

    float KeyWidth(const Painter& painter, const char* key, Button button)
    {
        if (const auto* image = ButtonImage(key, button)) return ImageWidth(*image);
        if (!key) return 0.0f;
        return std::max(kKeyHeight, painter.MeasureString(key, KeyLabelStyle(1.0f)) + kKeyPadding * 2.0f);
    }

    float DrawKey(Painter& painter, float right, float centerY, const char* key, float opacity, Button button)
    {
        if (const auto* image = ButtonImage(key, button))
        {
            const float width = ImageWidth(*image);
            painter.DrawImage({right-width, centerY-kKeyHeight*0.5f, right, centerY+kKeyHeight*0.5f},
                              *image, kWhite.Faded(opacity));
            return width;
        }
        if (!key) return 0.0f;
        const float width = KeyWidth(painter, key, button);
        const Rect box{right - width, centerY - kKeyHeight * 0.5f, right, centerY + kKeyHeight * 0.5f};
        painter.FillRoundedRect(box, kKeyRadius, kKeyRingColor.Faded(opacity));
        painter.FillRoundedRect(box.Inset(kKeyRingWidth), kKeyRadius - kKeyRingWidth, kKeyFace.Faded(opacity));
        painter.DrawStringInRect(box, key, KeyLabelStyle(opacity));
        return width;
    }

    void DrawPrompts(Painter& painter, std::span<const Prompt> prompts, float opacity, float margin)
    {
        const render::Canvas& canvas = painter.GetCanvas();
        const TextStyle style = PromptStyle(opacity);
        const float centerY = canvas.Height() - margin - kKeyHeight * 0.5f;
        float right = canvas.Width() - margin;

        for (auto it = prompts.rbegin(); it != prompts.rend(); ++it)
        {
            if (it->key || it->button != Button::None)
            {
                right -= DrawKey(painter, right, centerY, it->key, opacity, it->button) + 12.0f;
            }
            const std::string_view label = localization::Tr(it->label);
            const float width = painter.MeasureString(label, style);
            painter.DrawStringInRect({right - width, centerY - 20.0f, right, centerY + 20.0f}, label, style,
                                     TextAlign::Right);
            right -= width + 44.0f;
        }
    }

    void DrawHighlight(Painter& painter, const Rect& row, float solidPart, float opacity)
    {
        const Color solid = kWhite.Faded(opacity);
        const Color half = kWhite.WithAlpha(118).Faded(opacity);
        const Color faint = kWhite.WithAlpha(72).Faded(opacity);
        const float solidRight = row.left + row.Width() * solidPart;
        const float halfRight = (solidRight + row.right) * 0.5f;
        painter.FillRect({row.left, row.top, solidRight, row.bottom}, solid);
        painter.FillHorizontalGradient({solidRight, row.top, halfRight, row.bottom}, solid, half);
        painter.FillHorizontalGradient({halfRight, row.top, row.right, row.bottom}, half, faint);
        painter.StrokeRect(row, 1.5f, kWhite.WithAlpha(90).Faded(opacity));
    }

    void DrawLine(Painter& painter, float left, float right, float y, float opacity)
    {
        const Color color = kWhite.WithAlpha(80).Faded(opacity);
        painter.FillHorizontalGradient({left, y - 0.75f, right, y + 0.75f}, color, color.WithAlpha(0));
    }

    void DrawLogo(Painter& painter, render::Vec2 topLeft, float height, float opacity)
    {
        const render::Font* top = fonts::Heading();
        const render::Font* bottom = fonts::HeadingBold();
        if (!top || !bottom)
        {
            return;
        }
        // Laid out for a second line of this size, then scaled to the wanted height.
        constexpr float kTopSize = 40.0f;
        constexpr float kBottomSize = 120.0f;
        constexpr float kBottomOffset = 52.0f;
        const float scale = height / (kBottomOffset + bottom->CapHeight(kBottomSize));
        painter.DrawString(topLeft, "GRAND THEFT AUTO", {top, kTopSize * scale, kWhite.Faded(opacity), 0.12f});
        painter.DrawString({topLeft.x, topLeft.y + kBottomOffset * scale}, theme::Current().title,
                           {bottom, kBottomSize * scale, kWhite.Faded(opacity), 0.02f});
    }

    void DrawProgress(Painter& painter, render::Vec2 bottomLeft, float width, const localization::Text& label, float share,
                      float opacity)
    {
        constexpr float kBarHeight = 4.0f;
        constexpr float kLineHeight = 36.0f;
        const TextStyle style{fonts::Text(), 24.0f, kWhite.WithAlpha(230).Faded(opacity), 0.0f};
        const Rect bar{bottomLeft.x, bottomLeft.y - kBarHeight, bottomLeft.x + width, bottomLeft.y};
        const Rect line{bar.left, bar.top - kLineHeight, bar.right, bar.top};
        painter.DrawStringInRect(line, localization::Tr(label), style, TextAlign::Left);
        painter.DrawStringInRect(line, std::format("{}%", static_cast<int>(share * 100.0f)), style, TextAlign::Right);
        painter.FillRect(bar, kWhite.WithAlpha(70).Faded(opacity));
        painter.FillRect({bar.left, bar.top, bar.left + width * share, bar.bottom}, kWhite.Faded(opacity));
    }

    float DrawParagraph(Painter& painter, render::Vec2 topLeft, float width, std::string_view text,
                        const TextStyle& style, float lineHeight)
    {
        float y = topLeft.y;
        std::string line;
        std::size_t start = 0;
        while (start < text.size())
        {
            std::size_t end = text.find(' ', start);
            if (end == std::string_view::npos)
            {
                end = text.size();
            }
            const std::string_view word = text.substr(start, end - start);
            start = end + 1;
            if (word.empty())
            {
                continue;
            }

            std::string candidate = line.empty() ? std::string(word) : line + ' ' + std::string(word);
            // A word that doesn't fit on its own still gets a line of its own.
            if (!line.empty() && painter.MeasureString(candidate, style) > width)
            {
                painter.DrawString({topLeft.x, y}, line, style);
                y += lineHeight;
                candidate = std::string(word);
            }
            line = std::move(candidate);
        }
        if (!line.empty())
        {
            painter.DrawString({topLeft.x, y}, line, style);
            y += lineHeight;
        }
        return y;
    }
}
