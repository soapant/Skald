#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *sdk_inputs[] = {
    "include/core/types/color.h",
    "include/core/types/keys.h",
    "include/core/types/file.h",
    "include/core/types/window.h",
    "include/core/types/skapi_public_types.h",
    "include/core/types/prompt.h",
    "include/core/skapi_input.h",
    "include/deps/sqlite3.h",
    "include/core/types/skapi_types.h",
    "include/config_defs.h",
    "include/config_values.h",
    "include/core/skapi.h",
};

static const char *skapi_prelude =
    "#if defined(__GNUC__) || defined(__clang__)\n"
    "#define CONSTRUCTOR __attribute__((constructor))\n"
    "#define UNUSED_ATTR __attribute__((unused))\n"
    "#else\n"
    "#define CONSTRUCTOR\n"
    "#define UNUSED_ATTR\n"
    "#endif\n"
    "\n"
    "#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))\n"
    "\n";

static char *read_entire_file(const char *path, size_t *out_len) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    return NULL;
  }
  long size = ftell(f);
  if (size < 0) {
    fclose(f);
    return NULL;
  }
  rewind(f);
  char *buf = malloc((size_t)size + 1);
  if (!buf) {
    fclose(f);
    return NULL;
  }
  if (size > 0 && fread(buf, 1, (size_t)size, f) != (size_t)size) {
    free(buf);
    fclose(f);
    return NULL;
  }
  fclose(f);
  buf[size] = '\0';
  if (out_len)
    *out_len = (size_t)size;
  return buf;
}

static int is_project_include(const char *line) {
  while (*line == ' ' || *line == '\t')
    line++;
  if (strncmp(line, "#include", 8) != 0)
    return 0;
  line += 8;
  while (*line == ' ' || *line == '\t')
    line++;
  return *line == '"';
}

static int append_file(FILE *out, const char *path) {
  size_t len = 0;
  char *content = read_entire_file(path, &len);
  if (!content) {
    fprintf(stderr, "gen_skapi_sdk: cannot read %s\n", path);
    return 0;
  }
  char *p = content;
  char *end = content + len;
  while (p < end) {
    char *nl = p;
    while (nl < end && *nl != '\n')
      nl++;
    size_t linelen = (size_t)(nl - p);
    char saved = *nl;
    *nl = '\0';
    if (!is_project_include(p)) {
      fwrite(p, 1, linelen, out);
      if (nl < end)
        fputc('\n', out);
    }
    *nl = saved;
    p = nl + 1;
  }
  fputc('\n', out);
  free(content);
  return 1;
}

int main(int argc, char **argv) {
  const char *outpath = "build/sdk_gen/skald.h";
  if (argc > 1)
    outpath = argv[1];

  char tmppath[1024];
  snprintf(tmppath, sizeof(tmppath), "%s.tmp", outpath);

  FILE *out = fopen(tmppath, "wb");
  if (!out) {
    fprintf(stderr, "gen_skapi_sdk: cannot write %s\n", tmppath);
    return 1;
  }

  fputs("#ifndef SKALD_H\n", out);
  fputs("#define SKALD_H\n\n", out);
  fputs("#include <stdbool.h>\n#include <stddef.h>\n#include <stdint.h>\n\n",
        out);

  size_t ninputs = sizeof(sdk_inputs) / sizeof(sdk_inputs[0]);
  for (size_t i = 0; i < ninputs; i++) {
    const char *path = sdk_inputs[i];
    if (strcmp(path, "include/core/skapi.h") == 0)
      fputs(skapi_prelude, out);
    if (!append_file(out, path)) {
      fclose(out);
      remove(tmppath);
      return 1;
    }
  }

  fputs("#endif\n", out);
  if (fclose(out) != 0) {
    remove(tmppath);
    return 1;
  }

  size_t newlen = 0;
  char *newcontent = read_entire_file(tmppath, &newlen);
  if (!newcontent) {
    remove(tmppath);
    return 1;
  }
  size_t oldlen = 0;
  char *oldcontent = read_entire_file(outpath, &oldlen);
  int unchanged = oldcontent && oldlen == newlen &&
                    memcmp(oldcontent, newcontent, newlen) == 0;
  free(oldcontent);
  free(newcontent);
  if (unchanged) {
    remove(tmppath);
    return 0;
  }
  if (rename(tmppath, outpath) != 0) {
    fprintf(stderr, "gen_skapi_sdk: cannot replace %s\n", outpath);
    remove(tmppath);
    return 1;
  }
  return 0;
}
