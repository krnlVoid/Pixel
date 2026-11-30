#pragma once

// ---------------------------------------------------------------------------
// BIND
//
// A small attachment graph in the spirit of Unreal/Unity components. Any
// object with a lifetime token can be attached to any other such object.
// Attached children are drawn by their parent (inside the parent's transform
// and opacity), can be re-ordered with zOrder, and expire automatically when
// either side is destroyed. The legacy Frame::content slots keep working.
// ---------------------------------------------------------------------------

#include "../include/Dezimal.hpp"
#include "geometry_scale.hpp"
#include "lifetime.hpp"
#include "transformed.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <memory>
#include <mutex>
#include <type_traits>
#include <utility>
#include <vector>

namespace Pixel {

namespace OBJ { struct Shape; class Text; int textMeasuredWidth(const void*); }
namespace UI  { struct Button; struct Frame; struct Window; }

namespace Bind {

// Default for callers that do not carry a render scale. Window::ResizeScale
// implements the same interface, so both share one drawing path.
struct NoScale {
    bool active() const { return false; }
    int positionX(int value) const { return value; }
    int positionY(int value) const { return value; }
    unsigned int dimensionX(unsigned int value) const { return value; }
    unsigned int dimensionY(unsigned int value) const { return value; }
    Dezimal decimalX(const Dezimal& value) const { return value; }
    Dezimal decimalY(const Dezimal& value) const { return value; }
};

enum class Kind {
    text,
    button,
    shape,
    frame
};

// Local placement relative to the parent's bounds. anchorX/Y = 0..1 select a
// point in the parent; offsetX/Y are pixels. With followPosition = false the
// child keeps its own coordinates and only inherits transform/opacity.
struct Placement {
    Dezimal anchorX = Dezimal("0.5");
    Dezimal anchorY = Dezimal("0.5");
    Dezimal offsetX = 0;
    Dezimal offsetY = 0;
    Dezimal rotation = 0;      // extra local rotation in degrees
    Dezimal scaleX = 1;
    Dezimal scaleY = 1;
    Dezimal opacity = 1;       // multiplier, 0..1
    int zOrder = 0;
    bool followPosition = true;
    bool followOpacity = true;

