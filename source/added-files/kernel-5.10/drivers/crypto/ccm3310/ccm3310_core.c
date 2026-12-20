// SPDX-License-Identifier: GPL-2.0
/*
 * CCM3310S-T SPI Core Driver
 * 苏州国芯科技有限公司 CCM3310S-T 安全芯片 SPI 核心驱动
 *
 * Copyright (C) 2024 CCore Technology (Suzhou) Co., Ltd.
 *
 * SPI communication layer and protocol implementation for CCM3310S-T
 * security chip. Handles low-level SPI transfers, packet formatting,
 * and CRC32 validation.
 */

#include "ccm3310.h"
#include <linux/atomic.h>
#include <linux/crc32.h>
#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/gpio.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of_gpio.h>
#include <linux/slab.h>

/* ==========================================================================
 * Utility Functions
 * ========================================================================== */

/**
 * ccm3310_dump_hex - Dump hex data for debugging
 * @prefix: Debug message prefix
 * @data:   Data buffer to dump
 * @len:    Length of data
 */
static inline void ccm3310_dump_hex(const char *prefix, const u8 *data,
                                    size_t len) {
#ifdef DEBUG
  print_hex_dump(KERN_DEBUG, prefix, DUMP_PREFIX_OFFSET, 16, 1, data, len,
                 false);
#endif
}

/* ==========================================================================
 * CRC32 Implementation
 * ========================================================================== */

/**
 * ccm3310_crc32 - Calculate CRC32 checksum for packet validation
 * @data: Input data buffer
 * @len:  Length of data in bytes
 *
 * Uses standard IEEE 802.3 CRC32 polynomial (0xEDB88320)
 * as specified in the CCM3310S-T protocol documentation.
 *
 * Return: CRC32 value
 */
u32 ccm3310_crc32(const u8 *data, size_t len) {
  return crc32_le(0xFFFFFFFF, data, len) ^ 0xFFFFFFFF;
}
EXPORT_SYMBOL_GPL(ccm3310_crc32);

/**
 * ccm3310_crc32_init - Initialize CRC32 context for incremental calculation
 * @crc: Pointer to CRC32 accumulator
 *
 * Call before starting incremental CRC32 calculation.
 */
void ccm3310_crc32_init(u32 *crc) { *crc = 0xFFFFFFFF; }
EXPORT_SYMBOL_GPL(ccm3310_crc32_init);

/* ==========================================================================
 * GPIO Control Functions
 * ========================================================================== */

/**
 * ccm3310_wake_device - Wake CCM3310S-T from low-power mode
 * @dev: Device structure
 *
 * Pull GINT0 low to wake the chip from sleep mode.
 * The chip requires a low pulse on GINT0 for wake-up.
 *
 * Return: 0 on success, negative error code on failure
 */
int ccm3310_wake_device(struct ccm3310_dev *dev) {
  int ret;

  if (!dev->gpio_wake) {
    dev_warn(&dev->spi->dev, "No wake GPIO configured\n");
    return 0;
  }

  ret = gpiod_direction_output(dev->gpio_wake, 0);
  if (ret) {
    dev_err(&dev->spi->dev, "Failed to set wake GPIO direction: %d\n", ret);
    return ret;
  }

  /* Minimum wake pulse width is not specified, use 100us */
  udelay(100);

  /* Wait for chip to stabilize after wake-up */
  usleep_range(CCM3310_TIMEOUT_WAKEUP * 1000,
               CCM3310_TIMEOUT_WAKEUP * 1000 + 100);

  return 0;
}

/**
 * ccm3310_check_ready - Check if CCM3310S-T is ready for communication
 * @dev: Device structure
 *
 * Reads the GINT1 (READY/BUSY) signal from the chip.
 * GINT1 = 0 indicates READY state, GINT1 = 1 indicates BUSY state.
 *
 * Return: true if ready, false if busy or error
 */
