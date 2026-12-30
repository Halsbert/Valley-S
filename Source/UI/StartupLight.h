#pragma once
#include <thread>

namespace valley::dawn
{
    // A scoped worker stops when normal interactive startup completes.
    [[nodiscard]] std::jthread show();
}
