/*
 * Generic input event definitions.
 */

#ifndef KERNEL_INPUT_EVENT
  #define KERNEL_INPUT_EVENT

  #include <stdint.h>

  /**************************************
  * Event queue interface              *
  **************************************/

  struct input_event;

  int input_event_push(const struct input_event* event);

  int input_event_poll(struct input_event* event);



  /**************************************
  * Event definitions                  *
  **************************************/

  /* key event */

  enum input_key_action {
    INPUT_KEY_PRESSED,
    INPUT_KEY_REPEATED,
    INPUT_KEY_RELEASED
  };

  struct input_key_event {
    uint16_t keycode;
    enum input_key_action action;
    uint32_t modifiers; /* modifiers after applying the event */
    uint32_t unicode;
  };

  /* input event */

  enum input_event_type {
    INPUT_EVENT_KEY,
    INPUT_EVENT_MOUSE
  };

  struct input_event {
    enum input_event_type type;
    /*struct device* device_id;*/

    union {
      struct input_key_event key;
    };
  };

#endif
