#pragma once

// include 
#include "color.hpp"

#include <iostream>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <memory>
#include <cmath>

#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/fb.h>

namespace Help {

inline bool isDISPLAY() {
            if (std::getenv("DISPLAY") != nullptr ||
                std::getenv("WAYLAND_DISPLAY") != nullptr) {
            return true;
        }
    return false;
}



} // namespace Help

