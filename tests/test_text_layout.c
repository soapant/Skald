#include "test.h"
#include "config.h"
#include "core/editbox.h"
#include "core/prompt_geometry.h"
#include "helpers/helpers_ui.h"
#include "platform/draw.h"

#include <stdio.h>
#include <stdlib.h>

#define SIZES_MIN 8
#define SIZES_MAX 48

static int saved_font_size;

static void restore_font_size(void) { FontSize = saved_font_size; }

static const int synth_metrics[][2] = {
    {8, 2}, {16, 4}, {12, 8}, {20, 0}, {0, 0}, {4, 12}, {32, 2},
};

static const char *layout_dump_platform(void) {
#if defined(_WIN32)
  return "win32";
#elif defined(__APPLE__)
  return "macos";
#elif defined(__linux__)
  return "x11";
#else
  return "unknown";
#endif
}

TEST(font_metrics_are_internally_consistent) {
  for (int size = SIZES_MIN; size <= SIZES_MAX; size++) {
    FontMetrics m = Platform_GetFontMetrics(size);
    ASSERT_TRUE(m.ascent > 0);
    ASSERT_TRUE(m.descent >= 0);
    ASSERT_TRUE(m.leading >= 0);
    ASSERT_EQ_INT(m.line_height, m.ascent + m.descent + m.leading);
  }
}

TEST(font_metrics_are_monotonic) {
  int prev_ascent = 0;
  int prev_line = 0;
  for (int size = SIZES_MIN; size <= SIZES_MAX; size++) {
    FontMetrics m = Platform_GetFontMetrics(size);
    ASSERT_TRUE(m.ascent >= prev_ascent);
    ASSERT_TRUE(m.line_height >= prev_line);
    prev_ascent = m.ascent;
    prev_line = m.line_height;
  }
}

TEST(line_height_api_matches_font_metrics) {
  for (int size = SIZES_MIN; size <= SIZES_MAX; size++)
    ASSERT_EQ_INT(Platform_GetTextLineHeight(size),
                  Platform_GetFontMetrics(size).line_height);
}

TEST(text_layout_metrics_match_geometry) {
  saved_font_size = FontSize;
  TEST_TEARDOWN(restore_font_size);
  for (int size = SIZES_MIN; size <= SIZES_MAX; size++) {
    FontSize = size;
    int lh = 0, rh = 0, lt = 0;
    Platform_GetTextLayoutMetrics(&lh, &rh, &lt);
    FontMetrics m = Platform_GetFontMetrics(size);
    ASSERT_EQ_INT(lh, m.line_height);
    ASSERT_EQ_INT(rh, prompt_row_height());
    ASSERT_EQ_INT(lt, prompt_list_top());
  }
}

TEST(list_starts_below_the_edit_text) {
  saved_font_size = FontSize;
  TEST_TEARDOWN(restore_font_size);
  for (int size = SIZES_MIN; size <= SIZES_MAX; size++) {
    FontSize = size;
    FontMetrics m = Platform_GetFontMetrics(size);
    ASSERT_TRUE(prompt_list_top() > PROMPT_EDIT_INSET + m.line_height);
  }
}

TEST(row_height_exceeds_the_line_box) {
  saved_font_size = FontSize;
  TEST_TEARDOWN(restore_font_size);
  for (int size = SIZES_MIN; size <= SIZES_MAX; size++) {
    FontSize = size;
    FontMetrics m = Platform_GetFontMetrics(size);
    ASSERT_TRUE(prompt_row_height() > m.line_height);
    ASSERT_TRUE(prompt_custom_edit_height() > m.line_height);
  }
}

TEST(caret_stays_within_the_line_box) {
  for (size_t i = 0; i < sizeof(synth_metrics) / sizeof(synth_metrics[0]); i++) {
    int ascent = synth_metrics[i][0];
    int descent = synth_metrics[i][1];
    int line_h = ascent + descent;
    for (int size = SIZES_MIN; size <= SIZES_MAX; size++) {
      int y = editbox_caret_y(20, ascent, descent, size);
      ASSERT_TRUE(y >= 20);
      ASSERT_TRUE(y <= 20 + line_h);
    }
  }
  ASSERT_EQ_INT(editbox_caret_y(20, 0, 0, 20), 20);
}

