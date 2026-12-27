#define STB_DS_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wundef"
#include "deps/stb_ds.h"
#pragma GCC diagnostic pop
#include <stdlib.h>
#include <time.h>
#include "deps/log.h"
#include "config.h"
#include "platform/platform.h"
#include "core/feature_loader.h"
#include "core/window_manager.h"
#include "core/audio.h"
#include "ipc/ipc_server.h"

int main(void) {
  srand((unsigned)time(NULL));
  if (!Platform_TryAcquireSingleInstance()) {
    log_warn("Skald is already running, exiting");
    return 1;
  }
  Platform_InitDataFolder();
  Platform_InitMainThreadContext();
  Platform_FixWorkingDirectory();
  Platform_InitDisplaySafe();

  config_load();
  config_resolve_default_apps();

  Platform_InitializeTrayIcon();
  Platform_InitUI();
  Platform_PrewarmBackgroundPixmap();

  feature_loader_init();

  WindowManager *wm = window_manager_create();

  if (!wm) {
    log_error("Failed to create WindowManager");
    return 1;
  }

  log_info("entering main loop");

  if (!ipc_server_start())
    log_warn("external ipc server unavailable");
  window_manager_run(wm);
  ipc_server_stop();
  window_manager_destroy(wm);

  feature_loader_shutdown();
  audio_shutdown();
  if (!config_save())
    log_warn("failed to save config on shutdown");
  config_unload();
  Platform_ShutdownUI();
  Platform_CleanupPlatformResources();
  Platform_CleanupDisplaySafe();
  return 0;
}
