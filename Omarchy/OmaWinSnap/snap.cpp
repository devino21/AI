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
#include <hyprland/src/config/shared/actions/ConfigActions.hpp>
#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>
#include <linux/input-event-codes.h>
#include <lua.hpp>
#include "moves.hpp"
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

bool maximized(const PHLWINDOW& w) {
    return Fullscreen::controller()->getFullscreenModes(w).internal == Fullscreen::FSMODE_MAXIMIZED;
}

bool eligible(const Target& t, bool allowMaximized = false) {
    if (!t || !t->space() || !t->workspace() || t->type() != Layout::TARGET_TYPE_WINDOW) return false;
    auto w = t->window();
    if (!Desktop::View::validMapped(w) || !t->floating() || w->isHidden() || w->onSpecialWorkspace() ||
        w->grouping().group() || (w->m_state & Desktop::View::WINDOW_STATE_PINNED) ||
        (Fullscreen::controller()->isFullscreen(w) && !(allowMaximized && maximized(w)))) return false;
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

// Everything a window can fill on a screen, in client coordinates.
CBox room(const PHLWINDOW& w, const PHLMONITOR& m) {
    return clientBox(w, m->logicalBoxMinusReserved().round());
}

bool near(const CBox& a, const CBox& b) {
    return std::abs(a.x - b.x) <= 2 && std::abs(a.y - b.y) <= 2 && std::abs(a.w - b.w) <= 2 && std::abs(a.h - b.h) <= 2;
}

// A snapped window: where it was before, on a screen with that much room, and
// the box it was given.
struct Remembered {
    PHLWINDOWREF window;
    CBox before, room, after;
    Zone zone;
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

    // Snapping a snapped window again keeps its original size and place.
    void remember(const Target& t, Zone zone, CBox before, CBox space) {
        const auto w = t->window();
        std::erase_if(sizes, [&](const auto& item){ return !item.window || item.window == w; });
        sizes.push_back({w, before, space, t->position(), zone});
    }

    // What the window looked like before it was snapped, unless it has been
    // resized since.
    std::optional<Remembered> snapped(const Target& t) const {
        auto it = std::ranges::find_if(sizes, [&](const auto& item){ return item.window == t->window(); });
        if (it == sizes.end() || it->after.size() != t->position().size()) return {};
        return *it;
    }

    void restore(const Target& t, Vector2D p) {
        auto it = std::ranges::find_if(sizes, [&](const auto& item){ return item.window == t->window(); });
        if (it == sizes.end()) return;
        const auto saved = *it;
        sizes.erase(it);
        const auto current = t->position();
        const auto before = saved.before.size();
        // If the user resized the window after snapping, keep that new size.
        if (current.size() != saved.after.size() || !fits(t, before) || current.empty()) return;
        if (Fullscreen::controller()->hasFullscreen(t->workspace()) && !t->window()->isAllowedOverFullscreen()) return;

        auto grab = p - current.pos();
        grab.x = std::clamp(grab.x / current.w, 0., 1.) * before.x;
        // Keep the title bar under the pointer. A Super-drag from inside the
        // client instead keeps the same relative grab point on both axes.
        if (grab.y > 48) grab.y = std::clamp(grab.y / current.h, 0., 1.) * before.y;
        t->damageEntire();
        t->setPositionGlobal(CBox{p - grab, before});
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
            remember(t, *drop.zone, original, room(w, m));
        }
    }

    // Recognize a snapped window by where it is, so a mouse snap, a snap from
    // before a reload and an app that opened in one half all count.
    std::optional<Zone> zoneOf(const Target& t, const PHLMONITOR& m) const {
        const auto box = t->position();
        if (const auto saved = snapped(t); saved && near(saved->after, box)) return saved->zone;
        const auto work = m->logicalBoxMinusReserved().round();
        for (const Zone zone : {left, right, tl, tr, bl, br, full})
            if (near(clientBox(t->window(), zone.in(work)), box)) return zone;
        return {};
    }

    // A screen showing a fullscreen app or a scratchpad is passed over.
    PHLMONITOR beside(const PHLMONITOR& from, Direction dir, Vector2D center) const {
        std::vector<PHLMONITOR> monitors{from};
        std::vector<CBox> boxes{from->logicalBox()};
        for (const auto& m : State::monitorState()->monitors()) {
            if (!m || m == from || !m->m_activeWorkspace || m->m_activeSpecialWorkspace ||
                Fullscreen::controller()->hasFullscreen(m)) continue;
            monitors.push_back(m);
            boxes.push_back(m->logicalBox());
        }
        return monitors[nextScreen(boxes, 0, dir, center)];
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

    // An arrow key. Returns false for a window this plugin leaves alone, such
    // as a tiled one, so the key can do something else there.
    bool press(Direction dir) {
        const auto w = Desktop::focusState()->window();
        if (!Desktop::View::validMapped(w)) return false;
        const Target t = w->layoutTarget();
        const auto from = w->m_monitor.lock();
        if (!from || !eligible(t, true)) return false;
        if (g_layoutManager->dragController()->target()) return true;

        const bool wasMaximized = maximized(w);
        const auto place = wasMaximized ? std::nullopt : zoneOf(t, from);
        const bool big = wasMaximized || place == full;
        const Placement was{big, big ? std::nullopt : place};
        auto next = step(was, dir);
        // A window too limited in size to maximize skips that step.
        if (next.to.maximized && !big && !fits(t, room(w, from).size())) next = {was, true};
        const auto to = next.cross ? beside(from, dir, t->position().middle()) : from;
        if (to == from && next.to == was) return true;

        // Without the maximized state the window has its own box again. That
        // may be a snap from before it was maximized.
        if (wasMaximized) Fullscreen::controller()->setFullscreenMode(w, Fullscreen::FSMODE_NONE);
        const auto lo = t->minSize().value_or(Vector2D{}), hi = t->maxSize().value_or(Vector2D{});
        const auto current = t->position(), here = room(w, from);
        const auto zone = zoneOf(t, from);
        CBox before = current, space = here;
        if (const auto saved = snapped(t)) {
            before = saved->before;
            space = saved->room;
        } else if (zone) {
            // Already in place when we first saw it. Give it a size of its own.
            const Vector2D size = here.size() * .6;
            before = settle(full, {here.pos() + (here.size() - size) / 2, size}, here, lo, hi);
        }

        if (to != from) {
            const auto moved = Config::Actions::moveToWorkspace(to->m_activeWorkspace, false, w);
            if (!moved || w->m_monitor != to || !eligible(t)) return true;
        }
        // Hyprland keeps one maximized window per workspace and shrinks the
        // last one for the next. Fill the screen instead and leave it be.
        const bool fill = next.to.maximized && Fullscreen::controller()->hasFullscreen(to->m_activeWorkspace);
        if (fill || !next.to.maximized || to != from) {
            const auto there = room(w, to);
            if (const auto target = fill ? std::optional{full} : next.to.maximized ? zone : next.to.zone) {
                const auto work = to->logicalBoxMinusReserved().round();
                g_layoutManager->setTargetGeom(settle(*target, clientBox(w, target->in(work)), there, lo, hi), t);
                remember(t, *target, before, space);
            } else {
                g_layoutManager->setTargetGeom(zone ? carry(before, space, there, lo) : carry(current, here, there, lo), t);
                forget(w);
            }
        }
        if (next.to.maximized && !fill) Fullscreen::controller()->setFullscreenMode(w, Fullscreen::FSMODE_MAXIMIZED);

        // Raising a window can hand the focus to whatever is under the pointer.
        // The next press is meant for this window, so focus it last.
        (void)Config::Actions::alterZOrder("top", w);
        if (Desktop::focusState()->window() != w)
            Desktop::focusState()->fullWindowFocus(w, Desktop::FOCUS_REASON_KEYBIND);
        // Hyprland's own setting decides whether the pointer comes along.
        if (!inside(t->position(), g_pInputManager->getMouseCoordsInternal())) w->warpCursor();
        return true;
    }
};

std::unique_ptr<OmaWinSnap> plugin;

// hl.plugin.omawinsnap.move("left") from Lua. True if a window took the key.
int luaMove(lua_State* L) {
    const char* name = lua_tostring(L, 1);
    const auto dir = direction(name ? name : "");
    lua_pushboolean(L, plugin && dir && plugin->press(*dir));
    return 1;
}
}

APICALL EXPORT std::string PLUGIN_API_VERSION() { return HYPRLAND_API_VERSION; }
APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    if (std::string_view(__hyprland_api_get_hash()) != __hyprland_api_get_client_hash())
        throw std::runtime_error("OmaWinSnap needs a rebuild for this Hyprland version");
    plugin = std::make_unique<OmaWinSnap>();
    HyprlandAPI::addLuaFunction(handle, "omawinsnap", "move", luaMove);
    return {"OmaWinSnap", "Snap floating windows with the mouse or the arrow keys", "Local", "2.0"};
}
APICALL EXPORT void PLUGIN_EXIT() {
    if (plugin) plugin->clear();
    plugin.reset();
}
