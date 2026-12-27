#ifndef IPC_SERVER_H
#define IPC_SERVER_H

#include <stdbool.h>

bool ipc_server_start(void);
void ipc_server_stop(void);
int ipc_server_wake_fd(void);
void ipc_server_drain(void);

#endif