    // Optional: derive the child's size from the parent instead of keeping
    // the child's own size. sizeX/sizeY are fractions of the parent bounds.
    bool followSize = false;
    Dezimal sizeX = 1;
    Dezimal sizeY = 1;
};

struct Bounds {
    Dezimal x = 0;
    Dezimal y = 0;
    Dezimal width = 0;
    Dezimal height = 0;
};

inline bool sameBounds(const Bounds& a, const Bounds& b) {
    return a.x == b.x && a.y == b.y &&
           a.width == b.width && a.height == b.height;
}

// Retained-mode hint. Window::render() includes this counter in its scene
// revision, so graph changes that move children invalidate the cached raster
// without forcing a redraw on every unchanged frame.
inline std::uint64_t& geometryRevisionRef() {
    static std::uint64_t value = 0;
    return value;
}

inline std::uint64_t geometryRevision() {
    return geometryRevisionRef();
}

inline void noteGeometryChange() {
    ++geometryRevisionRef();
}

using BoundsFn = Bounds (*)(const void*);

// Instantiated by attach() while both types are complete, so no eager member
// lookup on forward-declared classes is needed here.
template <typename T>
Bounds readBounds(const void* object) {
    const T* typed = static_cast<const T*>(object);

    if constexpr (std::is_same_v<T, OBJ::Shape>) {
        return {
            typed->bounds.x, typed->bounds.y,
            typed->bounds.width, typed->bounds.height
        };
    } else if constexpr (std::is_same_v<T, UI::Frame>) {
        return {
            typed->geometry.x, typed->geometry.y,
            typed->geometry.width, typed->geometry.height
        };
    } else if constexpr (std::is_same_v<T, UI::Button>) {
        return {
            typed->geometry.x, typed->geometry.y,
            typed->geometry.width, typed->geometry.height
        };
    } else if constexpr (std::is_same_v<T, OBJ::Text>) {
        // Use the real font metrics: a per-character estimate biases the
        // anchor by half the error and that bias grows with resize scaling.
        int measuredWidth = OBJ::textMeasuredWidth(object);
        const Dezimal width = Dezimal(std::max(0, measuredWidth));
        return {
            typed->geometry.x, typed->geometry.y, width,
            Dezimal(typed->style.size)
        };
    } else {
        // Unknown host types still expose a rectangle in one of the common
        // data groups. Use it instead of collapsing the attachment to a
        // zero-size bounds object.
        if constexpr (requires { typed->bounds.width; }) {
            return {
                typed->bounds.x, typed->bounds.y,
                typed->bounds.width, typed->bounds.height
            };
        } else if constexpr (requires { typed->geometry.width; }) {
            return {
                typed->geometry.x, typed->geometry.y,
                typed->geometry.width, typed->geometry.height
            };
        } else if constexpr (requires { typed->width; }) {
            return {0, 0, typed->width, typed->height};
        } else {
            return {};
        }
    }
}

// Opacity lives in different places: Text carries it in the colour's alpha
// byte, everything else has an `opacity` member.
template <typename T>
Dezimal readOpacity(const void* object) {
    const T* typed = static_cast<const T*>(object);

    if constexpr (std::is_same_v<T, OBJ::Text>) {
        const std::uint32_t alpha =
            (typed->style.color >> 24) & 0xFFu;
        return Dezimal(alpha == 0 ? 255u : alpha) / 255;
    } else {
        return typed->motion.opacity;
    }
}

using OpacityFn = Dezimal (*)(const void*);

struct Edge;
using SyncFn = void (*)(const Edge&);

struct Edge {
    void* parent = nullptr;
    void* child = nullptr;
    std::weak_ptr<const char> parentToken;
    std::weak_ptr<const char> childToken;
    Kind childKind = Kind::shape;
    BoundsFn parentBounds = nullptr;
    BoundsFn childBounds = nullptr;
    OpacityFn childOpacity = nullptr;
    SyncFn syncFn = nullptr;
    Placement placement;