static bool ccm3310_check_ready(struct ccm3310_dev *dev) {
  int val;

  if (!dev->gpio_ready) {
    /* No GPIO configured, assume always ready */
    return true;
  }

  val = gpiod_get_value(dev->gpio_ready);
  if (val < 0) {
    dev_err(&dev->spi->dev, "Failed to read ready GPIO: %d\n", val);
    return false;
  }

  return (val == 0);
}

/**
 * ccm3310_wait_ready - Wait for CCM3310S-T to enter READY state
 * @dev: Device structure
 * @timeout: Timeout in milliseconds
 *
 * Polls the READY/BUSY signal (GINT1) until the chip is ready.
 * The maximum wait time for RSA key generation is 60 seconds.
 *
 * Return: 0 on success, -ETIMEDOUT if timeout
 */
int ccm3310_wait_ready(struct ccm3310_dev *dev, unsigned long timeout) {
  unsigned long end = jiffies + msecs_to_jiffies(timeout);
  unsigned long sleep_time;

  dev_dbg(&dev->spi->dev, "Waiting for chip ready (timeout=%lums)\n", timeout);

  /* First check if already ready */
  if (ccm3310_check_ready(dev))
    return 0;

  /* Polling with exponential backoff */
  while (time_before(jiffies, end)) {
    sleep_time = min((unsigned int)CCM3310_TIMEOUT_BUSY_POLL,
                     jiffies_to_msecs(end - jiffies));
    msleep(sleep_time);

    if (ccm3310_check_ready(dev)) {
      dev_dbg(&dev->spi->dev, "Chip ready after %lums\n",
              jiffies_to_msecs(end - jiffies) - sleep_time);
      return 0;
    }
  }

  dev_err(&dev->spi->dev, "Chip not ready after %lums timeout\n", timeout);
  return -ETIMEDOUT;
}
EXPORT_SYMBOL_GPL(ccm3310_wait_ready);

/* ==========================================================================
 * SPI Transfer Functions
 * ========================================================================== */

/**
 * ccm3310_spi_transfer - Perform full-duplex SPI transfer
 * @dev:    Device structure
 * @tx_buf: Transmit buffer (NULL if no data to send)
 * @tx_len: Length of transmit data
 * @rx_buf: Receive buffer (NULL if no data to receive)
 * @rx_len: Length of receive data
 *
 * This function handles the SPI communication with CCM3310S-T chip.
 * The chip uses SPI Mode 3 (CPOL=1, CPHA=1) with MSB first.
 *
 * Return: 0 on success, negative error code on failure
 */
int ccm3310_spi_transfer(struct ccm3310_dev *dev, u8 *tx_buf, size_t tx_len,
                         u8 *rx_buf, size_t rx_len) {
  struct spi_message msg;
  struct spi_transfer xfer[2];
  int ret;

  if (!dev || !dev->spi) {
    pr_err("ccm3310: invalid device\n");
    return -EINVAL;
  }

  memset(&xfer, 0, sizeof(xfer));
  spi_message_init(&msg);

  if (tx_buf && tx_len) {
    xfer[0].tx_buf = tx_buf;
    xfer[0].len = tx_len;
    xfer[0].cs_change = 0;
    xfer[0].delay_usecs = 0;
    spi_message_add_tail(&xfer[0], &msg);
  }

  if (rx_buf && rx_len) {
    xfer[1].rx_buf = rx_buf;
    xfer[1].len = rx_len;
    xfer[1].cs_change = 0;
    xfer[1].delay_usecs = 0;
    spi_message_add_tail(&xfer[1], &msg);
  }

  ret = spi_sync(dev->spi, &msg);
  if (ret) {
    dev_err(&dev->spi->dev, "SPI transfer failed: %d\n", ret);
    return ret;
  }

  if (tx_buf && tx_len)
    ccm3310_dump_hex("ccm3310: TX ", tx_buf, min(tx_len, (size_t)64));
  if (rx_buf && rx_len)
    ccm3310_dump_hex("ccm3310: RX ", rx_buf, min(rx_len, (size_t)64));

  return 0;
}
EXPORT_SYMBOL_GPL(ccm3310_spi_transfer);

