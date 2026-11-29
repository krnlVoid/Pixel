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

    LifetimeToken(LifetimeToken&&) noexcept = default;
    LifetimeToken& operator=(LifetimeToken&&) noexcept = default;

    ~LifetimeToken() = default;

    std::weak_ptr<const char> lifetime() const noexcept {
        return token_;
    }

private:
    std::shared_ptr<const char> token_;
};

} // namespace Pixel
