#pragma once
#include <stddef.h>

namespace Diagnostics {
struct Event;
void formatError(const Event &event, char *line, size_t capacity);
}  // namespace Diagnostics