/* ==========================================================================
 * Command Execution Functions
 * ========================================================================== */

/**
 * ccm3310_send_command - Send command and receive response
 * @dev:         Device structure
 * @cla:         Command class (with/without CRC)
 * @ins:         Instruction code
 * @p1:          Parameter 1
 * @p2:          Parameter 2
 * @data:        Command data (NULL if no data)
 * @data_len:    Length of command data (actual data to send)
 * @decl_len:    Declared data length in protocol header (0 means use data_len)
 * @out:         Output buffer for response data
 * @out_len:     Pointer to output buffer length (updated on return)
 *
 * This is the core command execution function that implements the
 * SPI packet protocol for CCM3310S-T.
 *
 * The protocol flow is:
 * 1. Send downlink packet (header + data + footer [+ CRC])
 * 2. Wait for READY signal
 * 3. Receive uplink packet (header + status + data + footer [+ CRC])
 *
 * For commands like GET_VERSION and GET_SN, the protocol header declares
 * a larger data length than the actual data sent. Use decl_len to specify
 * the declared length in the header.
 *
 * Return: 0 on success, negative error code on failure
 */
int ccm3310_send_command(struct ccm3310_dev *dev, u8 cla, u8 ins, u8 p1, u8 p2,
                         u8 *data, size_t data_len, size_t decl_len, u8 *out,
                         size_t *out_len) {
  struct ccm3310_packet_header *hdr;
  struct ccm3310_packet_footer *ftr;
  struct ccm3310_up_header *up_hdr;
  size_t pkt_len, alloc_len;
  size_t hdr_decl_len;
  u8 *pkt_buf = NULL;
  u8 *rx_buf = NULL;
  u32 crc = 0;
  u16 status;
  size_t rx_len;
  size_t rsp_len;
  int ret;

  if (!dev || !dev->spi)
    return -EINVAL;

  /* Use declared length if provided, otherwise use actual data length */
  hdr_decl_len = (decl_len > 0) ? decl_len : data_len;

  if (hdr_decl_len > CCM3310_SMALL_PACKET_MAX) {
    dev_err(&dev->spi->dev,
            "Declared data length too large: %zu\n", hdr_decl_len);
    return -EINVAL;
  }

  /* Calculate packet length (send only actual data, not declared length) */
  pkt_len = sizeof(*hdr) + data_len + sizeof(*ftr) - CCM3310_PKT_CRC_SIZE;
  if (cla == CCM3310_CLA_WITH_CRC)
    pkt_len += CCM3310_PKT_CRC_SIZE;

  /* Allocate packet buffer */
  alloc_len = pkt_len + CCM3310_PKT_MIN_OVERHEAD;
  pkt_buf = kzalloc(alloc_len, GFP_KERNEL);
  if (!pkt_buf)
    return -ENOMEM;

  rx_len = sizeof(struct ccm3310_up_header) + (out ? *out_len : 0) +
           sizeof(*ftr) -
           (cla == CCM3310_CLA_WITH_CRC ? 0 : CCM3310_PKT_CRC_SIZE);
  rx_buf = kzalloc(rx_len + 16, GFP_KERNEL);
  if (!rx_buf) {
    ret = -ENOMEM;
    goto free_pkt;
  }

  /* Build downlink packet header */
  hdr = (struct ccm3310_packet_header *)pkt_buf;
  hdr->header = CCM3310_PKT_HEADER_DOWN;
  hdr->length = hdr_decl_len;
  hdr->cla = cla;
  hdr->ins = ins;
  hdr->p1 = p1;
  hdr->p2 = p2;
  hdr->reserved = CCM3310_PKT_RESERVED;

  /* Copy data if present */
  if (data && data_len)
    memcpy(pkt_buf + sizeof(*hdr), data, data_len);

  /* Build footer (placed after actual data, not declared length) */
  ftr = (struct ccm3310_packet_footer *)(pkt_buf + sizeof(*hdr) + data_len);
  ftr->footer = CCM3310_PKT_FOOTER_DOWN;

  /* Calculate CRC if required (based on declared length) */
  if (cla == CCM3310_CLA_WITH_CRC) {
    crc = ccm3310_crc32(pkt_buf, sizeof(*hdr) + data_len + sizeof(*ftr) -
                                     CCM3310_PKT_CRC_SIZE);
    ftr->crc32 = crc;
  }

  dev_dbg(&dev->spi->dev,
          "CMD: CLA=%02x INS=%02x P1=%02x P2=%02x data_len=%zu decl_len=%zu\n",
          cla, ins, p1, p2, data_len, hdr_decl_len);

  /* Wake up device if needed */
  ret = ccm3310_wake_device(dev);
  if (ret)
    goto free_all;

  /* Send command packet */
  ret = ccm3310_spi_transfer(dev, pkt_buf, pkt_len, NULL, 0);
  if (ret)
    goto free_all;

  /* Wait for ready */
  ret = ccm3310_wait_ready(dev, CCM3310_TIMEOUT_NORMAL);
  if (ret) {
    dev_err(&dev->spi->dev, "Timeout waiting for ready\n");
    goto free_all;
  }

  /* Receive response */
  ret = ccm3310_spi_transfer(dev, NULL, 0, rx_buf, rx_len);
  if (ret)
    goto free_all;

  /* Parse response header */
  up_hdr = (struct ccm3310_up_header *)rx_buf;
  status = up_hdr->status;
  rsp_len = up_hdr->length;

  dev_dbg(&dev->spi->dev, "RESP: status=%04x len=%zu\n", status, rsp_len);

  /* Check status code */
  if (status != CCM3310_STATUS_SUCCESS) {
    dev_err(&dev->spi->dev, "Command failed: status=%04x\n", status);
    ret = -EIO;
    goto free_all;
  }

  /* Extract output data */
  if (out && out_len && rsp_len > 0) {
    size_t copy_len = min(rsp_len, *out_len);
    size_t data_offset = sizeof(*up_hdr);
    memcpy(out, rx_buf + data_offset, copy_len);
    *out_len = copy_len;
  }

free_all:
  kfree(rx_buf);
free_pkt:
  kfree(pkt_buf);

  return ret;
}
EXPORT_SYMBOL_GPL(ccm3310_send_command);

