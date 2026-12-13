#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/layout/LayoutManager.hpp>
#include <hyprland/src/layout/space/Space.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/desktop/state/FocusState.hpp>
#include <hyprland/src/desktop/view/window/WindowGroupMembership.hpp>
#include <hyprland/src/managers/fullscreen/FullscreenController.hpp>
#include <hyprland/src/state/MonitorState.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/config/ConfigValue.hpp>
#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>
#include <linux/input-event-codes.h>
#include "zones.hpp"
#include <memory>
#include <stdexcept>
#include <vector>

namespace {
using namespace snap;
using Target = SP<Layout::ITarget>;

struct Preview {
    PHLMONITORREF monitor;
    CBox work, frame;
    std::optional<Zone> zone;
    bool picker = false;
    int diagram = -1;

    bool same(const Preview& other) const {
        return monitor == other.monitor && work == other.work && frame == other.frame &&
               zone == other.zone && picker == other.picker && diagram == other.diagram;
    }

    void damage() const {
        if (!monitor || !g_pHyprRenderer) return;
        if (zone) g_pHyprRenderer->damageBox(frame);
        if (picker) g_pHyprRenderer->damageBox(Picker(work).panel.expand(6));
    }
};

bool eligible(const Target& t) {
    if (!t || !t->space() || !t->workspace() || t->type() != Layout::TARGET_TYPE_WINDOW) return false;
    auto w = t->window();
    if (!Desktop::View::validMapped(w) || !t->floating() || w->isHidden() || w->onSpecialWorkspace() ||
        w->grouping().group() || (w->m_state & Desktop::View::WINDOW_STATE_PINNED) ||
        Fullscreen::controller()->isFullscreen(w)) return false;
    const auto traits = w->backend().traits();
    return !traits.modal && !traits.overrideRedirect && !w->m_ruleApplicator->keepAspectRatio().valueOrDefault();
}

bool fits(const Target& t, Vector2D size) {
    const auto lo = t->minSize().value_or(Vector2D{});
    const auto hi = t->maxSize().value_or(Vector2D{});
    return size.x >= std::max(1., lo.x) && size.y >= std::max(1., lo.y) &&
           (hi.x <= 0 || size.x <= hi.x) && (hi.y <= 0 || size.y <= hi.y);
}

// Hyprland expects client coordinates for floating windows. Use each
// window's actual decoration footprint, including Omarchy's optional bar.
CBox clientBox(const PHLWINDOW& w, const CBox& frame) {
    const auto e = w->getFullWindowReservedArea();
    return {frame.pos() + e.topLeft, frame.size() - e.topLeft - e.bottomRight};
}

struct Remembered {
    PHLWINDOWREF window;
    Vector2D before, after;
};

class OmaWinSnap {
    std::vector<Remembered> sizes;
    WP<Layout::ITarget> moving;
    UP<SEventLoopDoLaterLock> maximize, refresh;
    bool midDragSuper[2]{};
    Preview preview;
    CConfigValue<Config::IComplexConfigValue> activeBorder{"general:col.active_border"};
    CHyprSignalListener motion, ended, closing, floating, layout, render, key;

    void show(Preview next) {
        if (preview.same(next)) return;
        preview.damage();
        preview = next;
        preview.damage();
    }

    void forget(const PHLWINDOW& w) {
        std::erase_if(sizes, [&](const auto& item){ return !item.window || item.window == w; });
        if (auto t = moving.lock(); !t || t->window() == w) {
            moving.reset();
            show({});
        }
    }

    void restore(const Target& t, Vector2D p) {
        auto it = std::ranges::find_if(sizes, [&](const auto& item){ return item.window == t->window(); });
        if (it == sizes.end()) return;
        const auto saved = *it;
        sizes.erase(it);
        const auto current = t->position();
        // If the user resized the window after snapping, keep that new size.
        if (current.size() != saved.after || !fits(t, saved.before) || current.empty()) return;
        if (Fullscreen::controller()->hasFullscreen(t->workspace()) && !t->window()->isAllowedOverFullscreen()) return;

        auto grab = p - current.pos();
        grab.x = std::clamp(grab.x / current.w, 0., 1.) * saved.before.x;
        // Keep the title bar under the pointer. A Super-drag from inside the
        // client instead keeps the same relative grab point on both axes.
        if (grab.y > 48) grab.y = std::clamp(grab.y / current.h, 0., 1.) * saved.before.y;
        t->damageEntire();
        t->setPositionGlobal(CBox{p - grab, saved.before});
        t->warpPositionSize();
        t->damageEntire();
        // Rebase the compositor's own drag hotspot for all subsequent motion.
        auto& drag = g_layoutManager->dragController();
        if (drag->target() == t) drag->updateDragWindow();
    }

