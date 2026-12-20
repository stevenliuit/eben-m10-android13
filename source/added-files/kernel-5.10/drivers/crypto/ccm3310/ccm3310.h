/* SPDX-License-Identifier: GPL-2.0 */
/*
 * CCM3310S-T Security Chip Linux Driver
 * 苏州国芯科技有限公司 CCM3310S-T 安全芯片 Linux 内核驱动
 *
 * Copyright (C) 2024 CCore Technology (Suzhou) Co., Ltd.
 * Author: Tiger Development Team
 *
 * This driver provides Linux Crypto API integration for the CCM3310S-T
 * security chip via SPI interface.
 */

#ifndef _CCM3310_H
#define _CCM3310_H

#include <crypto/aead.h>
#include <crypto/hash.h>
#include <crypto/internal/hash.h>
#include <crypto/internal/skcipher.h>
#include <crypto/skcipher.h>
#include <linux/gpio/consumer.h>
#include <linux/mutex.h>
#include <linux/of_device.h>
#include <linux/of_gpio.h>
#include <linux/spi/spi.h>
#include <linux/types.h>
#include <linux/wait.h>
#include <linux/workqueue.h>

/* ==========================================================================
 * Protocol Constants - CCM3310S-T SPI Command Specification
 * ========================================================================== */

#define CCM3310_DRIVER_VERSION "1.0.0"

/* Packet Headers/Footers */
#define CCM3310_PKT_HEADER_DOWN 0x33100253UL      /* Downlink packet header */
#define CCM3310_PKT_HEADER_UP 0x33100252UL        /* Uplink packet header */
#define CCM3310_PKT_FOOTER_DOWN 0x01330255UL      /* Downlink packet footer */
#define CCM3310_PKT_FOOTER_UP 0x01330256UL        /* Uplink packet footer */
#define CCM3310_PKT_RESERVED 0x55555555UL         /* Reserved field pattern */
#define CCM3310_PKT_RESERVED_UP 0x5A5A5A5A5A5AULL /* Uplink reserved field */

/* CLA (Command Class) */
#define CCM3310_CLA_NO_CRC 0x80   /* No CRC32 checksum */
#define CCM3310_CLA_WITH_CRC 0x81 /* With CRC32 checksum */

/* Command Codes (INS) */
#define CCM3310_CMD_GET_VERSION 0x30        /* Get COS version */
#define CCM3310_CMD_GET_SN 0x32             /* Get serial number */
#define CCM3310_CMD_RECOVER_ROM 0x34        /* Recover ROM mode */
#define CCM3310_CMD_GET_RANDOM 0x40         /* Generate random number */
#define CCM3310_CMD_IMPORT_SYM_KEY 0x42     /* Import symmetric key */
#define CCM3310_CMD_ENCRYPT 0x44            /* Symmetric encryption */
#define CCM3310_CMD_DECRYPT 0x46            /* Symmetric decryption */
#define CCM3310_CMD_DUPLEX_ENCRYPT 0x45     /* Duplex encryption */
#define CCM3310_CMD_DUPLEX_DECRYPT 0x47     /* Duplex decryption */
#define CCM3310_CMD_HASH_INIT 0x48          /* Hash init */
#define CCM3310_CMD_HASH_UPDATE 0x4A        /* Hash update */
#define CCM3310_CMD_HASH_FINAL 0x4C         /* Hash final */
#define CCM3310_CMD_HASH_ONCE 0x4E          /* Single-shot hash */
#define CCM3310_CMD_HMAC_SM3 0x50           /* HMAC-SM3 */
#define CCM3310_CMD_MAC_INIT 0x52           /* MAC init */
#define CCM3310_CMD_MAC_UPDATE 0x54         /* MAC update */
#define CCM3310_CMD_MAC_FINAL 0x56          /* MAC final */
#define CCM3310_CMD_MAC_ONCE 0x58           /* Single-shot MAC */
#define CCM3310_CMD_SM2_GEN_KEY 0x5A        /* SM2 generate key */
#define CCM3310_CMD_SM2_IMPORT_KEY 0x5C     /* SM2 import key */
#define CCM3310_CMD_SM2_EXPORT_KEY 0x5E     /* SM2 export key */
#define CCM3310_CMD_SM2_SIGN 0x60           /* SM2 sign */
#define CCM3310_CMD_SM2_VERIFY 0x62         /* SM2 verify */
#define CCM3310_CMD_SM2_ENCRYPT 0x64        /* SM2 encrypt */
#define CCM3310_CMD_SM2_DECRYPT 0x66        /* SM2 decrypt */
#define CCM3310_CMD_SM2_PRI2PUB 0x68        /* SM2 private to public */
#define CCM3310_CMD_SM2_CALC_Z 0x6A         /* SM2 calculate Z */
#define CCM3310_CMD_SM2_CALC_HASH 0x6C      /* SM2 calculate hash */
#define CCM3310_CMD_SM2_SEED_SIGN 0x6E      /* SM2 seed sign */
#define CCM3310_CMD_SM2_SEED_ENCRYPT 0x70   /* SM2 seed encrypt */
#define CCM3310_CMD_SM2_KEY_EXCH 0x72       /* SM2 key exchange */
#define CCM3310_CMD_SM2_IMPORT_SYM_KEY 0x73 /* SM2 import symmetric key */
#define CCM3310_CMD_RSA_GEN_KEY 0x74        /* RSA generate key */
#define CCM3310_CMD_RSA_IMPORT_KEY 0x76     /* RSA import key */
#define CCM3310_CMD_RSA_EXPORT_KEY 0x78     /* RSA export key */
#define CCM3310_CMD_RSA_PRI_CALC 0x7A       /* RSA private operation */
#define CCM3310_CMD_RSA_PUB_CALC 0x7C       /* RSA public operation */
#define CCM3310_CMD_RSA_IMPORT_SYM_KEY 0x7D /* RSA import symmetric key */
#define CCM3310_CMD_ENCRYPT_HMAC 0x7E       /* Encrypt with HMAC */
#define CCM3310_CMD_DEVICE_AUTH 0x82        /* Device authentication */
#define CCM3310_CMD_WRITE_USER_DATA 0x80    /* Write user data */
#define CCM3310_CMD_READ_USER_DATA 0x81     /* Read user data */

