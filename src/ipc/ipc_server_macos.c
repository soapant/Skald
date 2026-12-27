#include "ipc/ipc_server.h"

#include "ipc/ipc.h"

#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <fcntl.h>
#include <sys/un.h>
#include <unistd.h>

typedef struct IpcPending {
  intptr_t fd;
  IpcMsg msg;
  struct IpcPending *next;
} IpcPending;

static pthread_t ipc_thread;
static bool ipc_started;
static volatile bool ipc_running;
static int ipc_listen_fd = -1;
static int ipc_wake_fd = -1;
static int ipc_wake_write_fd = -1;
static pthread_mutex_t ipc_lock = PTHREAD_MUTEX_INITIALIZER;
static IpcPending *ipc_head;
static IpcPending *ipc_tail;

static void ipc_signal_wake(void) {
  if (ipc_wake_write_fd < 0)
    return;
  char one = 1;
  ssize_t written = write(ipc_wake_write_fd, &one, 1);
  (void)written;
}

intptr_t ipc_server_wake_fd(void) { return (intptr_t)ipc_wake_fd; }

static void ipc_queue_push(intptr_t fd, IpcMsg *msg) {
  IpcPending *pending = (IpcPending *)calloc(1, sizeof(*pending));
  if (!pending) {
    ipc_msg_free(msg);
    close((int)fd);
    return;
  }
  pending->fd = fd;
  pending->msg = *msg;
  memset(msg, 0, sizeof(*msg));
  pthread_mutex_lock(&ipc_lock);
  if (ipc_tail)
    ipc_tail->next = pending;
  else
    ipc_head = pending;
  ipc_tail = pending;
  pthread_mutex_unlock(&ipc_lock);
  ipc_signal_wake();
}

static IpcPending *ipc_queue_pop(void) {
  pthread_mutex_lock(&ipc_lock);
  IpcPending *pending = ipc_head;
  if (pending) {
    ipc_head = pending->next;
    if (!ipc_head)
      ipc_tail = NULL;
  }
  pthread_mutex_unlock(&ipc_lock);
  return pending;
}

static void *ipc_accept_main(void *arg) {
  (void)arg;
  while (ipc_running) {
    int fd = accept(ipc_listen_fd, NULL, NULL);
    if (fd < 0) {
      if (errno == EINTR)
        continue;
      break;
    }
    IpcMsg msg;
    if (!ipc_recv_msg(fd, &msg)) {
      close(fd);
      continue;
    }
    ipc_queue_push(fd, &msg);
  }
  return NULL;
}

static void ipc_socket_path(char *out, size_t out_size) {
  const char *runtime = getenv("TMPDIR");
  if (runtime && runtime[0])
    snprintf(out, out_size, "%s/skald-%d.sock", runtime, (int)getuid());
  else
    snprintf(out, out_size, "/tmp/skald-%d.sock", (int)getuid());
}

bool ipc_server_start(void) {
  signal(SIGPIPE, SIG_IGN);
  if (ipc_started)
    return true;
  char path[256];
  ipc_socket_path(path, sizeof(path));
  unlink(path);
  int listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
  if (listen_fd < 0)
    return false;
  struct sockaddr_un addr;
  memset(&addr, 0, sizeof(addr));
  addr.sun_family = AF_UNIX;
  strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);
  if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
      listen(listen_fd, 16) != 0) {
    close(listen_fd);
    return false;
  }
  int wake_pair[2];
  int wake = -1;
  if (pipe(wake_pair) == 0) {
    wake = wake_pair[0];
    int flags = fcntl(wake_pair[0], F_GETFL, 0);
    if (flags >= 0)
      fcntl(wake_pair[0], F_SETFL, flags | O_NONBLOCK);
    int write_fd = wake_pair[1];
    (void)write_fd;
    ipc_wake_write_fd = wake_pair[1];
  }
  if (wake < 0) {
    close(listen_fd);
    unlink(path);
    return false;
  }
  ipc_listen_fd = listen_fd;
  ipc_wake_fd = wake;
  ipc_running = true;
  if (pthread_create(&ipc_thread, NULL, ipc_accept_main, NULL) != 0) {
    ipc_running = false;
    close(ipc_listen_fd);
    close(ipc_wake_fd);
    ipc_listen_fd = -1;
    ipc_wake_fd = -1;
    unlink(path);
    return false;
  }
  ipc_started = true;
  return true;
}

void ipc_server_drain(void) {
  for (;;) {
    IpcPending *pending = ipc_queue_pop();
    if (!pending)
      break;
    IpcMsg *msg = &pending->msg;
    if (msg->cmd == IPC_HANDSHAKE_CMD) {
      uint32_t hash = ipc_table_hash();
      ipc_send_msg(pending->fd,
                   &(IpcMsg){.cmd = msg->cmd, .req_id = msg->req_id,
                             .status = IPC_OK, .payload = (uint8_t *)&hash,
                             .payload_len = sizeof(hash)});
    } else {
      uint8_t *out = NULL;
      uint32_t out_len = 0;
      bool ok = ipc_invoke(msg->cmd, msg->payload, msg->payload_len, &out,
                           &out_len);
      ipc_send_msg(pending->fd,
                   &(IpcMsg){.cmd = msg->cmd, .req_id = msg->req_id,
                             .status = ok ? IPC_OK : IPC_ERR_UNSUPPORTED,
                             .payload = out, .payload_len = out_len});
      free(out);
    }
    ipc_msg_free(msg);
    close((int)pending->fd);
    free(pending);
  }
  if (ipc_wake_fd >= 0) {
    char value = 0;
    while (read(ipc_wake_fd, &value, 1) > 0) {
    }
  }
}

void ipc_server_stop(void) {
  if (!ipc_started)
    return;
  ipc_running = false;
  if (ipc_listen_fd >= 0) {
    shutdown(ipc_listen_fd, SHUT_RDWR);
    close(ipc_listen_fd);
    ipc_listen_fd = -1;
  }
  pthread_join(ipc_thread, NULL);
  ipc_server_drain();
  if (ipc_wake_fd >= 0) {
    close(ipc_wake_fd);
    ipc_wake_fd = -1;
  }
  if (ipc_wake_write_fd >= 0) {
    close(ipc_wake_write_fd);
    ipc_wake_write_fd = -1;
  }
  char path[256];
  ipc_socket_path(path, sizeof(path));
  unlink(path);
  ipc_started = false;
}
