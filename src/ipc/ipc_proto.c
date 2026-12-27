#include "ipc/ipc.h"

#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <errno.h>
#include <unistd.h>
#endif

void ipc_buf_init(IpcBuf *buf) {
  if (!buf)
    return;
  memset(buf, 0, sizeof(*buf));
}

void ipc_buf_free(IpcBuf *buf) {
  if (!buf)
    return;
  free(buf->data);
  memset(buf, 0, sizeof(*buf));
}

static bool buf_reserve(IpcBuf *buf, uint32_t extra) {
  if (!buf || buf->err)
    return false;
  uint32_t need = buf->len + extra;
  if (need < buf->len) {
    buf->err = true;
    return false;
  }
  if (need <= buf->cap)
    return true;
  uint32_t cap = buf->cap ? buf->cap : 64;
  while (cap < need) {
    if (cap > (UINT32_MAX / 2)) {
      cap = need;
      break;
    }
    cap *= 2;
  }
  uint8_t *data = (uint8_t *)realloc(buf->data, cap);
  if (!data) {
    buf->err = true;
    return false;
  }
  buf->data = data;
  buf->cap = cap;
  return true;
}

bool ipc_buf_put_u8(IpcBuf *buf, uint8_t value) {
  if (!buf_reserve(buf, 1))
    return false;
  buf->data[buf->len++] = value;
  return true;
}

bool ipc_buf_put_u32(IpcBuf *buf, uint32_t value) {
  if (!buf_reserve(buf, 4))
    return false;
  for (int i = 0; i < 4; i++)
    buf->data[buf->len++] = (uint8_t)((value >> (8 * i)) & 0xffu);
  return true;
}

bool ipc_buf_put_u64(IpcBuf *buf, uint64_t value) {
  if (!buf_reserve(buf, 8))
    return false;
  for (int i = 0; i < 8; i++)
    buf->data[buf->len++] = (uint8_t)((value >> (8 * i)) & 0xffu);
  return true;
}

bool ipc_buf_put_i64(IpcBuf *buf, int64_t value) {
  return ipc_buf_put_u64(buf, (uint64_t)value);
}

bool ipc_buf_put_f64(IpcBuf *buf, double value) {
  uint64_t bits = 0;
  memcpy(&bits, &value, sizeof(bits));
  return ipc_buf_put_u64(buf, bits);
}

bool ipc_buf_put_bytes(IpcBuf *buf, const void *data, uint32_t len) {
  if (len && !data)
    return false;
  if (!ipc_buf_put_u32(buf, len))
    return false;
  if (!len)
    return true;
  if (!buf_reserve(buf, len))
    return false;
  memcpy(buf->data + buf->len, data, len);
  buf->len += len;
  return true;
}

bool ipc_buf_put_str(IpcBuf *buf, const char *value) {
  if (!ipc_buf_put_u8(buf, value != NULL))
    return false;
  if (!value)
    return true;
  return ipc_buf_put_bytes(buf, value, (uint32_t)strlen(value));
}

void ipc_reader_init(IpcReader *reader, const void *data, uint32_t len) {
  if (!reader)
    return;
  memset(reader, 0, sizeof(*reader));
  reader->data = (const uint8_t *)data;
  reader->len = len;
}

static bool rd_take(IpcReader *reader, uint32_t count) {
  if (!reader || reader->err)
    return false;
  if (reader->off + count > reader->len || reader->off + count < reader->off) {
    reader->err = true;
    return false;
  }
  return true;
}

bool ipc_rd_u8(IpcReader *reader, uint8_t *out) {
  if (!rd_take(reader, 1))
    return false;
  if (out)
    *out = reader->data[reader->off];
  reader->off += 1;
  return true;
}

bool ipc_rd_u32(IpcReader *reader, uint32_t *out) {
  if (!rd_take(reader, 4))
    return false;
  uint32_t value = 0;
  for (int i = 0; i < 4; i++)
    value |= (uint32_t)reader->data[reader->off + i] << (8 * i);
  reader->off += 4;
  if (out)
    *out = value;
  return true;
}

bool ipc_rd_u64(IpcReader *reader, uint64_t *out) {
  if (!rd_take(reader, 8))
    return false;
  uint64_t value = 0;
  for (int i = 0; i < 8; i++)
    value |= (uint64_t)reader->data[reader->off + i] << (8 * i);
  reader->off += 8;
  if (out)
    *out = value;
  return true;
}

bool ipc_rd_i64(IpcReader *reader, int64_t *out) {
  uint64_t bits = 0;
  if (!ipc_rd_u64(reader, &bits))
    return false;
  if (out)
    memcpy(out, &bits, sizeof(bits));
  return true;
}

bool ipc_rd_f64(IpcReader *reader, double *out) {
  uint64_t bits = 0;
  if (!ipc_rd_u64(reader, &bits))
    return false;
  if (out)
    memcpy(out, &bits, sizeof(bits));
  return true;
}

