#ifndef TYPES_H
#define TYPES_H

#include <stdbool.h>
#include <stdint.h>

#if defined(__GNUC__) || defined(__clang__)
#define CONSTRUCTOR __attribute__((constructor))
#define UNUSED_ATTR __attribute__((unused))
#else
#define CONSTRUCTOR
#define UNUSED_ATTR
#endif

#include "core/types/skapi_public_types.h"
#include "core/types/prompt.h"
#include "core/types/file.h"

typedef void (*DirChangeCallback)(const char *full_path, int added);

#endif
