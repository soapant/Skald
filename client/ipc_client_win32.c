#include "ipc_client.h"

#include <ctype.h>
#include <stdio.h>
#include <windows.h>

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

intptr_t ipc_client_connect(void) {
  char name[256];
  ipc_pipe_name(name, sizeof(name));
  for (int attempt = 0; attempt < 20; attempt++) {
    HANDLE pipe =
        CreateFileA(name, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                    OPEN_EXISTING, 0, NULL);
    if (pipe != INVALID_HANDLE_VALUE)
      return (intptr_t)pipe;
    if (GetLastError() != ERROR_PIPE_BUSY)
      break;
    if (!WaitNamedPipeA(name, 50))
      break;
  }
  return (intptr_t)-1;
}

void ipc_client_close(intptr_t fd) {
  if (fd != (intptr_t)INVALID_HANDLE_VALUE && fd != (intptr_t)-1 && fd != 0)
    CloseHandle((HANDLE)fd);
}