    Preview hit(const Target& t, Vector2D p) const {
        if (!(g_pInputManager->getModsFromAllKBs() & Input::HL_MODIFIER_META)) return {};
        for (const auto& m : State::monitorState()->monitors()) {
            if (!m || !inside(m->logicalBox(), p)) continue;
            if (!m->m_activeWorkspace || m->m_activeSpecialWorkspace || Fullscreen::controller()->hasFullscreen(m)) return {};
            Preview out;
            out.monitor = m;
            out.work = m->logicalBoxMinusReserved().round();
            out.zone = edge(m->logicalBox(), p);
            const Picker picker(out.work);
            out.picker = out.work.w >= 480 && picker.show(p, preview.picker && preview.monitor == m, out.zone == full);
            if (out.picker && out.zone != full) {
                picker.cells([&](int i, Zone zone, CBox cell) {
                    if (inside(cell, p)) {
                        out.zone = zone;
                        out.diagram = i;
                    }
                });
            }
            if (out.zone) {
                out.frame = out.zone->in(out.work);
                if (!fits(t, clientBox(t->window(), out.frame).size())) out.zone.reset();
            }
            return out;
        }
        return {};
    }

    // Hyprland normally ends a mouse drag on *any* key event, before
    // applying the new modifier mask. Keep a mid-drag Super press and its
    // release together. XKB still updates the modifier, including for
    // shortcuts, and no unrelated key is intercepted.
    void onKey(const IKeyboard::SKeyEvent& e, Event::SCallbackInfo& info) {
        const bool super = e.keycode == KEY_LEFTMETA || e.keycode == KEY_RIGHTMETA;
        const bool down = e.state == WL_KEYBOARD_KEY_STATE_PRESSED;
        const int side = e.keycode == KEY_RIGHTMETA;
        if (super && down) midDragSuper[side] = false;
        if (super && !down && midDragSuper[side]) {
            midDragSuper[side] = false;
            info.cancelled = true;
            show({});
            return;
        }
        const auto& drag = g_layoutManager->dragController();
        if (drag->mode() != MBIND_MOVE || drag->draggingTiled()) return;
        const auto t = drag->target();
        if (!eligible(t)) return;
        if (!super) {
            // A keyboard interruption (for instance Escape) isn't a drop.
            moving.reset();
            show({});
            return;
        }
        if (down) {
            midDragSuper[side] = true;
            info.cancelled = true;
            refresh = g_pEventLoopManager->doLaterLock([this] {
                auto active = moving.lock();
                if (eligible(active) && g_layoutManager->dragController()->target() == active)
                    show(hit(active, g_pInputManager->getMouseCoordsInternal()));
            });
            return;
        }

        // Super was already down when the mouse button was pressed. Its
        // release has to reach the normal keybinding and client state.
        // Resume the free move after that release if the button is held.
        const bool exclusive = drag->exclusiveDeviceGrab();
        moving.reset();
        show({});
        g_layoutManager->endDragTarget();
        refresh = g_pEventLoopManager->doLaterLock([weak = WP<Layout::ITarget>{t}, exclusive] {
            auto target = weak.lock();
            if (g_pInputManager->hasHeldButtons() && !g_layoutManager->dragController()->target() && eligible(target))
                g_layoutManager->beginDragTarget(target, MBIND_MOVE, std::nullopt, exclusive);
        });
    }

    void onMove() {
        const auto& drag = g_layoutManager->dragController();
        auto t = drag->target();
        if (drag->mode() != MBIND_MOVE || drag->draggingTiled() || !eligible(t)) {
            moving.reset();
            show({});
            return;
        }
        const auto p = g_pInputManager->getMouseCoordsInternal();
        if (moving != t) {
            moving = t;
            restore(t, p);
        }
        if (drag->target() == t) show(hit(t, p));
    }

