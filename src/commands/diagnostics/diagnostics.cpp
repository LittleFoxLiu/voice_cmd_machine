#include "control/command_handler.h"
#include "diagnostics/error_manager.h"
#include "diagnostics/system_monitor.h"

namespace {
constexpr auto target = CommandTarget::Diagnostics;
const CommandHandler status{"errorstatus", target, Diagnostics::showStatus};
const CommandHandler last{"errorlast", target, Diagnostics::showLast};
const CommandHandler clear{"errorclear", target, Diagnostics::clearErrors};
const CommandHandler systemStatus{"systemstatus", target, Diagnostics::showSystemStatus};
}  // namespace
