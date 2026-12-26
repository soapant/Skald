#ifndef CORE_SEARCH_INDEX_H
#define CORE_SEARCH_INDEX_H

#include <stdbool.h>
#include "core/types/skapi_public_types.h"

SearchIndex *search_index_create(void);
void search_index_destroy(SearchIndex *idx);
void search_index_clear(SearchIndex *idx);
SearchIndex *search_index_current(void);

void search_index_push_context(SearchIndex *idx, int source_id,
                               const char *context);
void search_index_pop_context(SearchIndex *idx);

typedef struct {
  SearchIndex *idx;
  const char *text;
  SearchKind kind;
  const char *widget_name;
  const char *value;
} SearchIndexAddText;

void search_index_add_text(SearchIndexAddText *argspec);
void search_index_set_activate(SearchIndex *idx, SearchActivateFn activate,
                               void *ud);
void search_index_reindex(SearchIndex *idx, SearchRenderFn render, void *ud);

int search_index_query(SearchIndex *idx, const char *filter);
int search_index_hit_count(const SearchIndex *idx);
const SearchHit *search_index_hit_at(const SearchIndex *idx, int i);
void search_index_activate(SearchIndex *idx, int hit_i);

#endif