bool ipc_rd_bytes(IpcReader *reader, void *out, uint32_t cap,
                  uint32_t *out_len) {
  uint32_t len = 0;
  if (!ipc_rd_u32(reader, &len))
    return false;
  if (!rd_take(reader, len))
    return false;
  uint32_t copied = len < cap ? len : cap;
  if (copied && out)
    memcpy(out, reader->data + reader->off, copied);
  reader->off += len;
  if (out_len)
    *out_len = len;
  return true;
}

char *ipc_rd_str(IpcReader *reader) {
  uint8_t has = 0;
  if (!ipc_rd_u8(reader, &has))
    return NULL;
  if (!has)
    return NULL;
  uint32_t len = 0;
  if (!ipc_rd_u32(reader, &len))
    return NULL;
  if (!rd_take(reader, len))
    return NULL;
  char *value = (char *)malloc((size_t)len + 1);
  if (!value) {
    reader->err = true;
    return NULL;
  }
  if (len)
    memcpy(value, reader->data + reader->off, len);
  value[len] = '\0';
  reader->off += len;
  return value;
}

#if defined(_WIN32)

static bool io_write_all(intptr_t fd, const uint8_t *data, uint32_t len) {
  if (fd == (intptr_t)INVALID_HANDLE_VALUE)
    return false;
  uint32_t off = 0;
  while (off < len) {
    DWORD written = 0;
    if (!WriteFile((HANDLE)fd, data + off, len - off, &written, NULL) ||
        written == 0)
      return false;
    off += written;
  }
  return true;
}

static bool io_read_all(intptr_t fd, uint8_t *data, uint32_t len) {
  if (fd == (intptr_t)INVALID_HANDLE_VALUE)
    return false;
  uint32_t off = 0;
  while (off < len) {
    DWORD got = 0;
    if (!ReadFile((HANDLE)fd, data + off, len - off, &got, NULL) || got == 0)
      return false;
    off += got;
  }
  return true;
}

#else

static bool io_write_all(intptr_t fd, const uint8_t *data, uint32_t len) {
  uint32_t off = 0;
  while (off < len) {
    ssize_t written = write((int)fd, data + off, (size_t)(len - off));
    if (written < 0) {
      if (errno == EINTR)
        continue;
      return false;
    }
    if (written == 0)
      return false;
    off += (uint32_t)written;
  }
  return true;
}

static bool io_read_all(intptr_t fd, uint8_t *data, uint32_t len) {
  uint32_t off = 0;
  while (off < len) {
    ssize_t got = read((int)fd, data + off, (size_t)(len - off));
    if (got < 0) {
      if (errno == EINTR)
        continue;
      return false;
    }
    if (got == 0)
      return false;
    off += (uint32_t)got;
  }
  return true;
}

#endif

bool ipc_send_msg(intptr_t fd, const IpcMsg *msg) {
  if (!msg)
    return false;
  uint32_t cmd = msg->cmd;
  uint32_t req_id = msg->req_id;
  uint32_t status = msg->status;
  const void *payload = msg->payload;
  uint32_t payload_len = msg->payload_len;
  uint8_t header[24];
  IpcBuf head = {0};
  head.data = header;
  head.len = 0;
  head.cap = sizeof(header);
  ipc_buf_put_u32(&head, IPC_MAGIC);
  ipc_buf_put_u32(&head, IPC_VERSION);
  ipc_buf_put_u32(&head, cmd);
  ipc_buf_put_u32(&head, req_id);
  ipc_buf_put_u32(&head, status);
  ipc_buf_put_u32(&head, payload_len);
  if (head.err || head.len != sizeof(header))
    return false;
  if (!io_write_all(fd, header, sizeof(header)))
    return false;
  if (payload_len)
    return io_write_all(fd, (const uint8_t *)payload, payload_len);
  return true;
}

bool ipc_recv_msg(intptr_t fd, IpcMsg *out) {
  if (!out)
    return false;
  memset(out, 0, sizeof(*out));
  uint8_t header[24];
  if (!io_read_all(fd, header, sizeof(header)))
    return false;
  uint32_t fields[6] = {0};
  for (int f = 0; f < 6; f++) {
    uint32_t value = 0;
    for (int i = 0; i < 4; i++)
      value |= (uint32_t)header[f * 4 + i] << (8 * i);
    fields[f] = value;
  }
  if (fields[0] != IPC_MAGIC || fields[1] != IPC_VERSION)
    return false;
  if (fields[5] > IPC_MAX_PAYLOAD)
    return false;
  out->cmd = fields[2];
  out->req_id = fields[3];
  out->status = fields[4];
  out->payload_len = fields[5];
  if (!out->payload_len)
    return true;
  out->payload = (uint8_t *)malloc(out->payload_len);
  if (!out->payload)
    return false;
  if (!io_read_all(fd, out->payload, out->payload_len)) {
    ipc_msg_free(out);
    return false;
  }
  return true;
}

void ipc_msg_free(IpcMsg *msg) {
  if (!msg)
    return;
  free(msg->payload);
  memset(msg, 0, sizeof(*msg));
}