    // Captured when the edge is created so repeated syncs never multiply the
    // placement opacity into the child again.
    Dezimal baseOpacity = 1;
};

template <typename Child>
OpacityFn opacityFn() {
    return &readOpacity<Child>;
}

// Only declared here; instantiated in attach(), where Child is complete.
template <typename Child>
void syncEdgeFor(const Edge& edge);

inline std::vector<Edge>& registry() {
    static std::vector<Edge> edges;
    return edges;
}

inline std::mutex& registryMutex() {
    static std::mutex mutex;
    return mutex;
}

// Propagates host bounds/transform state into every attached child. Defined
// below once the typed geometry helpers are available.
inline void sync();

template <typename T>
Kind kindOf() {
    if constexpr (std::is_same_v<T, OBJ::Text>)
        return Kind::text;
    else if constexpr (std::is_same_v<T, UI::Button>)
        return Kind::button;
    else if constexpr (std::is_same_v<T, UI::Frame>)
        return Kind::frame;
    else
        return Kind::shape;
}

template <typename T>
std::weak_ptr<const char> tokenOf(T& object) {
    if constexpr (std::is_base_of_v<LifetimeToken, T>)
        return object.lifetime();

    return {};
}

inline void prune() {
    std::lock_guard<std::mutex> lock(registryMutex());

    auto& edges = registry();
    edges.erase(
        std::remove_if(
            edges.begin(), edges.end(),
            [](const Edge& edge) {
                return edge.parentToken.expired() ||
                       edge.childToken.expired();
            }
        ),
        edges.end()
    );
}

// True when `ancestor` is reachable by walking up from `node`. The caller
// must hold registryMutex(); attach() uses this to reject attachment cycles.
inline bool isAncestor(const void* ancestor, const void* node) {
    const void* current = node;

    for (std::size_t guard = 0; guard < registry().size(); ++guard) {
        const Edge* found = nullptr;

        for (const Edge& edge : registry()) {
            if (edge.child == current && !edge.childToken.expired()) {
                found = &edge;
                break;
            }
        }

        if (!found)
            return false;

        if (found->parent == ancestor)
            return true;

        current = found->parent;
    }

    return false;
}

inline void detachImpl(const void* parent, const void* child) {
    auto& edges = registry();
    edges.erase(
        std::remove_if(
            edges.begin(), edges.end(),
            [parent, child](const Edge& edge) {
                return (!parent || edge.parent == parent) &&
                       (!child || edge.child == child);
            }
        ),
        edges.end()
    );
}

template <typename Parent, typename Child>
bool attach(Parent& parent, Child& child, Placement placement = {}) {
    static_assert(
        std::is_base_of_v<LifetimeToken, Parent> &&
        std::is_base_of_v<LifetimeToken, Child>,
        "Pixel::Bind::attach() requires LifetimeToken objects"
    );

    void* const parentAddress = static_cast<void*>(&parent);
    void* const childAddress = static_cast<void*>(&child);

    if (parentAddress == childAddress)
        return false;

    {
        std::lock_guard<std::mutex> lock(registryMutex());

        // A cycle would make sync() order undefined and leave both objects
        // fighting over each other's geometry.
        if (isAncestor(childAddress, parentAddress))
            return false;

        // Re-attaching the same pair keeps the authored opacity instead of
        // treating the already-scaled value as the new base.
        Dezimal baseOpacity;
        bool haveBaseOpacity = false;
        for (const Edge& existing : registry()) {
            if (existing.parent == parentAddress &&
                existing.child == childAddress) {
                baseOpacity = existing.baseOpacity;
                haveBaseOpacity = true;
                break;
            }
        }

        // One edge per parent/child pair; re-attaching updates the placement.
        detachImpl(parentAddress, childAddress);

        Edge edge;
        edge.parent = parentAddress;
        edge.child = childAddress;
        edge.parentToken = tokenOf(parent);
        edge.childToken = tokenOf(child);
        edge.childKind = kindOf<Child>();
        edge.parentBounds = &readBounds<Parent>;
        edge.childBounds = &readBounds<Child>;
        edge.childOpacity = opacityFn<Child>();
        edge.syncFn = &syncEdgeFor<Child>;
        edge.baseOpacity = haveBaseOpacity
            ? baseOpacity
            : edge.childOpacity(childAddress);
        edge.placement = std::move(placement);

        registry().push_back(std::move(edge));
    }

    // Apply the new relationship immediately so reading a child's position
    // after attach() already returns its host-relative placement.
    sync();
    return true;
}

template <typename Parent, typename Child>
bool detach(Parent& parent, Child& child) {
    std::lock_guard<std::mutex> lock(registryMutex());
    const auto before = registry().size();
    detachImpl(&parent, &child);
    return registry().size() != before;
}

template <typename Child>
bool detach(Child& child) {
    std::lock_guard<std::mutex> lock(registryMutex());
    const auto before = registry().size();
    detachImpl(nullptr, &child);
    return registry().size() != before;
}

inline bool hasParent(const void* address) {
    std::lock_guard<std::mutex> lock(registryMutex());

    return std::any_of(
        registry().begin(), registry().end(),
        [address](const Edge& edge) {
            return edge.child == address &&
                   !edge.childToken.expired();
        }
    );
}

template <typename Child>
bool hasParent(const Child& child) {
    return hasParent(static_cast<const void*>(&child));
}

template <typename Parent>
std::size_t childCount(const Parent& parent) {
    std::lock_guard<std::mutex> lock(registryMutex());

    const void* address = &parent;
    return std::count_if(
        registry().begin(), registry().end(),
        [address](const Edge& edge) {
            return edge.parent == address &&
                   !edge.parentToken.expired() &&
                   !edge.childToken.expired();
        }
    );
}

// --------------------------------------------------------------------------
// Drawing
// --------------------------------------------------------------------------

template <typename T>
void setPosition(T* child, int x, int y) {
    if constexpr (std::is_same_v<T, OBJ::Text>) {
        child->geometry.x = x;
        child->geometry.y = y;
    } else if constexpr (std::is_same_v<T, OBJ::Shape>) {
        child->bounds.x = static_cast<unsigned int>(std::max(0, x));
        child->bounds.y = static_cast<unsigned int>(std::max(0, y));
    } else {
        child->geometry.x = x;
        child->geometry.y = y;
    }
}

// --------------------------------------------------------------------------
// Persistent propagation
// --------------------------------------------------------------------------

inline unsigned int clampedSize(const Dezimal& value) {
    const auto rounded = std::llround(value.toDouble());
    return static_cast<unsigned int>(std::clamp<long long>(
        rounded, 0, std::numeric_limits<unsigned int>::max()
    ));
}

template <typename T>
void setSize(T* child, const Dezimal& width, const Dezimal& height) {
    if constexpr (std::is_same_v<T, OBJ::Text>) {
        // Text has no rectangle; its font size is the meaningful dimension.
        child->style.size = std::max(1u, clampedSize(height));
    } else if constexpr (std::is_same_v<T, OBJ::Shape>) {
        child->bounds.width = clampedSize(width);
        child->bounds.height = clampedSize(height);
    } else {
        child->geometry.width = clampedSize(width);
        child->geometry.height = clampedSize(height);
    }
}

template <typename T>
void writeOpacity(T* child, const Dezimal& value) {
    const Dezimal clamped = clamp(value, 0, 1);

    if constexpr (std::is_same_v<T, OBJ::Text>) {
        const std::uint32_t alpha = (clamped * 255).toUnsigned() & 0xFFu;
        child->style.color =
            (alpha << 24) | (child->style.color & 0x00FFFFFFu);
    } else {
        child->motion.opacity = clamped;
    }
}

template <typename T>
void syncChild(
    void* child,
    const Bounds& parentBounds,
    const Placement& placement,
    const Dezimal& baseOpacity
) {
    if (!child)
        return;

    T* typed = static_cast<T*>(child);
    const Bounds current = readBounds<T>(child);
    const Dezimal opacityBefore =
        placement.followOpacity ? readOpacity<T>(child) : Dezimal(0);

    Dezimal targetWidth = current.width;
    Dezimal targetHeight = current.height;

    if (placement.followSize) {
        targetWidth = parentBounds.width * placement.sizeX;
        targetHeight = parentBounds.height * placement.sizeY;
        setSize(typed, targetWidth, targetHeight);
    }

    if (placement.followPosition) {
        const int x = (
            parentBounds.x +
            (parentBounds.width - targetWidth) * placement.anchorX +
            placement.offsetX
        ).toInt();
        const int y = (
            parentBounds.y +
            (parentBounds.height - targetHeight) * placement.anchorY +
            placement.offsetY
        ).toInt();
        setPosition(typed, x, y);
    }

    if (placement.followOpacity)
        writeOpacity(typed, baseOpacity * placement.opacity);

    bool changed = false;
    if (placement.followSize || placement.followPosition)
        changed = !sameBounds(current, readBounds<T>(child));
    if (placement.followOpacity)
        changed = changed || readOpacity<T>(child) != opacityBefore;
    if (changed)
        noteGeometryChange();
}

template <typename Child>
void syncEdgeFor(const Edge& edge) {
    if (!edge.parent || !edge.child ||
        edge.parentToken.expired() || edge.childToken.expired() ||
        !edge.parentBounds)
        return;

    syncChild<Child>(
        edge.child,
        edge.parentBounds(edge.parent),
        edge.placement,
        edge.baseOpacity
    );
}

inline bool& syncInProgress() {
    static thread_local bool value = false;
    return value;
}

struct SyncGuard {
    bool& flag;

