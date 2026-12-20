#pragma once

#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/protocols/core/Compositor.hpp>
#include <hyprland/protocols/xdg-shell.hpp>
#include <hyprland/protocols/xdg-decoration-unstable-v1.hpp>
#include <hyprland/protocols/kde-server-decoration.hpp>
#include <hyprutils/math/Edges.hpp>

// As in Omarchy's decorationMode.cpp, the negotiated mode lives in
// Hyprland's private protocol tables. Keep all access in this header.
// The plugin checks the exact compositor ABI before attaching to a window.
#define private public
#include <hyprland/src/protocols/XDGShell.hpp>
#include <hyprland/src/protocols/XDGDecoration.hpp>
#include <hyprland/src/protocols/ServerDecorationKDE.hpp>
#undef private

namespace Luna {

enum class DecorationMode { Unknown, Client, Server };

inline DecorationMode negotiatedMode(PHLWINDOW window) {
    // Start with a live surface, never dereference a stale toplevel key.
    const auto surface = window->resource();
    if (!surface || !surface->m_role || surface->m_role->role() != SURFACE_ROLE_XDG_SHELL)
        return DecorationMode::Unknown;
    const auto xdg = static_cast<CXDGSurfaceRole*>(surface->m_role.get())->m_xdgSurface.lock();
    const auto top = xdg ? xdg->m_toplevel.lock() : nullptr;
    const auto resource = top && top->m_resource ? top->m_resource->resource() : nullptr;
    if (resource && PROTO::xdgDecoration) {
        const auto& decorations = PROTO::xdgDecoration->m_decorations;
        const auto found = decorations.find(resource);
        if (found != decorations.end() && found->second && found->second->m_resource) {
            const auto& decoration = *found->second;
            const auto live = decoration.m_resource->resource();
            if (live && wl_resource_get_client(live) == surface->client()) {
                // set_mode is a preference. The last configure sent by the
                // compositor determines which side must supply the frame.
                return decoration.mostRecentlySent == ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE
                    ? DecorationMode::Server : DecorationMode::Client;
            }
        }
    }
    if (PROTO::serverDecorationKDE) {
        for (const auto& decoration : PROTO::serverDecorationKDE->m_decos) {
            if (decoration && decoration->m_surf == surface)
                return decoration->m_mostRecentlySent == ORG_KDE_KWIN_SERVER_DECORATION_MANAGER_MODE_SERVER
                    ? DecorationMode::Server : DecorationMode::Client;
        }
    }
    return DecorationMode::Unknown;
}

} // namespace Luna
