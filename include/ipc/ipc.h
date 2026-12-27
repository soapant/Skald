#ifndef IPC_H
#define IPC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define IPC_MAGIC 0x49504358u
#define IPC_VERSION 1u
#define IPC_HANDSHAKE_CMD 0x50494e47u
#define IPC_MAX_PAYLOAD (64u * 1024u * 1024u)

enum {
  IPC_OK = 0,
  IPC_ERR = 1,
  IPC_ERR_UNSUPPORTED = 2,
  IPC_ERR_BAD_REQUEST = 3,
};

typedef struct {
  uint32_t cmd;
  uint32_t req_id;
  uint32_t status;
  uint8_t *payload;
  uint32_t payload_len;
} IpcMsg;

typedef struct {
  uint8_t *data;
  uint32_t len;
  uint32_t cap;
  bool err;
} IpcBuf;

typedef struct {
  const uint8_t *data;
  uint32_t len;
  uint32_t off;
  bool err;
} IpcReader;

void ipc_buf_init(IpcBuf *buf);
void ipc_buf_free(IpcBuf *buf);
bool ipc_buf_put_u8(IpcBuf *buf, uint8_t value);
bool ipc_buf_put_u32(IpcBuf *buf, uint32_t value);
bool ipc_buf_put_u64(IpcBuf *buf, uint64_t value);
bool ipc_buf_put_i64(IpcBuf *buf, int64_t value);
bool ipc_buf_put_f64(IpcBuf *buf, double value);
bool ipc_buf_put_str(IpcBuf *buf, const char *value);
bool ipc_buf_put_bytes(IpcBuf *buf, const void *data, uint32_t len);

void ipc_reader_init(IpcReader *reader, const void *data, uint32_t len);
bool ipc_rd_u8(IpcReader *reader, uint8_t *out);
bool ipc_rd_u32(IpcReader *reader, uint32_t *out);
bool ipc_rd_u64(IpcReader *reader, uint64_t *out);
bool ipc_rd_i64(IpcReader *reader, int64_t *out);
bool ipc_rd_f64(IpcReader *reader, double *out);
char *ipc_rd_str(IpcReader *reader);
bool ipc_rd_bytes(IpcReader *reader, void *out, uint32_t cap,
                  uint32_t *out_len);

bool ipc_send_msg(intptr_t fd, const IpcMsg *msg);
bool ipc_recv_msg(intptr_t fd, IpcMsg *out);
void ipc_msg_free(IpcMsg *msg);

bool ipc_invoke(uint32_t cmd, const uint8_t *args, uint32_t args_len,
                uint8_t **out, uint32_t *out_len);
uint32_t ipc_table_hash(void);
uint32_t ipc_expected_table_hash(void);
bool ipc_call(uint32_t cmd, const uint8_t *args, uint32_t args_len,
              uint8_t **out, uint32_t *out_len);

#endif
