#include "test.h"
#include "core/skapi.h"
#include "core/scroll_area.h"
#include "core/window_manager.h"
#include "helpers/helpers_input_state.h"

TEST(scroll_event_queue_roundtrip) {
  sk_mouse_wheel_queue_clear();
  ScrollEvent a = {0};
  a.x = 10;
  a.y = 20;
  a.dy = -1;
  a.mods = 3;
  global_scroll_push(&a);
  ScrollEvent b = {0};
  b.x = 30;
  b.y = 40;
  b.dx = 2;
  global_scroll_push(&b);

  ASSERT_EQ_INT(sk_mouse_wheel_queue_len(), 2);
  SkScrollEvent ev = {0};
  ASSERT_TRUE(sk_mouse_wheel_poll(&ev));
  ASSERT_EQ_INT(ev.x, 10);
  ASSERT_EQ_INT(ev.y, 20);
  ASSERT_EQ_INT(ev.dy, -1);
  ASSERT_EQ_INT(ev.mods, 3);
  ASSERT_TRUE(sk_mouse_wheel_poll(&ev));
  ASSERT_EQ_INT(ev.dx, 2);
  ASSERT_FALSE(sk_mouse_wheel_poll(&ev));
}

TEST(scroll_area_wheel_clamps_offset) {
  sk_draw_set_offset(SK_POS(0, 0));
  int off_y = 0;
  SkScrollSpec spec = {
      .name = "test-scroll-area",
      .x = 0,
      .y = 0,
      .w = 100,
      .h = 100,
      .content_w = 0,
      .content_h = 500,
      .off_y = &off_y,
      .wheel_px = 48,
  };
  ASSERT_TRUE(ski_scroll_area_begin(&spec));
  ASSERT_EQ_INT(off_y, 0);
  ScrollWheelDispatch wheel = {.root_x = 10, .root_y = 10, .dy = 1};
  ASSERT_TRUE(scroll_area_dispatch_wheel(&wheel));
  ASSERT_EQ_INT(off_y, 48);
  wheel.dy = 100;
  ASSERT_TRUE(scroll_area_dispatch_wheel(&wheel));
  ASSERT_EQ_INT(off_y, 400);
  wheel.dy = -100;
  ASSERT_TRUE(scroll_area_dispatch_wheel(&wheel));
  ASSERT_EQ_INT(off_y, 0);
  wheel.root_x = 500;
  wheel.root_y = 500;
  wheel.dy = 1;
  ASSERT_FALSE(scroll_area_dispatch_wheel(&wheel));
  sk_scroll_area_end();
  SkPos off = sk_draw_get_offset();
  ASSERT_EQ_INT(off.x, 0);
  ASSERT_EQ_INT(off.y, 0);
}

TEST(scroll_area_wheel_ignores_stale_popup) {
  sk_draw_set_offset(SK_POS(0, 0));
  int off_y = 0;
  SkScrollSpec spec = {
      .name = "stale-popup-scroll",
      .x = 0,
      .y = 0,
      .w = 100,
      .h = 100,
      .content_h = 500,
      .off_y = &off_y,
      .wheel_px = 48,
  };
  ASSERT_TRUE(ski_scroll_area_begin(&spec));

  Popup stale = {0};
  ScrollWheelDispatch wheel = {
      .top = &stale, .root_x = 10, .root_y = 10, .dy = 1};
  ASSERT_FALSE(scroll_area_dispatch_wheel(&wheel));
  ASSERT_EQ_INT(off_y, 0);
  wheel.top = NULL;
  ASSERT_TRUE(scroll_area_dispatch_wheel(&wheel));
  ASSERT_EQ_INT(off_y, 48);

  sk_scroll_area_end();
}

int main(void) {
  RUN(scroll_event_queue_roundtrip);
  RUN(scroll_area_wheel_clamps_offset);
  RUN(scroll_area_wheel_ignores_stale_popup);
  return TEST_SUMMARY() != 0 ? 1 : 0;
}
