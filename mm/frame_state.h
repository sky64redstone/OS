#ifndef MM_FRAME_STATE_H
  #define MM_FRAME_STATE_H

  #include <stdint.h>

  enum frame_state {
    FRAME_STATE_FREE = 0,
    FRAME_STATE_UNAVAILABLE = 1,
    FRAME_STATE_INVALID = 2,
    FRAME_STATE_ALLOCATED = 3
  };

  static inline enum frame_state frame_state_from_bitmaps(
    const uint32_t* frame_bitmap,
    const uint32_t* allocated_bitmap,
    uint32_t frame
  ) {
    const uint32_t word_index = frame >> 5;
    const uint32_t bit_index = frame & 31u;
    const uint32_t mask = 1u << bit_index;

    const unsigned int used = (frame_bitmap[word_index] & mask) != 0u;
    const unsigned int allocated = (allocated_bitmap[word_index] & mask) != 0u;

    return (enum frame_state)(used | (allocated << 1));
  }

  static inline const char* frame_state_string(enum frame_state state) {
    return state == FRAME_STATE_FREE ?   "free" :
      state == FRAME_STATE_UNAVAILABLE ? "unavailable" :
      state == FRAME_STATE_ALLOCATED ?   "allocated" :
                                         "invalid state";
  }

#endif
