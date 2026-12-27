#include "ipc/ipc_server.h"

#include "ipc/ipc.h"
#include "platform/platform.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

typedef struct IpcPending {
  intptr_t fd;
  IpcMsg msg;
  struct IpcPending *next;
} IpcPending;

static void *ipc_thread_handle;
static void *ipc_mutex;
static bool ipc_started;
static volatile bool ipc_running;
static IpcPending *ipc_head;
static IpcPending *ipc_tail;

static void ipc_pipe_name(char *out, size_t out_size) {
  char user[128] = "user";
  DWORD user_len = sizeof(user);
  if (!GetUserNameA(user, &user_len))
    snprintf(user, sizeof(user), "user");
  for (size_t i = 0; user[i]; i++)
    if (!isalnum((unsigned char)user[i]) && user[i] != '_' && user[i] != '-')
      user[i] = '_';
  snprintf(out, out_size, "\\\\.\\pipe\\skald-%s", user);
}

static void ipc_close_fd(intptr_t fd) {
  if (fd != (intptr_t)INVALID_HANDLE_VALUE && fd != 0)
    CloseHandle((HANDLE)fd);
}

static void ipc_queue_push(intptr_t fd, IpcMsg *msg) {
  IpcPending *pending = (IpcPending *)calloc(1, sizeof(*pending));
  if (!pending) {
    ipc_msg_free(msg);
    ipc_close_fd(fd);
    return;
  }
  pending->fd = fd;
  pending->msg = *msg;
  memset(msg, 0, sizeof(*msg));
  Platform_MutexLock(ipc_mutex);
  if (ipc_tail)
    ipc_tail->next = pending;
  else
    ipc_head = pending;
  ipc_tail = pending;
  Platform_MutexUnlock(ipc_mutex);
}

static IpcPending *ipc_queue_pop(void) {
  Platform_MutexLock(ipc_mutex);
  IpcPending *pending = ipc_head;
  if (pending) {
    ipc_head = pending->next;
    if (!ipc_head)
      ipc_tail = NULL;
  }
  Platform_MutexUnlock(ipc_mutex);
  return pending;
}

static void *ipc_accept_main(void *arg) {
  (void)arg;
  char name[256];
  ipc_pipe_name(name, sizeof(name));
  HANDLE wake_event = CreateEventA(NULL, TRUE, FALSE, NULL);
  if (!wake_event)
    return NULL;
  while (ipc_running) {
    HANDLE pipe = CreateNamedPipeA(name,
                                   PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
                                   PIPE_TYPE_BYTE | PIPE_READMODE_BYTE |
                                       PIPE_WAIT,
                                   10, 65536, 65536, 0, NULL);
    if (pipe == INVALID_HANDLE_VALUE) {
      Sleep(50);
      continue;
    }
    OVERLAPPED overlapped;
    memset(&overlapped, 0, sizeof(overlapped));
    overlapped.hEvent = wake_event;
    ResetEvent(wake_event);
    BOOL connected = ConnectNamedPipe(pipe, &overlapped);
    if (!connected) {
      DWORD error = GetLastError();
      if (error == ERROR_IO_PENDING) {
        while (ipc_running) {
          DWORD wait = WaitForSingleObject(wake_event, 100);
          if (wait == WAIT_OBJECT_0 || wait == WAIT_FAILED)
            break;
        }
        if (!ipc_running) {
          CancelIoEx(pipe, &overlapped);
          CloseHandle(pipe);
          break;
        }
        connected =
            GetOverlappedResult(pipe, &overlapped, NULL, FALSE) ||
            GetLastError() == ERROR_PIPE_CONNECTED;
      } else if (error == ERROR_PIPE_CONNECTED) {
        connected = TRUE;
      } else {
        CloseHandle(pipe);
        continue;
      }
    }
    if (!connected || !ipc_running) {
      CloseHandle(pipe);
      if (!ipc_running)
        break;
      continue;
    }
    IpcMsg msg;
    if (!ipc_recv_msg((intptr_t)pipe, &msg)) {
      CloseHandle(pipe);
      continue;
    }
    ipc_queue_push((intptr_t)pipe, &msg);
  }
  CloseHandle(wake_event);
  return NULL;
}

bool ipc_server_start(void) {
  if (ipc_started)
    return true;
  ipc_mutex = Platform_MutexCreate();
  if (!ipc_mutex)
    return false;
  ipc_running = true;
  ipc_thread_handle = Platform_ThreadCreate(ipc_accept_main, NULL);
  if (!ipc_thread_handle) {
    ipc_running = false;
    return false;
  }
  ipc_started = true;
  return true;
}

intptr_t ipc_server_wake_fd(void) { return (intptr_t)-1; }

void ipc_server_drain(void) {
  if (!ipc_mutex)
    return;
  for (;;) {
    IpcPending *pending = ipc_queue_pop();
    if (!pending)
      break;
    IpcMsg *msg = &pending->msg;
    if (msg->cmd == IPC_HANDSHAKE_CMD) {
      uint32_t hash = ipc_table_hash();
      ipc_send_msg(pending->fd,
                   &(IpcMsg){.cmd = msg->cmd,
                             .req_id = msg->req_id,
                             .status = IPC_OK,
                             .payload = (uint8_t *)&hash,
                             .payload_len = sizeof(hash)});
    } else {
      uint8_t *out = NULL;
      uint32_t out_len = 0;
      bool ok = ipc_invoke(msg->cmd, msg->payload, msg->payload_len, &out,
                           &out_len);
      ipc_send_msg(pending->fd,
                   &(IpcMsg){.cmd = msg->cmd,
                             .req_id = msg->req_id,
                             .status = ok ? IPC_OK : IPC_ERR_UNSUPPORTED,
                             .payload = out,
                             .payload_len = out_len});
      free(out);
    }
    ipc_msg_free(msg);
    ipc_close_fd(pending->fd);
    free(pending);
  }
}

void ipc_server_stop(void) {
  if (!ipc_started)
    return;
  ipc_running = false;
  if (ipc_thread_handle) {
    Platform_ThreadJoin(ipc_thread_handle);
    ipc_thread_handle = NULL;
  }
  ipc_server_drain();
  ipc_started = false;
}