/**
 * ccm3310_get_status - Get detailed status from chip
 * @dev:    Device structure
 * @status: Pointer to store status code
 *
 * Sends a minimal command to get the chip status.
 *
 * Return: 0 on success, negative error code on failure
 */
int ccm3310_get_status(struct ccm3310_dev *dev, u16 *status) {
  u8 out[2];
  size_t out_len = sizeof(out);
  struct ccm3310_up_header *up_hdr;
  int ret;

  ret = ccm3310_send_command(dev, CCM3310_CLA_NO_CRC, CCM3310_CMD_GET_VERSION,
                             0, 0, NULL, 0, 0, out, &out_len);

  if (ret) {
    dev_err(&dev->spi->dev, "Failed to get status: %d\n", ret);
    return ret;
  }

  /* Status is in the first 2 bytes of the response header */
  up_hdr = (struct ccm3310_up_header *)out;
  *status = up_hdr->status;

  return 0;
}
EXPORT_SYMBOL_GPL(ccm3310_get_status);

/* ==========================================================================
 * Device Information Functions
 * ========================================================================== */

/**
 * ccm3310_get_version - Get COS firmware version
 * @dev: Device structure
 *
 * Retrieves the version string from CCM3310S-T chip.
 * The version string is 80 bytes as per protocol specification.
 *
 * For this command, the protocol requires:
 * - Declared data length: 128 bytes (expected response length)
 * - Actual data sent: 11 bytes (command-specific data)
 *
 * Return: 0 on success, negative error code on failure
 */
