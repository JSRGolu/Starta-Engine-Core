#include "pcg/TemporalEngine.hpp"
namespace starta {
void TemporalEngine::jump(unsigned value) {
    if (stage == value % 3) {
        return;
    }
    stage = value % 3;
    changed.notify({stage});
}
void TemporalEngine::next() {
    jump(stage + 1);
}
} // namespace starta
