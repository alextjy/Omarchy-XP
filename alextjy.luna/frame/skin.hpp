#pragma once

#include "k1.h"
#include "snap.hpp"
#include "shell_icons.hpp"
#include <hyprgraphics/image/Image.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/pass/TexPassElement.hpp>
#include <gio/gdesktopappinfo.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <map>

namespace Luna {

using Texture = SP<Render::ITexture>;
constexpr int border = K1::frameEdge;
constexpr int caption = K1::frameHeight;
constexpr int buttonSize = K1::frameButton;
constexpr int spacing = K1::tight;
constexpr int inset = border + spacing;
constexpr int iconSize = 20;
constexpr int iconLeft = 2 * border;
constexpr int textLeft = iconLeft + iconSize + K1::gap;

enum class Part { None, Caption, Icon, Close, Maximize, Restore, Minimize };

// Paint and hit-test the very same rectangles, dropping the leftmost controls
// first when an application makes a very narrow window.
struct Layout {
    std::array<std::pair<Part, CBox>, 3> buttons{};
    CBox icon;
    double textWidth = 0;

    Layout(double width, bool maximized) {
        double right = width - inset;
        int index = 0;
        for (auto part : {Part::Close, maximized ? Part::Restore : Part::Maximize, Part::Minimize}) {
            if (right < buttonSize + border)
                break;
            right -= buttonSize;
            buttons[index++] = {part, CBox{right, (caption - buttonSize) / 2, buttonSize, buttonSize}};
            right -= spacing;
        }
        if (right >= iconLeft + iconSize)
            icon = {iconLeft, (caption - iconSize) / 2, iconSize, iconSize};
        textWidth = std::max(0.0, right - textLeft - spacing);
    }

    Part hit(Vector2D point, bool maximized) const {
        for (auto [part, box] : buttons) {
            if (part == Part::None)
                break;
            // The controls of a maximized window reach the screen edge.
            if (maximized) {
                box.h += box.y;
                box.y = 0;
                if (part == Part::Close)
                    box.w += inset;
            }
            if (box.containsPoint(point))
                return part;
        }
        return icon.w && icon.containsPoint(point) ? Part::Icon : Part::Caption;
    }
};

// Blue\FrameCaption, FrameMaximized, FrameLeft, FrameRight and FrameBottom
// have separate focused and unfocused images. Only stretch the middle span.
struct Strip {
    Texture left, middle, right;
};

struct FrameImages {
    Strip normal, maximized, bottom;
    Texture left, right;
};

struct Skin {
    std::array<FrameImages, 2> frames;
    std::array<std::array<Texture, 4>, 8> buttons;
    std::array<Texture, static_cast<size_t>(Snap::Action::Middle) + 1> gestures;
    Texture fallback;

    static Texture cut(cairo_surface_t* sheet, int x, int y, int width, int height) {
        auto surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
        auto cr = cairo_create(surface);
        cairo_set_source_surface(cr, sheet, -x, -y);
        cairo_paint(cr);
        cairo_destroy(cr);
        auto texture = g_pHyprRenderer->createTexture(surface);
        cairo_surface_destroy(surface);
        return texture;
    }