/* Algorithm Identifiers */
#define CCM3310_ALGO_DES 0x81
#define CCM3310_ALGO_AES 0x82
#define CCM3310_ALGO_SM1 0x83
#define CCM3310_ALGO_SM4 0x84

/* Cipher Modes */
#define CCM3310_MODE_ECB 0x00
#define CCM3310_MODE_CBC 0x01
#define CCM3310_MODE_CTR 0x02
#define CCM3310_MODE_CFB 0x03
#define CCM3310_MODE_OFB 0x04

/* Key Bit Length */
#define CCM3310_KEYBIT_DES_64 0x00  /* 64-bit DES */
#define CCM3310_KEYBIT_DES_128 0x01 /* 128-bit 3DES */
#define CCM3310_KEYBIT_DES_192 0x02 /* 192-bit 3DES */
#define CCM3310_KEYBIT_AES_128 0x00 /* 128-bit AES */
#define CCM3310_KEYBIT_AES_192 0x01 /* 192-bit AES */
#define CCM3310_KEYBIT_AES_256 0x02 /* 256-bit AES */

/* Feed Bit Length (for CFB/OFB modes) */
#define CCM3310_FEEDBIT_1 0x00   /* 1-bit feedback */
#define CCM3310_FEEDBIT_128 0x01 /* 128-bit feedback */

/* SK Selection (SM1 only) */
#define CCM3310_SK_EXTERNAL 0x00 /* External SK */
#define CCM3310_SK_INTERNAL 0x01 /* Internal SK */

/* Key Storage Location */
#define CCM3310_KEY_SRAM 0x00  /* Store in SRAM */
#define CCM3310_KEY_FLASH 0x01 /* Store in FLASH */

/* Key Operation */
#define CCM3310_KEY_NEW 0x00    /* New key */
#define CCM3310_KEY_UPDATE 0x01 /* Update existing key */

