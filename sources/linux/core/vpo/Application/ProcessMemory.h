#pragma once

namespace vpo {
// Private (anonymous resident) memory of this process in MB, or 0 where it is not available.
// Control thread only: it reads /proc.
double processMemoryMb() noexcept;
}
