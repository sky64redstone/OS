/*
 * Host-side testing.
 */

#include <stdint.h>
#include <stdio.h>

#include "mm/frame_state.h"

int main(void) {
  uint32_t frame;
  unsigned int expected;

  /*
   * Test three bitmap words
   *
   * For every frame, test all four possible states.
   */
  for (frame = 0; frame < 96u; frame++) {
    const uint32_t word_index = frame >> 5;
    const uint32_t mask = 1u << (frame & 31u);

    for (expected = 0; expected < 4u; expected++) {
      uint32_t frame_bitmap[3] = {
        UINT32_MAX, UINT32_MAX, UINT32_MAX
      };

      uint32_t allocated_bitmap[3] = {
        UINT32_MAX, UINT32_MAX, UINT32_MAX
      };

      enum frame_state actual;

      /*
       * Clear the bit we're testing.
       * All other bits remain set to detect incorrect bit selection.
       */
      frame_bitmap[word_index] &= ~mask;
      allocated_bitmap[word_index] &= ~mask;

      /*
       * Set the bits according to the expected state.
       */
      if ((expected & 1u) != 0u) {
        frame_bitmap[word_index] |= mask;
      }

      if ((expected & 2u) != 0u) {
        allocated_bitmap[word_index] |= mask;
      }

      actual = frame_state_from_bitmaps(
        frame_bitmap,
        allocated_bitmap,
        frame
      );

      if (actual != (enum frame_state)expected) {
        fprintf(
          stderr,
          "FAIL: frame %u, expected %u, got %u\n",
          frame,
          expected,
          (unsigned int)actual
        );

        return 1;
      }
    }
  }

  printf("PASS: frame state tests\n");

  return 0;
}
