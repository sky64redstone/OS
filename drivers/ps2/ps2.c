#include <stdint.h>

#include "drivers/ports.h"
#include "kernel/device.h"

/* I/O ports */
#define PS2_DATA_PORT    0x60
#define PS2_STATUS_PORT  0x64
#define PS2_COMMAND_PORT 0x64

/* Status register bits */
#define PS2_STATUS_OUTPUT_FULL (1u << 0)
#define PS2_STATUS_INPUT_FULL  (1u << 1)
#define PS2_STATUS_TIMEOUT     (1u << 6)
#define PS2_STATUS_PARITY      (1u << 7)

/* Controller commands */
#define PS2_CMD_READ_CONFIG   0x20
#define PS2_CMD_WRITE_CONFIG  0x60
#define PS2_CMD_DISABLE_PORT1 0xAD
#define PS2_CMD_ENABLE_PORT1  0xAE
#define PS2_CMD_DISABLE_PORT2 0xA7
#define PS2_CMD_ENABLE_PORT2  0xA8
#define PS2_CMD_SELF_TEST     0xAA
#define PS2_CMD_TEST_PORT1    0xAB
#define PS2_CMD_TEST_PORT2    0xA9

/* Keyboard responses */
#define PS2_KBD_ACK    0xFA
#define PS2_KBD_RESEND 0xFE
#define PS2_KBD_BAT_OK 0xAA

/* Maximum polling iterations */
#define PS2_TIMEOUT 100000u

/* Configuration byte */
#define PS2_CONFIG_IRQ1            (1u << 0)
#define PS2_CONFIG_IRQ2            (1u << 1)
#define PS2_CONFIG_CLOCK1_DISABLED (1u << 4)
#define PS2_CONFIG_CLOCK2_DISABLED (1u << 5)
#define PS2_CONFIG_TRANSLATION     (1u << 6)

static uint8_t ps2_config;
static int ps2_second_port_present;
static int ps2_second_port_usable;

/* Device resources */

struct resource ps2_keyboard_resources[] = {
  {
    .start = PS2_DATA_PORT,
    .end = PS2_DATA_PORT,
    .flags = RESOURCE_IO
  },
  {
    .start = PS2_COMMAND_PORT,
    .end = PS2_COMMAND_PORT,
    .flags = RESOURCE_IO
  },
  {
    .start = 1,
    .end = 1,
    .flags = RESOURCE_IRQ
  }
};

struct device ps2_keyboard_device = {
  .name = "ps2-keyboard.0",
  .compatible = "pc,ps2-keyboard",
  .resources = ps2_keyboard_resources,
  .resource_count =
    sizeof(ps2_keyboard_resources) /
    sizeof(ps2_keyboard_resources[0]),
  .driver = 0,
  .driver_data = 0,
  .registered = 0
};

/*
 * Wait until the controller input buffer is empty.
 */
static int ps2_wait_input_empty(void) {
  for (uint32_t i = 0; i < PS2_TIMEOUT; i++) {
    uint8_t status = port_read8(PS2_STATUS_PORT);

    if (status == 0xFF) {
      return -1;
    }

    if ((status & PS2_STATUS_INPUT_FULL) == 0) {
      return 0;
    }
  }

  return -1;
}

/*
 * Wait for a byte in the controller output buffer.
 */
static int ps2_read_output(uint8_t* value) {
  if (value == 0) {
    return -1;
  }

  for (uint32_t i = 0; i < PS2_TIMEOUT; i++) {
    uint8_t status = port_read8(PS2_STATUS_PORT);

    if (status == 0xFF) {
      return -1;
    }

    if (status & PS2_STATUS_OUTPUT_FULL) {
      uint8_t data = port_read8(PS2_DATA_PORT);

      if (status & (PS2_STATUS_TIMEOUT | PS2_STATUS_PARITY)) {
        return -1;
      }

      *value = data;
      return 0;
    }
  }

  return -1;
}

/*
 * Discard pending data from the output buffer.
 */
static int ps2_flush_output(void) {
  for (uint32_t i = 0; i < PS2_TIMEOUT; i++) {
    uint8_t status = port_read8(PS2_STATUS_PORT);

    if (status == 0xFF) {
      return -1;
    }

    if ((status & PS2_STATUS_OUTPUT_FULL) == 0) {
      return 0;
    }

    (void)port_read8(PS2_DATA_PORT);
  }

  return -1;
}

