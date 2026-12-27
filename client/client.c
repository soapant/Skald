#include "ipc/ipc.h"
#include "ipc_client.h"

#include <stdlib.h>
#include <string.h>

static uint32_t client_req_id = 1;

static bool ipc_roundtrip(uint32_t cmd, const uint8_t *args,
                          uint32_t args_len, uint8_t **out,
                          uint32_t *out_len) {
  intptr_t fd = ipc_client_connect();
  if (fd == (intptr_t)-1)
    return false;
  uint32_t req = client_req_id++;
  if (!ipc_send_msg(fd,
                    &(IpcMsg){.cmd = cmd,
                              .req_id = req,
                              .status = IPC_OK,
                              .payload = (uint8_t *)args,
                              .payload_len = args_len})) {
    ipc_client_close(fd);
    return false;
  }
  IpcMsg reply;
  if (!ipc_recv_msg(fd, &reply)) {
    ipc_client_close(fd);
    return false;
  }
  ipc_client_close(fd);
  if (reply.status != IPC_OK) {
    ipc_msg_free(&reply);
    return false;
  }
  *out = reply.payload;
  *out_len = reply.payload_len;
  reply.payload = NULL;
  ipc_msg_free(&reply);
  return true;
}

bool ipc_call(uint32_t cmd, const uint8_t *args, uint32_t args_len,
              uint8_t **out, uint32_t *out_len) {
  *out = NULL;
  *out_len = 0;
  uint8_t *handshake = NULL;
  uint32_t handshake_len = 0;
  if (!ipc_roundtrip(IPC_HANDSHAKE_CMD, NULL, 0, &handshake,
                     &handshake_len))
    return false;
  uint32_t their_hash = 0;
  if (handshake_len == 4 && handshake)
    memcpy(&their_hash, handshake, 4);
  free(handshake);
  if (handshake_len != 4 || their_hash != ipc_expected_table_hash())
    return false;
  return ipc_roundtrip(cmd, args, args_len, out, out_len);
}