/* Status Codes */
#define CCM3310_STATUS_SUCCESS 0x9000
#define CCM3310_STATUS_LEN_ERR 0x6700
#define CCM3310_STATUS_RECOVER_ROM_FAIL 0x6911
#define CCM3310_STATUS_CRC_ERR 0x6988
#define CCM3310_STATUS_PARAM_ERR 0x6A80
#define CCM3310_STATUS_NO_KEYID 0x6A84
#define CCM3310_STATUS_P1P2_ERR 0x6A86
#define CCM3310_STATUS_KEY_NOT_FOUND 0x6A8C
#define CCM3310_STATUS_ALGO_NOT_SUPPORT 0x6A99
#define CCM3310_STATUS_INS_ERR 0x6D00
#define CCM3310_STATUS_CLA_ERR 0x6E00
#define CCM3310_STATUS_KEY_TYPE_ERR 0x6F02
#define CCM3310_STATUS_KEY_LEN_ERR 0x6F04
#define CCM3310_STATUS_RSA_FAIL 0x6F09
#define CCM3310_STATUS_RANDOM_FAIL 0x6F0A
#define CCM3310_STATUS_RSA_CRT_ERR 0x6F0B
#define CCM3310_STATUS_SM2_DECRYPT_ERR 0x6F11
#define CCM3310_STATUS_SM2_PRI_NOT_EXPORT 0x6F12
#define CCM3310_STATUS_KEY_NOT_EXPORT 0x6F13
#define CCM3310_STATUS_KEY_WRITE_FAIL 0x6F45
#define CCM3310_STATUS_RSA_BIT_MODE_ERR 0x7801
#define CCM3310_STATUS_KEY_LOAD_FAIL 0x7803
#define CCM3310_STATUS_SM2_VERIFY_ERR 0x9086
#define CCM3310_STATUS_AUTH_FAIL 0x6982

/* Maximum Data Sizes */
#define CCM3310_MAX_KEY_SIZE 32           /* Maximum key size in bytes */
#define CCM3310_MAX_IV_SIZE 16            /* Maximum IV size in bytes */
#define CCM3310_MAX_BLOCK_SIZE 16         /* Maximum block size */
#define CCM3310_SMALL_PACKET_MAX 4096     /* Maximum for small packet mode */
#define CCM3310_DUPLEX_BLOCK_SIZE 32      /* Duplex mode block size */
#define CCM3310_MAX_DUPLEX_BLOCKS 1048572 /* Maximum blocks in duplex mode */
#define CCM3310_MAX_RANDOM_SIZE 512       /* Maximum random number size */
#define CCM3310_KEY_ID_SRAM_MAX 4         /* SRAM key slots */
#define CCM3310_KEY_ID_FLASH_MAX 16       /* FLASH key slots */

/* Packet Structure Sizes */
#define CCM3310_PKT_HEADER_SIZE 4
#define CCM3310_PKT_LEN_SIZE 4
#define CCM3310_PKT_CMD_SIZE 4 /* CLA+INS+P1+P2 */
#define CCM3310_PKT_RESERVED_SIZE 4
#define CCM3310_PKT_FOOTER_SIZE 4
#define CCM3310_PKT_CRC_SIZE 4
#define CCM3310_PKT_MIN_OVERHEAD 20  /* Min packet without data */
#define CCM3310_PKT_UP_STATUS_SIZE 2 /* Status code in uplink */

/* Timeout Values (in milliseconds) */
#define CCM3310_TIMEOUT_NORMAL 1000  /* Normal operation */
#define CCM3310_TIMEOUT_LONG 60000   /* RSA key generation */
#define CCM3310_TIMEOUT_BUSY_POLL 10 /* Busy signal polling */
#define CCM3310_TIMEOUT_WAKEUP 100   /* Wake-up from sleep */

/* SPI Configuration */
#define CCM3310_SPI_MODE SPI_MODE_3       /* CPOL=1, CPHA=1 */
#define CCM3310_SPI_MAX_SPEED_HZ 25000000 /* 25 MHz max */
#define CCM3310_SPI_WORD_SIZE 8           /* 8-bit transfers */

/* ==========================================================================
 * Data Structures
 * ========================================================================== */

/**
 * struct ccm3310_dev - Main device structure
 * @spi:		SPI device pointer
 * @lock:		Mutex for exclusive access
 * @ready:		Wait queue for ready state
 * @gpio_ready:	GPIO descriptor for ready/busy signal (GINT1)
 * @gpio_wake:	GPIO descriptor for wake signal (GINT0)
 * @use_crc:		Enable CRC32 checksum
 * @keyid_bits:	Bits per key ID (SRAM vs FLASH)
 * @initialized:	Device initialization status
 * @version:		COS version string
 * @sn:		Chip serial number
 * @work:		Delayed work for deferred operations
 */
struct ccm3310_dev {
  struct spi_device *spi;
  struct mutex lock;
  wait_queue_head_t ready;
  struct gpio_desc *gpio_ready; /* GINT1 - Ready/Busy */
  struct gpio_desc *gpio_wake;  /* GINT0 - Wake */
  struct gpio_desc *gpio_pwr;   /* POR - Power */
  bool use_crc;
  bool initialized;
  u8 version[80];
  u8 sn[16];
  struct delayed_work work;
};

/**
 * struct ccm3310_key_id - Key ID structure
 * @location:	SRAM (0) or FLASH (1)
 * @id:		Key slot number (0-3 for SRAM, 0-15 for FLASH)
 */