/*
 * Send a command to the PS/2 controller.
 */
static int ps2_write_command(uint8_t command) {
  if (ps2_wait_input_empty() != 0) {
    return -1;
  }

  port_write8(PS2_COMMAND_PORT, command);
  return 0;
}

/*
 * Send data to the PS/2 controller/device.
 */
static int ps2_write_data(uint8_t data) {
  if (ps2_wait_input_empty() != 0) {
    return -1;
  }

  port_write8(PS2_DATA_PORT, data);
  return 0;
}

/*
 * Read the controller configuration byte.
 */
static int ps2_read_config(uint8_t* config) {
  if (ps2_write_command(PS2_CMD_READ_CONFIG) != 0) {
    return -1;
  }

  return ps2_read_output(config);
}

/*
 * Write the controller configuration byte.
 */
static int ps2_write_config(uint8_t config) {
  if (ps2_write_command(PS2_CMD_WRITE_CONFIG) != 0) {
    return -1;
  }

  if (ps2_write_data(config) != 0) {
    return -1;
  }

  ps2_config = config;
  return 0;
}

/*
 * Establish a known PS/2 controller configuration.
 *
 * Disables both ports, flushes pending output and disables
 * controller interrupts and translation.
 */
static int ps2_controller_setup() {
  /* Disable both PS/2 ports. */
  if (ps2_write_command(PS2_CMD_DISABLE_PORT1) != 0) {
    return -1;
  }

  if (ps2_write_command(PS2_CMD_DISABLE_PORT2) != 0) {
    return -1;
  }

  /* Flush pending output. */
  if (ps2_flush_output() != 0) {
    return -1;
  }

  /* Read current configuration. */
  if (ps2_read_config(&ps2_config) != 0) {
    return -1;
  }

  /*
   * Disable interrupts and translation.
   * Clear reserved bits.
   *
   * Preserve the clock-disable bits because both ports
   * were disabled above.
   */
  ps2_config &= (uint8_t)~(
    PS2_CONFIG_IRQ1 |
    PS2_CONFIG_IRQ2 |
    PS2_CONFIG_TRANSLATION |
    (1u << 3) |
    (1u << 7)
  );

  return ps2_write_config(ps2_config);
}

/*
 * Detect whether the controller supports a second channel.
 *
 * Returns:
 *   0  - Detection successful
 *  -1  - Communication error
 *
 * The result is written to *present:
 *   0  - Controller does not support a second channel
 *   1  - Second channel is supported
 */
static int ps2_controller_detect_second_port(int* present) {
  uint8_t config;

  if (present == 0) {
    return -1;
  }

  *present = 0;

  /* Enable second port. */
  if (ps2_write_command(PS2_CMD_ENABLE_PORT2) != 0) {
    return -1;
  }

  /* Read configuration byte. */
  if (ps2_read_config(&config) != 0) {
    (void)ps2_write_command(PS2_CMD_DISABLE_PORT2);
    return -1;
  }

  /* Check whether the second channel was enabled. */
  *present = (config & PS2_CONFIG_CLOCK2_DISABLED) == 0;

  /* Disable second port again. */
  if (ps2_write_command(PS2_CMD_DISABLE_PORT2) != 0) {
    return -1;
  }

  /*
   * Only modify the second-channel interrupt bit if
   * the controller actually supports a second channel.
   *
   * Preserve the clock-disabled state established by 0xA7.
   */
  if (*present) {
    if (ps2_read_config(&config) != 0) {
      return -1;
    }

    config &= (uint8_t)~PS2_CONFIG_IRQ2;

    if (ps2_write_config(config) != 0) {
      return -1;
    }
  }

  return 0;
}

/*
 * Test the second PS/2 interface.
 *
 * Returns 0 on success, -1 otherwise.
 */
static int ps2_controller_test_second_port() {
  uint8_t response;

  if (ps2_write_command(PS2_CMD_TEST_PORT2) != 0) {
    return -1;
  }

  if (ps2_read_output(&response) != 0) {
    return -1;
  }

  return response == 0x00 ? 0 : -1;
}

/*
 * Initialize and test the PS/2 controller.
 *
 * Only the first channel is supported for now.
 */
