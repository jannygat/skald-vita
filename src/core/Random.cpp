#include "core/Random.h"

namespace skald {

Random& visualRandom() {
    static Random random;
    return random;
}

}  // namespace skald