struct ccm3310_key_id {
  u8 location : 1;
  u8 id : 7;
} __attribute__((packed));

/**
 * struct ccm3310_packet_header - Downlink packet header
 * @header:	Packet header (0x33100253)
 * @length:	Length of data field (big-endian)
 * @cla:		Command class
 * @ins:		Instruction code
 * @p1:		Parameter 1
 * @p2:		Parameter 2
 * @reserved:	Reserved field (0x55555555)
 */
struct ccm3310_packet_header {
  __be32 header;
  __be32 length;
  u8 cla;
  u8 ins;
  u8 p1;
  u8 p2;
  __be32 reserved;
} __attribute__((packed));

/**
 * struct ccm3310_packet_footer - Downlink packet footer
 * @footer:	Packet footer (0x01330255)
 * @crc32:	CRC32 checksum (optional, depends on CLA)
 */
struct ccm3310_packet_footer {
  __be32 footer;
  __be32 crc32;
} __attribute__((packed));

/**
 * struct ccm3310_up_header - Uplink packet header
 * @header:	Packet header (0x33100252)
 * @length:	Length of data field (big-endian)
 * @status:	Status code
 * @reserved:	Reserved field (0x5A5A5A5A5A5A)
 */
struct ccm3310_up_header {
  __be32 header;
  __be32 length;
  __be16 status;
  u8 reserved[6];
} __attribute__((packed));

/**
 * struct ccm3310_sym_key_data - Symmetric key import data
 * @ver:		Structure version (0x00)
 * @id:		Key ID for update operation
 * @algo:	Algorithm identifier
 * @len:		Key data length
 * @key_data:	Key material
 */
struct ccm3310_sym_key_data {
  u8 ver;
  u8 id;
  u8 algo;
  u8 len;
  u8 key_data[];
} __attribute__((packed));

/**
 * struct ccm3310_cipher_data - Cipher operation data
 * @ver:		Structure version (0x00)
 * @id:		Key ID
 * @mode:	Cipher mode (ECB, CBC, CTR, etc.)
 * @sk_sel:	SK selection (SM1 only)
 * @keybitlen:	Key bit length
 * @feedbitlen:	Feedback bit length (CFB/OFB)
 * @ivlen:	IV length
 * @reserved:	Reserved (0x00)
 * @iv:		Initialization vector
 * @data:	Plaintext/ciphertext
 */
struct ccm3310_cipher_data {
  u8 ver;
  u8 id;
  u8 mode;
  u8 sk_sel;
  u8 keybitlen;
  u8 feedbitlen;
  u8 ivlen;
  u8 reserved;
  u8 iv[];
} __attribute__((packed));

/**
 * struct ccm3310_hash_ctx - Hash context for multi-shot operations
 * @dev:		Pointer to main device
 * @algo:	Hash algorithm (SM3, SHA-1, SHA-256)
 * @used:	Context usage flag
 * @data_len:	Total data length processed
 */
struct ccm3310_hash_ctx {
  struct ccm3310_dev *dev;
  u8 algo;
  bool used;
  u64 data_len;
};

/**
 * struct ccm3310_ahash_tfm - Hash transform template
 * @dev:		Pointer to main device
 * @flags:	Crypto flags
 * @sg_size:	Scatter-gather size
 * @is_sm3:	SM3 algorithm flag
 */
struct ccm3310_ahash_tfm {
  struct ccm3310_dev *dev;
  u32 flags;
  unsigned int sg_size;
  bool is_sm3;
};

/**
 * struct ccm3310_ahash_req - Hash request context
 * @ctx:	Hash context
 * @sg:		Scatter-gather list
 * @result:	Digest buffer
 * @offset:	Current processing offset
 * @length:	Total data length
 * @first:	First block flag
 * @last:	Last block flag
 * @init_done:	Init operation done
 */
struct ccm3310_ahash_req {
  struct ccm3310_hash_ctx ctx;
  struct scatterlist *sg;
  u8 *result;
  size_t offset;
  size_t length;
  bool first;
  bool last;
  bool init_done;
};

/**
 * struct ccm3310_skcipher_tfm - SKCIPHER transform template
 * @dev:		Pointer to main device
 * @flags:	Crypto flags
 * @is_aes:	AES algorithm flag
 * @is_sm4:	SM4 algorithm flag
 * @is_des:	DES algorithm flag
 * @is_sm1:	SM1 algorithm flag
 * @is_ctr:	CTR mode flag
 */
