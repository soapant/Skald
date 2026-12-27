#include "ipc_client.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

intptr_t ipc_client_connect(void) {
  signal(SIGPIPE, SIG_IGN);
  char path[256];
  const char *runtime = getenv("XDG_RUNTIME_DIR");
  if (runtime && runtime[0])
    snprintf(path, sizeof(path), "%s/skald-%d.sock", runtime, (int)getuid());
  else
    snprintf(path, sizeof(path), "/tmp/skald-%d.sock", (int)getuid());
  int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (fd < 0)
    return -1;
  struct sockaddr_un addr;
  memset(&addr, 0, sizeof(addr));
  addr.sun_family = AF_UNIX;
  strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);
  if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
    close(fd);
    return -1;
  }
  return (intptr_t)fd;
}

void ipc_client_close(intptr_t fd) {
  if (fd >= 0)
    close((int)fd);
}
