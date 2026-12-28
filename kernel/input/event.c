/*
 * FIXME: this queue implementation is not safe
 * If input_event_push and input_event_poll can run concurrently (e.g. with
 * interrupts) plain reads and writes to queue_head and queue_tail can race
 */

#include "event.h"

#define ADVANCE(x) (((x) + 1u) & 0x7Fu)

struct input_event event_queue[128]; /* = {0};*/
uint8_t queue_head = 0; /* next write position */
uint8_t queue_tail = 0; /* next read positon */

int input_event_push(const struct input_event* event) {
  if (event == 0) {
    return -1;
  }
  uint8_t next = ADVANCE(queue_head);
  if (next == queue_tail) {
    return -1; // TODO overflow counter
  }
  event_queue[queue_head] = *event;
  queue_head = next;
  return 0;
}

int input_event_poll(struct input_event* event) {
  if (event == 0 || queue_tail == queue_head) {
    return -1;
  }
  *event = event_queue[queue_tail];
  queue_tail = ADVANCE(queue_tail);
  return 0;
}