    void onEnd() {
        const auto t = moving.lock();
        moving.reset();
        const auto drop = eligible(t) ? hit(t, g_pInputManager->getMouseCoordsInternal()) : Preview{};
        show({});
        const auto m = drop.monitor.lock();
        if (!drop.zone || !m) return;

        // Normal dragging switches outputs at the *window center*. A snap
        // instead always belongs to the output under the pointer.
        const auto destination = m->m_activeWorkspace->space();
        if (!destination) return;
        if (t->space() != destination) t->assignToSpace(destination);
        if (!eligible(t) || t->space() != destination) return;
        const auto w = t->window();
        const auto box = clientBox(w, drop.frame);
        if (!fits(t, box.size())) return;
        // The drag controller focused the output under the window center
        // before our drop. Keep focus with the window on shared edges.
        if (Desktop::focusState()->monitor() != m)
            Desktop::focusState()->fullWindowFocus(w, Desktop::FOCUS_REASON_DESKTOP_STATE_CHANGE);
        const auto original = t->position();
        if (drop.zone == full) {
            // Save an on-screen restore position before native maximize.
            auto pos = original.pos();
            pos.x = std::clamp(pos.x, box.x, box.x + std::max(0., box.w - original.w));
            pos.y = std::clamp(pos.y, box.y, box.y + std::max(0., box.h - original.h));
            g_layoutManager->setTargetGeom({pos, original.size()}, t);
            // Omarchy's title bar finishes clamping the floating position
            // after the ended signal. Let it finish before saving maximize
            // state or the full monitor size can become the restore size.
            maximize = g_pEventLoopManager->doLaterLock([weak = WP<Layout::ITarget>{t}, monitor = drop.monitor] {
                auto target = weak.lock();
                auto output = monitor.lock();
                if (!output || !eligible(target) || target->workspace() != output->m_activeWorkspace ||
                    g_layoutManager->dragController()->target() || Fullscreen::controller()->hasFullscreen(output)) return;
                Fullscreen::controller()->setFullscreenMode(target->window(), Fullscreen::FSMODE_MAXIMIZED);
            });
        } else {
            g_layoutManager->setTargetGeom(box, t);
            sizes.push_back({w, original.size(), t->position().size()});
        }
    }

    void draw(const Event::SRenderStageEvent& event) {
        if (event.stage != RENDER_POST_WINDOWS || !event.context || !event.monitor ||
            preview.monitor != event.monitor || (!preview.zone && !preview.picker) || !moving) return;

        const auto m = event.monitor;
        auto& ctx = event.context->get();
        const auto& colors = static_cast<Config::CGradientValueData*>(activeBorder.ptr())->m_colors;
        const CHyprColor accent = colors.empty() ? CHyprColor{0xff7aa2f7} : colors.front();
        auto rect = [&](CBox area, CHyprColor color, int radius) {
            CRectPassElement::SRectData data{};
            data.box = area.translate(-m->m_position).scale(m->m_scale).round();
            data.color = color;
            data.round = std::round(radius * m->m_scale);
            Render::IHyprRenderer::addPassElement(ctx, makeUnique<CRectPassElement>(data));
        };
        if (preview.zone) {
            auto frame = preview.frame.copy().expand(-7);
            rect(frame, accent.modifyA(.21F), 9);
            CBorderPassElement::SBorderData line{};
            line.box = frame.translate(-m->m_position).scale(m->m_scale).round();
            line.grad1 = Config::CGradientValueData{accent.modifyA(.96F)};
            line.round = std::round(9 * m->m_scale);
            line.borderSize = 2;
            Render::IHyprRenderer::addPassElement(ctx, makeUnique<CBorderPassElement>(line));
        }
        if (preview.picker) {
            const Picker picker(preview.work);
            rect(picker.panel.copy().translate({0,2}).expand(3), CHyprColor{0x40000000}, 16);
            rect(picker.panel, CHyprColor{0xff505768}, 13);
            rect(picker.panel.copy().expand(-1), CHyprColor{0xff191e2b}, 12);
            picker.cells([&](int i, Zone zone, CBox cell) {
                const bool selected = preview.diagram == i && preview.zone == zone;
                rect(cell.expand(-1.5), selected ? accent : CHyprColor{0xff626e85}, 4);
                if (!selected) rect(cell.expand(-1), CHyprColor{0xff323d51}, 3);
            });
        }
    }

  public:
    OmaWinSnap() {
        auto& drag = g_layoutManager->dragController()->m_events;
        auto& bus = Event::bus()->m_events;
        key = bus.input.keyboard.key.listen([this](const IKeyboard::SKeyEvent& e, Event::SCallbackInfo& info){ onKey(e, info); });
        motion = drag.motion.listen([this]{ onMove(); });
        ended = drag.ended.listen([this]{ onEnd(); });
        closing = bus.window.close.listen([this](PHLWINDOW w){ forget(w); });
        floating = bus.window.floating.listen([this](PHLWINDOW w){ forget(w); });
        layout = bus.monitor.layoutChanged.listen([this]{ show({}); });
        render = bus.render.stage.listen([this](const Event::SRenderStageEvent& event){ draw(event); });
    }
    void clear() { show({}); }
};

std::unique_ptr<OmaWinSnap> plugin;
}

APICALL EXPORT std::string PLUGIN_API_VERSION() { return HYPRLAND_API_VERSION; }
APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE) {
    if (std::string_view(__hyprland_api_get_hash()) != __hyprland_api_get_client_hash())
        throw std::runtime_error("OmaWinSnap needs a rebuild for this Hyprland version");
    plugin = std::make_unique<OmaWinSnap>();
    return {"OmaWinSnap", "Snap floating windows to edges, corners and layouts", "Local", "1.0"};
}
APICALL EXPORT void PLUGIN_EXIT() {
    if (plugin) plugin->clear();
    plugin.reset();
}
