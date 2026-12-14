// Registra il Push 2 nell'editor. Compilato solo nel target Standalone (vedi CMakeLists.txt).
#include "Push2Surface.h"

namespace
{
[[maybe_unused]] const bool push2Registered = []
{
    push2Factory = [] (FixerProcessor& p) -> std::unique_ptr<Push2Hook>
    {
        auto surface = std::make_unique<Push2Surface> (p);
        surface->start();
        return surface;
    };
    return true;
}();
} // namespace
