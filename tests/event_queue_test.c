#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kernel/input/event.h"

static int same_event(const struct input_event *a, const struct input_event *b) {
  return memcmp(a, b, sizeof(*a)) == 0;
}

static void fail(const char *message) {
  fprintf(stderr, "FAIL: %s\n", message);
  exit(EXIT_FAILURE);
}

int main() {
  struct input_event event = {0};
  struct input_event received = {0};

  /* Empty queue should reject a poll. */
  if (input_event_poll(&received) != -1)
    fail("poll on empty queue should fail");

  /* Null pointers should be rejected. */
  if (input_event_push(NULL) != -1)
    fail("push with NULL should fail");
  if (input_event_poll(NULL) != -1)
    fail("poll with NULL should fail");

  /*
   * Fill the queue without assuming its capacity.
   * A successful push count is the usable capacity.
   */
  size_t count = 0;
  while (input_event_push(&event) == 0)
    ++count;

  if (count == 0)
    fail("queue rejected the first event");

  /* Once full, another push should fail. */
  if (input_event_push(&event) != -1)
    fail("push to full queue should fail");

  /* Drain exactly the number of events accepted. */
  for (size_t i = 0; i < count; ++i) {
    if (input_event_poll(&received) != 0)
      fail("poll failed before all queued events were read");
    if (!same_event(&received, &event))
      fail("polled event differs from pushed event");
  }

  /* Queue should now be empty. */
  if (input_event_poll(&received) != -1)
    fail("poll after draining should fail");

  /* Confirm the queue can be reused after becoming empty. */
  if (input_event_push(&event) != 0)
    fail("push after draining failed");
  if (input_event_poll(&received) != 0)
    fail("poll after reusing queue failed");
  if (!same_event(&received, &event))
    fail("reused queue returned an incorrect event");
  if (input_event_poll(&received) != -1)
    fail("queue should be empty after reuse test");

  printf("PASS: queue accepted and returned %zu event(s)\n", count);
  return EXIT_SUCCESS;
}
