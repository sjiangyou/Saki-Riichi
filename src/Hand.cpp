#include "Hand.h"
namespace riichi {
    Counts Hand::counts() const {
        Counts result{};
        for (TileId id : concealed) {
            if (id != flowerTileId) {
                ++result[tileType(id)];
            }
        }
        return result;
    }
} // namespace riichi
