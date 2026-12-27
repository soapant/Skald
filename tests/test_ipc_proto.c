#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "core/skapi.h"
#include "gen/ipc_cmds.h"
#include "ipc/ipc.h"

TEST(proto_roundtrip_preserves_values) {
  IpcBuf buf;
  ipc_buf_init(&buf);
  ASSERT_TRUE(ipc_buf_put_u8(&buf, 0xab));
  ASSERT_TRUE(ipc_buf_put_u32(&buf, 0xdeadbeefu));
  ASSERT_TRUE(ipc_buf_put_i64(&buf, -42));
  ASSERT_TRUE(ipc_buf_put_u64(&buf, 0x1122334455667788ull));
  ASSERT_TRUE(ipc_buf_put_f64(&buf, 2.5));
  ASSERT_TRUE(ipc_buf_put_str(&buf, "hello"));
  ASSERT_TRUE(ipc_buf_put_str(&buf, NULL));
  ASSERT_TRUE(ipc_buf_put_str(&buf, ""));
  ASSERT_TRUE(ipc_buf_put_bytes(&buf, "xy", 2));

  IpcReader reader;
  ipc_reader_init(&reader, buf.data, buf.len);
  uint8_t byte_value = 0;
  uint32_t u32_value = 0;
  int64_t i64_value = 0;
  uint64_t u64_value = 0;
  double f64_value = 0;
  ASSERT_TRUE(ipc_rd_u8(&reader, &byte_value));
  ASSERT_TRUE(byte_value == 0xab);
  ASSERT_TRUE(ipc_rd_u32(&reader, &u32_value));
  ASSERT_TRUE(u32_value == 0xdeadbeefu);
  ASSERT_TRUE(ipc_rd_i64(&reader, &i64_value));
  ASSERT_TRUE(i64_value == -42);
  ASSERT_TRUE(ipc_rd_u64(&reader, &u64_value));
  ASSERT_TRUE(u64_value == 0x1122334455667788ull);
  ASSERT_TRUE(ipc_rd_f64(&reader, &f64_value));
  ASSERT_TRUE(f64_value == 2.5);
  char *text = ipc_rd_str(&reader);
  ASSERT_TRUE(text != NULL && strcmp(text, "hello") == 0);
  free(text);
  char *null_text = ipc_rd_str(&reader);
  ASSERT_TRUE(null_text == NULL);
  char *empty_text = ipc_rd_str(&reader);
  ASSERT_TRUE(empty_text != NULL && empty_text[0] == '\0');
  free(empty_text);
  char bytes[8] = {0};
  uint32_t bytes_len = 0;
  ASSERT_TRUE(ipc_rd_bytes(&reader, bytes, sizeof(bytes), &bytes_len));
  ASSERT_TRUE(bytes_len == 2 && bytes[0] == 'x' && bytes[1] == 'y');
  ASSERT_FALSE(reader.err);
  ASSERT_TRUE(reader.off == reader.len);
  ipc_buf_free(&buf);
}

TEST(invoke_generated_command_matches_direct_call) {
  uint8_t *out = NULL;
  uint32_t out_len = 0;
  ASSERT_TRUE(ipc_invoke(IPC_CMD_SK_CLIPBOARD_HISTORY_COUNT, NULL, 0, &out,
                         &out_len));
  IpcReader reader;
  ipc_reader_init(&reader, out, out_len);
  uint64_t value = 0;
  ASSERT_TRUE(ipc_rd_u64(&reader, &value));
  ASSERT_TRUE(value == (uint64_t)sk_clipboard_history_count());
  free(out);
  ASSERT_FALSE(ipc_invoke(0x12345678u, NULL, 0, &out, &out_len));
  ASSERT_TRUE(ipc_table_hash() == ipc_table_hash());
}

int main(void) {
  RUN(proto_roundtrip_preserves_values);
  RUN(invoke_generated_command_matches_direct_call);
  return TEST_SUMMARY() != 0 ? 1 : 0;
}
