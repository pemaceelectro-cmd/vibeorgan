#pragma once

namespace vpo {
// Private (committed) memory of this process in MB, or 0 where it is not available.
// Control thread only: it queries the operating system.
double processMemoryMb() noexcept;
}