    explicit SyncGuard(bool& value) : flag(value) { flag = true; }
    ~SyncGuard() { flag = false; }

    SyncGuard(const SyncGuard&) = delete;
    SyncGuard& operator=(const SyncGuard&) = delete;
};

// Walks the graph from root hosts to nested children so a grandchild sees
// the already-updated bounds of its parent in the same pass.
inline void sync() {
    if (syncInProgress())
        return;

    SyncGuard guard(syncInProgress());
    prune();

    std::vector<std::size_t> order;
    {
        std::lock_guard<std::mutex> lock(registryMutex());
        order.reserve(registry().size());

        for (std::size_t i = 0; i < registry().size(); ++i) {
            const Edge& edge = registry()[i];
            if (!edge.parentToken.expired() && !edge.childToken.expired())
                order.push_back(i);
        }

        const auto depthOf = [](const void* address) {
            std::size_t depth = 0;
            const void* current = address;

            for (std::size_t guard = 0; guard < registry().size(); ++guard) {
                const Edge* found = nullptr;

                for (const Edge& edge : registry()) {
                    if (edge.child == current &&
                        !edge.childToken.expired()) {
                        found = &edge;
                        break;
                    }
                }

                if (!found)
                    break;

                ++depth;
                current = found->parent;
                if (current == address)
                    break;
            }

            return depth;
        };

        std::stable_sort(
            order.begin(), order.end(),
            [&](std::size_t a, std::size_t b) {
                return depthOf(registry()[a].child) <
                       depthOf(registry()[b].child);
            }
        );
    }

    for (std::size_t index : order) {
        Edge copy;
        {
            std::lock_guard<std::mutex> lock(registryMutex());
            if (index >= registry().size())
                continue;
            copy = registry()[index];
        }
        if (copy.syncFn)
            copy.syncFn(copy);
    }
}

template <typename Target>
struct IsTransformedTarget : std::false_type {};

template <typename Target>
struct IsTransformedTarget<Pixel::TransformedTarget<Target>>
    : std::true_type {};

template <typename Target, typename Child, typename Scale = NoScale>
void drawChildImpl(Target& target, Child* child, const Scale& scale = Scale{}) {
    if constexpr (std::is_same_v<Child, OBJ::Text>) {
        // Text::draw owns the geometry guard; pass the scale once so the
        // temporary position/font-size change is not applied twice.
        child->draw(target, scale);
    } else if constexpr (requires(Child* c) {
        c->geometry.polygon;
        c->geometry.bodyCorner;
    }) {
        // Unqualified calls let ADL find OBJ::polygon/rectangle at
        // instantiation time, when the shape header is complete.
        Pixel::Detail::ShapeGeometryGuard guard(*child, scale);
        if (child->geometry.polygon.size() >= 3)
            polygon(target, *child);
        else
            rectangle(target, *child);
    } else if constexpr (std::is_same_v<Child, UI::Frame>) {
        if constexpr (std::is_same_v<Target, UI::Window>)
            child->drawScaled(target, scale);
        else
            child->drawContent(target, scale);
    } else if constexpr (std::is_same_v<Child, UI::Button>) {
        if constexpr (std::is_same_v<Target, UI::Window>)
            child->drawScaled(target, scale);
        else
            child->drawImpl(target, scale);
    } else if constexpr (
        std::is_same_v<Target, UI::Window> &&
        requires(Child* c, Target& t) { c->draw(t); }
    ) {
        // Fallback for custom hosts such as ShellView.
        child->draw(target);
    } else if constexpr (
        requires(Child* c, Target& t) { c->drawContent(t); }
    ) {
        child->drawContent(target);
    }
}

template <typename Target, typename Child, typename Scale = NoScale>
void drawChild(
    Target& target,
    Child* child,
    const Placement& placement,
    const Bounds& childBounds,
    const Scale& scale = Scale{}
) {
    // Geometry and opacity are persistent state written by sync(). Drawing
    // only adds the placement's local rotation/scale around the synced centre.
    Pixel::Transform local;
    local.rotation.z = placement.rotation;
    local.scale.x = placement.scaleX;
    local.scale.y = placement.scaleY;
    local.opacity = 1;
    local.pivotX =
        scale.decimalX(childBounds.x) +
        scale.decimalX(childBounds.width) / 2;
    local.pivotY =
        scale.decimalY(childBounds.y) +
        scale.decimalY(childBounds.height) / 2;

    // A parent transform is already reflected in `target`. Instantiating a
    // second adapter there would nest TransformedTarget types forever, so
    // nested children inherit the parent transform directly.
    if constexpr (IsTransformedTarget<Target>::value) {
        drawChildImpl(target, child, scale);
    } else if (local.active()) {
        Pixel::TransformedTarget<Target> adapted(target, local);
        drawChildImpl(adapted, child, scale);
    } else {
        drawChildImpl(target, child, scale);
    }
}

template <typename Target, typename Scale = NoScale>
void drawEdge(Target& target, const Edge& edge, const Scale& scale = Scale{}) {
    const Bounds childBounds = edge.childBounds(edge.child);

    switch (edge.childKind) {
        case Kind::text:
            drawChild(
                target,
                static_cast<OBJ::Text*>(edge.child),
                edge.placement, childBounds, scale
            );
            break;

        case Kind::button:
            drawChild(
                target,
                static_cast<UI::Button*>(edge.child),
                edge.placement, childBounds, scale
            );
            break;

        case Kind::frame:
            drawChild(
                target,
                static_cast<UI::Frame*>(edge.child),
                edge.placement, childBounds, scale
            );
            break;

        case Kind::shape:
        default:
            drawChild(
                target,
                static_cast<OBJ::Shape*>(edge.child),
                edge.placement, childBounds, scale
            );
            break;
    }
}

inline int& drawDepth() {
    static thread_local int value = 0;
    return value;
}

struct DrawGuard {
    int& depth;