TEST(caret_covers_the_baseline) {
  for (int size = SIZES_MIN; size <= SIZES_MAX; size++) {
    FontMetrics m = Platform_GetFontMetrics(size);
    int caret_h = m.ascent > 0 ? m.ascent : size;
    int top = editbox_caret_y(20, m.ascent, m.descent, size);
    int baseline = 20 + m.ascent;
    ASSERT_TRUE(top <= baseline);
    ASSERT_TRUE(top + caret_h >= baseline);
  }
}

TEST(centered_text_top_centers_the_line_box) {
  static const int heights[] = {16, 20, 40, 64};
  static const int lines[] = {8, 16, 23, 40};
  for (size_t i = 0; i < sizeof(heights) / sizeof(heights[0]); i++) {
    for (size_t j = 0; j < sizeof(lines) / sizeof(lines[0]); j++) {
      int top = text_centered_top(10, heights[i], lines[j]);
      int got = top + lines[j] / 2;
      int want = 10 + heights[i] / 2;
      ASSERT_TRUE(abs(got - want) <= 1);
    }
  }
}

TEST(layout_dump_for_cross_platform_diffing) {
  saved_font_size = FontSize;
  TEST_TEARDOWN(restore_font_size);
  char path[1024];
  snprintf(path, sizeof(path), "%s/layout_dump.txt", TEST_BUILD_DIR);
  FILE *f = fopen(path, "wb");
  ASSERT_TRUE(f != NULL);
  fprintf(f, "# Skald text layout dump\n");
  fprintf(f, "# platform: %s\n", layout_dump_platform());
  fprintf(f, "# font: %s\n", UsedFont ? UsedFont : "");
  fprintf(f, "# live columns: size ascent descent leading line_height row_height"
             " list_top caret_height edit_height editbox_caret\n");
  int lines_written = 0;
  for (int size = SIZES_MIN; size <= SIZES_MAX; size++) {
    FontSize = size;
    FontMetrics m = Platform_GetFontMetrics(size);
    fprintf(f, "live %d %d %d %d %d %d %d %d %d %d\n", size, m.ascent,
            m.descent, m.leading, m.line_height, prompt_row_height(),
            prompt_list_top(), prompt_caret_height(),
            prompt_custom_edit_height(),
            editbox_caret_y(PROMPT_EDIT_INSET, m.ascent, m.descent, size));
    lines_written++;
  }
  fprintf(f, "# synth columns: ascent descent line_height caret_y"
             " centered_top(y=10 h=40)\n");
  for (size_t i = 0; i < sizeof(synth_metrics) / sizeof(synth_metrics[0]); i++) {
    int ascent = synth_metrics[i][0];
    int descent = synth_metrics[i][1];
    int line_h = ascent + descent;
    fprintf(f, "synth %d %d %d %d %d\n", ascent, descent, line_h,
            editbox_caret_y(20, ascent, descent, 20),
            text_centered_top(10, 40, line_h));
    lines_written++;
  }
  fclose(f);
  ASSERT_EQ_INT(lines_written,
                (SIZES_MAX - SIZES_MIN + 1) +
                    (int)(sizeof(synth_metrics) / sizeof(synth_metrics[0])));
}

int main(void) {
  saved_font_size = FontSize;
  RUN(font_metrics_are_internally_consistent);
  RUN(font_metrics_are_monotonic);
  RUN(line_height_api_matches_font_metrics);
  RUN(text_layout_metrics_match_geometry);
  RUN(list_starts_below_the_edit_text);
  RUN(row_height_exceeds_the_line_box);
  RUN(caret_stays_within_the_line_box);
  RUN(centered_text_top_centers_the_line_box);
  RUN(caret_covers_the_baseline);
  RUN(layout_dump_for_cross_platform_diffing);
  FontSize = saved_font_size;
  return TEST_SUMMARY() != 0 ? 1 : 0;
}
