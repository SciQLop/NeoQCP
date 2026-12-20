#include "keeper.h"

namespace qcp
{
Keeper::Keeper(Unowned) noexcept {}

std::shared_ptr<const void> Keeper::owner() const
{
    return mOwner;
}
} // namespace qcp