    explicit Skin(const std::string& directory) {
        Hyprgraphics::CImage frame(directory + "/k1/controls/frame.png");
        Hyprgraphics::CImage controls(directory + "/k1/controls/buttons.png");
        Hyprgraphics::CImage actions(directory + "/k1/controls/gesture-buttons.png");
        Hyprgraphics::CImage icon(directory + "/art/app.png");
        if (!frame.success() || !controls.success() || !actions.success() || !icon.success())
            throw std::runtime_error("Missing Luna frame images");
        auto sheet = frame.cairoSurface()->cairo();
        auto strip = [sheet](int y, int width, int height, int left, int right) {
            return Strip{cut(sheet, 0, y, left, height), cut(sheet, left, y, width - left - right, height),
                         cut(sheet, width - right, y, right, height)};
        };
        for (int state = 0; state < 2; ++state) {
            const int y = state * 94;
            frames[state] = {strip(y, 66, caption, 28, 35), strip(y + 29, 66, caption, 28, 35),
                             strip(y + 89, 49, border, 5, 5), cut(sheet, 0, y + 58, border, 31), cut(sheet, 4, y + 58, border, 31)};
        }
        // Rows are normal, hot, pressed and disabled for each focus state.
        for (int row = 0; row < 8; ++row)
            for (int col = 0; col < 4; ++col)
                buttons[row][col] = cut(controls.cairoSurface()->cairo(), col * buttonSize, row * buttonSize, buttonSize, buttonSize);
        // One Luna button per Snap::Action, in enum order, skipping None.
        for (size_t i = 1; i < gestures.size(); ++i)
            gestures[i] = cut(actions.cairoSurface()->cairo(), (i - 1) * buttonSize, 0, buttonSize, buttonSize);
        fallback = g_pHyprRenderer->createTexture(icon.cairoSurface()->cairo());
    }
};

inline std::string iconPath(std::string name) {
    std::error_code error;
    if (name.starts_with('/'))
        return std::filesystem::is_regular_file(name, error) ? name : "";
    if (name.ends_with(".png") || name.ends_with(".svg"))
        name.resize(name.size() - 4);
    if (name.empty() || name.contains('/'))
        return {};
    auto lookup = [&](const std::filesystem::path& root) -> std::string {
        for (auto size : {"16x16", "scalable", "32x32", "48x48", "64x64", "128x128", "256x256", "512x512"}) {
            auto file = root / "icons/hicolor" / size / "apps" / (name + (std::string_view(size) == "scalable" ? ".svg" : ".png"));
            if (std::filesystem::is_regular_file(file, error))
                return file;
        }
        for (auto extension : {".png", ".svg"}) {
            auto file = root / "pixmaps" / (name + extension);
            if (std::filesystem::is_regular_file(file, error))
                return file;
        }
        return {};
    };
    auto path = lookup(g_get_user_data_dir());
    for (auto root = g_get_system_data_dirs(); path.empty() && *root; ++root)
        path = lookup(*root);
    return path;
}

struct AppInfo {
    std::string name;
    std::string icon;
};

inline AppInfo appInfo(const std::string& app) {
    if (app == "luna-files")
        return {.name = {}, .icon = std::string(g_get_home_dir()) + "/.config/omarchy/plugins/alextjy.luna/art/computer.png"};
    if (app == "luna-settings")
        return {.name = {}, .icon = std::string(g_get_home_dir()) + "/.config/omarchy/plugins/alextjy.luna/art/appearance.png"};
    if (app == "luna-resources")
        return {.name = {}, .icon = std::string(g_get_home_dir()) + "/.config/omarchy/plugins/alextjy.luna/art/resources.png"};
    if (app == "luna-mihomo")
        return {.name = {}, .icon = std::string(g_get_home_dir()) + "/.config/omarchy/plugins/alextjy.luna/files/art/broadband-sm.png"};
    if (app == "luna-updates")
        return {.name = {}, .icon = std::string(g_get_home_dir()) + "/.config/omarchy/plugins/alextjy.luna/art/updates.png"};
    if (app == "luna-clamav")
        return {.name = {}, .icon = std::string(g_get_home_dir()) + "/.config/omarchy/plugins/alextjy.luna/files/art/clamav.png"};
    if (app == "luna-tailscale")
        return {.name = {}, .icon = std::string(g_get_home_dir()) + "/.config/omarchy/plugins/alextjy.luna/files/art/network-places-sm.png"};
    AppInfo info{.name = app};
    if (app.empty() || app.contains('/'))
        return info;
    auto entry = g_desktop_app_info_new((app + ".desktop").c_str());
    // An X11 window's class can differ from the desktop file name.
    if (!entry) {
        auto matches = g_desktop_app_info_search(app.c_str());
        for (auto group = matches; group && *group; ++group) {
            for (auto id = *group; !entry && *id; ++id) {
                auto candidate = g_desktop_app_info_new(*id);
                if (!candidate)
                    continue;
                auto wmClass = g_desktop_app_info_get_startup_wm_class(candidate);
                if (wmClass && !g_ascii_strcasecmp(wmClass, app.c_str()))
                    entry = candidate;
                else
                    g_object_unref(candidate);
            }
            g_strfreev(*group);
        }
        g_free(matches);
    }
    if (entry) {
        if (const auto name = g_app_info_get_display_name(G_APP_INFO(entry)); name && *name)
            info.name = name;
        for (auto key : {"X-Omarchy-Titlebar-Icon", "Icon"}) {
            if (auto value = g_desktop_app_info_get_string(entry, key)) {
                info.icon = iconPath(value);
                g_free(value);
                if (!info.icon.empty())
                    break;
            }
        }
        g_object_unref(entry);
    }
    if (info.icon.empty())
        info.icon = iconPath(app);
    return info;
}

struct Painter {
    Render::CRenderContext& context;
    Vector2D origin;
    float scale;
    float alpha;