struct ccm3310_skcipher_tfm {
  struct ccm3310_dev *dev;
  u32 flags;
  bool is_aes;
  bool is_sm4;
  bool is_des;
  bool is_sm1;
  bool is_ctr;
};

/**
 * struct ccm3310_skcipher_req - SKCIPHER request context
 * @dev:		Pointer to main device
 * @key_id:	Key ID for operation
 * @iv:		IV buffer
 * @src:	Source scatter-gather list
 * @dst:	Destination scatter-gather list
 * @len:		Data length
 * @out_offset:	Output buffer offset
 */
struct ccm3310_skcipher_req {
  struct ccm3310_dev *dev;
  struct ccm3310_key_id key_id;
  u8 iv[CCM3310_MAX_IV_SIZE];
  struct scatterlist *src;
  struct scatterlist *dst;
  size_t len;
  size_t out_offset;
};

/* ==========================================================================
 * Core Function Declarations
 * ========================================================================== */

/* SPI Communication */
int ccm3310_spi_transfer(struct ccm3310_dev *dev, u8 *tx_buf, size_t tx_len,
                         u8 *rx_buf, size_t rx_len);
int ccm3310_send_command(struct ccm3310_dev *dev, u8 cla, u8 ins, u8 p1, u8 p2,
                         u8 *data, size_t data_len, size_t decl_len, u8 *out,
                         size_t *out_len);
int ccm3310_get_status(struct ccm3310_dev *dev, u16 *status);
int ccm3310_wait_ready(struct ccm3310_dev *dev, unsigned long timeout);

/* Device Operations */
int ccm3310_wake_device(struct ccm3310_dev *dev);
int ccm3310_get_version(struct ccm3310_dev *dev);
int ccm3310_get_sn(struct ccm3310_dev *dev);
int ccm3310_get_random(struct ccm3310_dev *dev, u8 *buf, size_t len);

/* Key Management */
int ccm3310_import_key(struct ccm3310_dev *dev, u8 algo, u8 *key,
                       size_t key_len, struct ccm3310_key_id *key_id,
                       bool store_flash);
int ccm3310_update_key(struct ccm3310_dev *dev, u8 algo, u8 *key,
                       size_t key_len, struct ccm3310_key_id *key_id);

/* Symmetric Operations */
int ccm3310_symmetric_encrypt(struct ccm3310_dev *dev, u8 algo, u8 mode,
                              struct ccm3310_key_id *key_id, u8 *iv,
                              size_t iv_len, u8 *src, size_t src_len, u8 *dst,
                              size_t *dst_len);
int ccm3310_symmetric_decrypt(struct ccm3310_dev *dev, u8 algo, u8 mode,
                              struct ccm3310_key_id *key_id, u8 *iv,
                              size_t iv_len, u8 *src, size_t src_len, u8 *dst,
                              size_t *dst_len);
int ccm3310_duplex_encrypt(struct ccm3310_dev *dev, u8 algo, u8 mode,
                           struct ccm3310_key_id *key_id, u8 *iv, size_t iv_len,
                           u8 *src, size_t src_len, u8 *dst, size_t *dst_len);
int ccm3310_duplex_decrypt(struct ccm3310_dev *dev, u8 algo, u8 mode,
                           struct ccm3310_key_id *key_id, u8 *iv, size_t iv_len,
                           u8 *src, size_t src_len, u8 *dst, size_t *dst_len);

/* Hash Operations */
int ccm3310_hash_init(struct ccm3310_dev *dev, u8 algo);
int ccm3310_hash_update(struct ccm3310_dev *dev, u8 algo, u8 *data, size_t len);
int ccm3310_hash_final(struct ccm3310_dev *dev, u8 algo, u8 *hash,
                       size_t *hash_len);
int ccm3310_hash_one_shot(struct ccm3310_dev *dev, u8 algo, u8 *data,
                          size_t len, u8 *hash, size_t *hash_len);

/* CRC32 Calculation */
u32 ccm3310_crc32(const u8 *data, size_t len);
void ccm3310_crc32_init(u32 *crc);

/* SM4 Registration */
int ccm3310_register_sm4(struct ccm3310_dev *dev);
void ccm3310_unregister_sm4(void);

/* SM3 Registration */
int ccm3310_register_sm3(struct ccm3310_dev *dev);
void ccm3310_unregister_sm3(void);

/* SM2 Registration */
int ccm3310_register_sm2(struct ccm3310_dev *dev);
void ccm3310_unregister_sm2(void);

#endif /* _CCM3310_H */
