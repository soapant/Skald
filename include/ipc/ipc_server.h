#ifndef IPC_SERVER_H
#define IPC_SERVER_H

#include <stdbool.h>
#include <stdint.h>

bool ipc_server_start(void);
void ipc_server_stop(void);
intptr_t ipc_server_wake_fd(void);
void ipc_server_drain(void);

#endif