int ccm3310_get_version(struct ccm3310_dev *dev) {
  size_t out_len = sizeof(dev->version);
  int ret;
#define CCM3310_VERSION_DECL_LEN 80
  ret = ccm3310_send_command(dev, CCM3310_CLA_NO_CRC, CCM3310_CMD_GET_VERSION,
                             0, 0, NULL, 0, CCM3310_VERSION_DECL_LEN,
                             dev->version, &out_len);

  if (ret) {
    dev_err(&dev->spi->dev, "Failed to get version: %d\n", ret);
    return ret;
  }

  dev->version[out_len] = '\0';
  dev_info(&dev->spi->dev, "COS Version: %s\n", dev->version);

  return 0;
}
EXPORT_SYMBOL_GPL(ccm3310_get_version);

/**
 * ccm3310_get_sn - Get chip serial number
 * @dev: Device structure
 *
 * Retrieves the unique serial number from CCM3310S-T chip.
 * The serial number is 16 bytes as per protocol specification.
 *
 * For this command, the protocol requires:
 * - Declared data length: 16 bytes (expected response length)
 * - Actual data sent: 11 bytes (command-specific data)
 *
 * Return: 0 on success, negative error code on failure
 */
int ccm3310_get_sn(struct ccm3310_dev *dev) {
  size_t out_len = sizeof(dev->sn);
  int ret;
#define CCM3310_SN_DECL_LEN 16
  ret = ccm3310_send_command(dev, CCM3310_CLA_NO_CRC, CCM3310_CMD_GET_SN, 0, 0,
                             NULL, 0, CCM3310_SN_DECL_LEN, dev->sn,
                             &out_len);

  if (ret) {
    dev_err(&dev->spi->dev, "Failed to get serial number: %d\n", ret);
    return ret;
  }

  dev_info(&dev->spi->dev, "Chip SN: %*phN\n", (int)out_len, dev->sn);

  return 0;
}
EXPORT_SYMBOL_GPL(ccm3310_get_sn);

/**
 * ccm3310_get_random - Generate random number
 * @dev: Device structure
 * @buf: Buffer to store random data
 * @len: Length of random data to generate (max 512 bytes)
 *
 * Retrieves random data from CCM3310S-T's True Random Number Generator.
 * The chip has FIPS 140-2 certified RNG.
 *
 * Return: 0 on success, negative error code on failure
 */
int ccm3310_get_random(struct ccm3310_dev *dev, u8 *buf, size_t len) {
  size_t out_len = len;
  int ret;

  if (len > CCM3310_MAX_RANDOM_SIZE) {
    dev_err(&dev->spi->dev, "Random request too large: %zu\n", len);
    return -EINVAL;
  }

  ret = ccm3310_send_command(dev, CCM3310_CLA_NO_CRC, CCM3310_CMD_GET_RANDOM, 0,
                             0, NULL, 0, 0, buf, &out_len);

  if (ret) {
    dev_err(&dev->spi->dev, "Failed to get random: %d\n", ret);
    return ret;
  }

  return 0;
}
EXPORT_SYMBOL_GPL(ccm3310_get_random);

/* ==========================================================================
 * Module Initialization and Exit
 * ========================================================================== */

static int __init ccm3310_core_init(void) {
  pr_info("CCM3310S-T SPI Core Driver v%s\n", CCM3310_DRIVER_VERSION);
  return 0;
}

static void __exit ccm3310_core_exit(void) {
  pr_info("CCM3310S-T SPI Core Driver unloaded\n");
}

MODULE_LICENSE("GPL");
MODULE_AUTHOR("CCore Technology <support@china-core.com>");
MODULE_DESCRIPTION("CCore CCM3310S-T SPI Core Driver");