    void image(const Texture& texture, CBox box) const {
        if (!texture || box.w <= 0 || box.h <= 0)
            return;
        box.translate(origin).scale(scale).round();
        if (box.w < 1 || box.h < 1)
            return;
        CTexPassElement::SRenderData data;
        data.tex = texture;
        data.box = box;
        data.a = alpha;
        g_pHyprRenderer->addPassElement(context, makeUnique<CTexPassElement>(std::move(data)));
    }

    void strip(const Strip& images, double y, double width) const {
        const double height = images.middle->m_size.y;
        const double left = std::min(images.left->m_size.x, std::floor(width / 2));
        const double right = std::min(images.right->m_size.x, width - left);
        image(images.left, {0, y, left, height});
        image(images.middle, {left, y, width - left - right, height});
        image(images.right, {width - right, y, right, height});
    }
};

// Pango treats line separators as paragraph breaks. Keep a title on one
// line and allow the application name to stand in for whitespace-only titles.
inline std::string singleLine(const std::string& value) {
    auto valid = g_utf8_make_valid(value.data(), value.size());
    std::string result;
    bool space = false;
    for (auto p = valid; *p; p = g_utf8_next_char(p)) {
        const auto ch = g_utf8_get_char(p);
        if (g_unichar_isspace(ch) || g_unichar_iscntrl(ch)) {
            space = !result.empty();
            continue;
        }
        if (space)
            result += ' ';
        space = false;
        result.append(p, g_utf8_next_char(p));
    }
    g_free(valid);
    return result;
}

struct CaptionText {
    std::string title;
    int width = 0;
    bool active = false;
    Texture text, shadow;

    void draw(const Painter& painter, const std::string& label, const std::string& fallback, double available, bool focused) {
        const int pixels = std::floor(available * painter.scale);
        if (pixels < K1::body * painter.scale)
            return;
        if (title != label || width != pixels || active != focused) {
            title = label;
            width = pixels;
            active = focused;
            auto line = singleLine(title);
            if (line.empty())
                line = singleLine(fallback);
            if (line.empty()) {
                text.reset();
                shadow.reset();
                return;
            }
            auto render = [&](uint32_t color) {
                return g_pHyprRenderer->renderText(line, CHyprColor{color}, std::round(K1::title * painter.scale), false,
                                                   K1::captionFamily, width, 700);
            };
            // Luna's Caption and MaxCaption specify a shadow only for the active state.
            text = render(active ? K1::argb(K1::paper) : K1::argb(K1::captionInactive));
            shadow = active ? render(K1::argb(K1::captionShadow)) : nullptr;
        }
        if (!text)
            return;
        const auto size = text->m_size / painter.scale;
        const double y = std::round((caption - size.y) * painter.scale / 2) / painter.scale;
        const CBox box{Vector2D{double(textLeft), y}, size};
        if (shadow)
            painter.image(shadow, box.copy().translate({1, 1}));
        painter.image(text, box);
    }
};

} // namespace Luna