static int ps2_controller_init() {
  uint8_t response;

  /* Establish initial controller configuration. */
  if (ps2_controller_setup() != 0) {
    return -1;
  }

  /* Test controller. */
  if (ps2_write_command(PS2_CMD_SELF_TEST) != 0) {
    return -1;
  }

  if (ps2_read_output(&response) != 0 || response != 0x55) {
    return -1;
  }

  /*
   * Self-test may have reset controller configuration.
   * Re-establish our configuration.
   */
  if (ps2_controller_setup() != 0) {
    return -1;
  }

  /* Detect second channel. */
  if (ps2_controller_detect_second_port(&ps2_second_port_present) != 0) {
    return -1;
  }

  /* Test second channel if available. */
  ps2_second_port_usable = 0;

  if (ps2_second_port_present) {
    if (ps2_controller_test_second_port() == 0) {
      ps2_second_port_usable = 1;
    }
  }

  /* Test first PS/2 interface. */
  if (ps2_write_command(PS2_CMD_TEST_PORT1) != 0) {
    return -1;
  }

  if (ps2_read_output(&response) != 0 || response != 0x00) {
    return -1;
  }

  /* Enable first PS/2 port. */
  if (ps2_write_command(PS2_CMD_ENABLE_PORT1) != 0) {
    return -1;
  }

  /* Finish controller setup. */
  ps2_config &= (uint8_t)~(
    PS2_CONFIG_IRQ1 |
    PS2_CONFIG_IRQ2 |
    PS2_CONFIG_TRANSLATION |
    PS2_CONFIG_CLOCK1_DISABLED
  );

  if (ps2_write_config(ps2_config) != 0) {
    return -1;
  }

  return 0;
}

/*
 * Send a command to the keyboard and wait for ACK.
 * Retry when the keyboard requests a resend.
 */
static int ps2_keyboard_command(uint8_t command) {
  for (uint32_t retry = 0; retry < 3; retry++) {
    uint8_t response;

    if (ps2_write_data(command) != 0) {
      return -1;
    }

    if (ps2_read_output(&response) != 0) {
      return -1;
    }

    if (response == PS2_KBD_ACK) {
      return 0;
    }

    if (response != PS2_KBD_RESEND) {
      return -1;
    }
  }

  return -1;
}

/*
 * Reset the keyboard and configure scan code set 1.
 */
static int ps2_keyboard_init(void) {
  uint8_t first;
  uint8_t second;

  /* Reset keyboard. */
  if (ps2_write_data(0xFF) != 0) {
    return -1;
  }

  /* Expect ACK and successful self-test response. */
  if (ps2_read_output(&first) != 0) {
    return -1;
  }

  if (ps2_read_output(&second) != 0) {
    return -1;
  }

  if (!(
    (first == PS2_KBD_ACK && second == PS2_KBD_BAT_OK) ||
    (first == PS2_KBD_BAT_OK && second == PS2_KBD_ACK)
  )) {
    return -1;
  }

  /* Disable keyboard scanning while configuring it. */
  if (ps2_keyboard_command(0xF5) != 0) {
    return -1;
  }

  /* Select scan code set 1. */
  if (ps2_keyboard_command(0xF0) != 0) {
    return -1;
  }

  if (ps2_keyboard_command(0x01) != 0) {
    return -1;
  }

  return 0;
}

/*
 * Initialize the PS/2 bus and register the keyboard device.
 */
int ps2_bus_init(void) {
  int result;

  /* Initialize the controller first. */
  result = ps2_controller_init();

  if (result != 0) {
    return result;
  }

  /* Initialize the keyboard. */
  result = ps2_keyboard_init();

  if (result != 0) {
    return result;
  }

  /*
   * Registering the device invokes ps2_keyboard_probe().
   * That function registers the IRQ handler.
   */
  result = device_register(&ps2_keyboard_device);

  if (result != 0) {
    return result;
  }

  /*
   * device_register() currently returns success even if
   * the driver probe failed. Check whether binding succeeded.
   */
  if (ps2_keyboard_device.driver == 0) {
    device_unregister(&ps2_keyboard_device);
    return -1;
  }

  /*
   * Enable keyboard scanning now that the IRQ handler exists.
   * Controller IRQ1 is still disabled, so read the ACK by polling.
   */
  result = ps2_keyboard_command(0xF4);

  if (result != 0) {
    device_unregister(&ps2_keyboard_device);
    return result;
  }

  /*
   * Finally enable IRQ1 in the controller.
   */
  ps2_config |= PS2_CONFIG_IRQ1;

  result = ps2_write_config(ps2_config);

  if (result != 0) {
    device_unregister(&ps2_keyboard_device);
    return result;
  }

  return 0;
}
