#ifndef IPC_CLIENT_H
#define IPC_CLIENT_H

#include <stdint.h>

intptr_t ipc_client_connect(void);
void ipc_client_close(intptr_t fd);

#endif