    explicit DrawGuard(int& value) : depth(value) { ++depth; }
    ~DrawGuard() { --depth; }

    DrawGuard(const DrawGuard&) = delete;
    DrawGuard& operator=(const DrawGuard&) = delete;
};

// Draw all children of `parent`, sorted by zOrder. Optional exclusions keep
// Frame's legacy content slots from being drawn twice. An unscaled outermost
// call refreshes the attachment graph; scaled callers sync before installing
// their geometry guards so children are not scaled twice.
template <typename Target, typename Parent, typename Scale = NoScale>
void drawChildren(
    Target& target,
    const Parent& parent,
    std::initializer_list<const void*> exclude = {},
    const Scale& scale = Scale{}
) {
    // A scaled draw temporarily mutates host geometry through guards. Syncing
    // here would read those scaled bounds as if they were authored values and
    // then scale the child again. The outer draw entry point syncs before the
    // guards are installed, so scaled passes only render the synced state.
    if (drawDepth() == 0 && !scale.active())
        sync();

    DrawGuard guard(drawDepth());

    const void* parentAddress = &parent;
    std::vector<const Edge*> ordered;

    {
        std::lock_guard<std::mutex> lock(registryMutex());
        for (const Edge& edge : registry()) {
            if (edge.parent != parentAddress ||
                edge.parentToken.expired() ||
                edge.childToken.expired())
                continue;

            if (std::find(exclude.begin(), exclude.end(), edge.child) !=
                exclude.end())
                continue;

            ordered.push_back(&edge);
        }
    }

    std::stable_sort(
        ordered.begin(), ordered.end(),
        [](const Edge* a, const Edge* b) {
            return a->placement.zOrder < b->placement.zOrder;
        }
    );

    for (const Edge* edge : ordered)
        drawEdge(target, *edge, scale);
}

} // namespace Bind

// --------------------------------------------------------------------------
// Convenience base: parent.attach(child, placement)
// --------------------------------------------------------------------------

template <typename Self>
struct Bindable {
    template <typename Child>
    bool attach(Child& child, Bind::Placement placement = {}) {
        return Bind::attach(static_cast<Self&>(*this), child,
                            std::move(placement));
    }

    template <typename Child>
    bool detach(Child& child) {
        return Bind::detach(static_cast<Self&>(*this), child);
    }

    template <typename Target, typename Scale = Bind::NoScale>
    void drawAttached(
        Target& target,
        std::initializer_list<const void*> exclude = {},
        const Scale& scale = Scale{}
    ) const {
        Bind::drawChildren(
            target, static_cast<const Self&>(*this), exclude, scale
        );
    }

    std::size_t attachedCount() const {
        return Bind::childCount(static_cast<const Self&>(*this));
    }

    bool isAttached() const {
        return Bind::hasParent(static_cast<const Self&>(*this));
    }
};

} // namespace Pixel
