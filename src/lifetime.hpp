#pragma once

// include
#include <memory>

namespace Pixel {

// ------------------------------------------------------------
// LIFETIME TOKEN
// ------------------------------------------------------------

// Objects that can be animated derive from this class.
// An animation only keeps a weak_ptr to the token, so it never
// keeps the animated object alive. If the object is destroyed,
// the token expires and the animation stops instead of writing
// to a dangling pointer.
struct LifetimeToken {

    LifetimeToken()
        : token_(std::make_shared<const char>(0)) {}

    LifetimeToken(const LifetimeToken&)
        : token_(std::make_shared<const char>(0)) {}

    LifetimeToken& operator=(const LifetimeToken&) {
        token_ = std::make_shared<const char>(0);
        return *this;
    }

    // A moved-to object needs its own token. Sharing the source token would
    // let animations keep writing to the source address after the object was
    // moved (and possibly destroyed).
    LifetimeToken(LifetimeToken&&) noexcept
        : token_(std::make_shared<const char>(0)) {}

    LifetimeToken& operator=(LifetimeToken&&) noexcept {
        token_ = std::make_shared<const char>(0);
        return *this;
    }

    ~LifetimeToken() = default;

    std::weak_ptr<const char> lifetime() const noexcept {
        return token_;
    }

private:
    std::shared_ptr<const char> token_;
};

} // namespace Pixel
