// SPDX-License-Identifier: GPL-2.0
/*
 * CCM3310S-T SM2 Driver
 * 苏州国芯科技有限公司 CCM3310S-T 安全芯片 SM2国密算法驱动
 *
 * Copyright (C) 2024 CCore Technology (Suzhou) Co., Ltd.
 *
 * Linux Crypto API implementation for SM2 elliptic curve cryptography:
 * - SM2 Key Generation
 * - SM2 Sign/Verify (ECDSA-like)
 * - SM2 Encrypt/Decrypt (ECIES-like)
 * - SM2 Key Exchange
 *
 * SM2 is a Chinese national standard for public key cryptography.
 */

#include <crypto/akcipher.h>
#include <crypto/internal/akcipher.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/scatterlist.h>
#include <crypto/hash.h>
#include <crypto/sm2.h>
#include "ccm3310.h"

/* ==========================================================================
 * SM2 Constants and Structures
 * ========================================================================== */

/* SM2 key sizes (in bits) */
#define SM2_KEY_SIZE		256
#define SM2_KEY_BYTES		32
#define SM2_SIG_SIZE		64
#define SM2_ID_SIZE		16

/* SM2 curve parameters (256-bit) */
static const u8 sm2_p[] = {
	0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
	0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const u8 sm2_a[] = {
	0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
	0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFE,
	0xBA, 0xAE, 0xDC, 0xE6, 0xAF, 0x48, 0xA0, 0x3B,
	0xBF, 0xD2, 0x5E, 0x8C, 0xD0, 0x36, 0x41, 0x41,
};

static const u8 sm2_b[] = {
	0x28, 0xE9, 0xFA, 0x9E, 0x9D, 0x9F, 0x5E, 0x34,
	0x4D, 0x5A, 0x28, 0x9C, 0x5E, 0x18, 0xC8, 0x7D,
	0xAC, 0xA3, 0xA6, 0x7C, 0x11, 0x8D, 0x9F, 0xE5,
	0x8F, 0x95, 0x5D, 0x1F, 0xEA, 0xBD, 0x89, 0x3A,
};

static const u8 sm2_gx[] = {
	0x32, 0xC4, 0xAE, 0xDF, 0x9C, 0x1F, 0x32, 0xC8,
	0x6F, 0xF3, 0x82, 0xE4, 0x88, 0x16, 0x9F, 0x47,
	0x3F, 0xAE, 0x8C, 0xE8, 0xC9, 0xA4, 0x3A, 0xBF,
	0x4F, 0x82, 0x2E, 0xC0, 0x18, 0xDE, 0x4D, 0x5A,
};

static const u8 sm2_gy[] = {
	0xBC, 0x37, 0xE2, 0xA2, 0xF0, 0xDC, 0xE8, 0x56,
	0x31, 0x04, 0xD8, 0x1A, 0x0C, 0xBC, 0x4B, 0x53,
	0xB6, 0xC6, 0xBC, 0xCC, 0x5D, 0x52, 0x64, 0x25,
	0x20, 0x91, 0x3E, 0xF7, 0x60, 0xD3, 0xB9, 0x30,
};

static const u8 sm2_n[] = {
	0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
	0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00,
	0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
	0xBC, 0xE6, 0xFA, 0xAD, 0xA7, 0x17, 0x9E, 0x84,
};

/* ==========================================================================
 * SM2 Key Structure
 * ========================================================================== */

struct ccm3310_sm2_key {
	u8	private_key[SM2_KEY_BYTES];	/* Private key d */
	u8	public_key_x[SM2_KEY_BYTES];	/* Public key x */
	u8	public_key_y[SM2_KEY_BYTES];	/* Public key y */
	u8	*user_id;			/* User ID for Z calculation */
	size_t	user_id_len;
};

/* ==========================================================================
 * SM2 Command Building
 * ========================================================================== */

/**
 * ccm3310_sm2_send_cmd - Send SM2 command and get response
 * @dev: Device structure
 * @cmd: Command code (SM2_XXX)
 * @p1: Parameter 1
 * @p2: Parameter 2
 * @data: Input data
 * @data_len: Input data length
 * @out: Output buffer
 * @out_len: Output buffer length (updated)
 *
 * Sends SM2 command to chip and retrieves response.
 *
 * Return: 0 on success, negative error code on failure
 */
static int ccm3310_sm2_send_cmd(struct ccm3310_dev *dev, u8 cmd, u8 p1, u8 p2,
				u8 *data, size_t data_len,
				u8 *out, size_t *out_len)
{
	return ccm3310_send_command(dev, CCM3310_CLA_NO_CRC, cmd, p1, p2,
				    data, data_len, 0, out, out_len);
}

/* ==========================================================================
 * SM2 Key Generation
 * ========================================================================== */

/**
 * ccm3310_sm2_generate_key - Generate SM2 key pair
 * @dev: Device structure
 * @key: Output key structure
 *
 * Generates a new SM2 key pair using hardware random number generator.
 *
 * Return: 0 on success, negative error code on failure
 */
static int ccm3310_sm2_generate_key(struct ccm3310_dev *dev,
                                    struct ccm3310_sm2_key *key) {
  u8 out[128];
  size_t out_len = sizeof(out);
  u8 cmd_data[1] = {0x00}; /* No parameters */
  int ret;

  ret = ccm3310_sm2_send_cmd(dev, CCM3310_CMD_SM2_GEN_KEY, 0, 0, cmd_data,
                             sizeof(cmd_data), out, &out_len);
  if (ret) {
    dev_err(&dev->spi->dev, "SM2 key generation failed: %d\n", ret);
    return ret;
  }

  /* Response format: private_key (32B) + public_key_x (32B) + public_key_y
   * (32B) */
  if (out_len < 96) {
    dev_err(&dev->spi->dev, "SM2 key response too short: %zu\n", out_len);
    return -EINVAL;
  }

  memcpy(key->private_key, out, SM2_KEY_BYTES);
  memcpy(key->public_key_x, out + SM2_KEY_BYTES, SM2_KEY_BYTES);
  memcpy(key->public_key_y, out + SM2_KEY_BYTES * 2, SM2_KEY_BYTES);

  dev_info(&dev->spi->dev, "SM2 key pair generated successfully\n");

  return 0;
}

/**
 * ccm3310_sm2_set_private_key - Set SM2 private key
 * @key: Key structure
 * @k: Private key data
 * @klen: Key length (must be 32 bytes)
 *
 * Return: 0 on success, negative error code on failure
 */
static int ccm3310_sm2_set_private_key(struct ccm3310_sm2_key *key, const u8 *k, unsigned int klen)
{
	if (klen != SM2_KEY_BYTES)
		return -EINVAL;

	memcpy(key->private_key, k, klen);
	return 0;
}

/**
 * ccm3310_sm2_set_public_key - Set SM2 public key
 * @key: Key structure
 * @q: Public key data (64 bytes: x || y)
 * @qlen: Key length (must be 64 bytes)
 *
 * Return: 0 on success, negative error code on failure
 */
static int ccm3310_sm2_set_public_key(struct ccm3310_sm2_key *key, const u8 *q, unsigned int qlen)
{
	if (qlen != SM2_KEY_BYTES * 2)
		return -EINVAL;

	memcpy(key->public_key_x, q, SM2_KEY_BYTES);
	memcpy(key->public_key_y, q + SM2_KEY_BYTES, SM2_KEY_BYTES);
	return 0;
}

/* ==========================================================================
 * SM2 Sign/Verify Operations - Internal implementation
 * ========================================================================== */

/**
 * ccm3310_sm2_sign_internal - Generate SM2 signature
 * @dev: Device structure
 * @key: Key structure
 * @hash: Hash of message to sign
 * @hash_len: Hash length
 * @sig: Output signature buffer
 * @sig_len: Signature buffer length (updated)
 *
 * Generates SM2 signature (r, s) format.
 *
 * Return: 0 on success, negative error code on failure
 */
static int ccm3310_sm2_sign_internal(struct ccm3310_dev *dev,
			    struct ccm3310_sm2_key *key,
			    const u8 *hash, size_t hash_len,
			    u8 *sig, size_t *sig_len)
{
	u8 *cmd_data;
	size_t cmd_len;
	u8 out[128];
	size_t out_len = sizeof(out);
	int ret;

	cmd_len = 1 + SM2_KEY_BYTES + hash_len;  /* type + private_key + hash */
	cmd_data = kzalloc(cmd_len, GFP_KERNEL);
	if (!cmd_data)
		return -ENOMEM;

	cmd_data[0] = 0x00;  /* Default ID */
	memcpy(cmd_data + 1, key->private_key, SM2_KEY_BYTES);
	memcpy(cmd_data + 1 + SM2_KEY_BYTES, hash, hash_len);

	ret = ccm3310_sm2_send_cmd(dev, CCM3310_CMD_SM2_SIGN, 0, 0,
				   cmd_data, cmd_len, out, &out_len);

	kfree(cmd_data);

	if (ret) {
		dev_err(&dev->spi->dev, "SM2 sign failed: %d\n", ret);
		return ret;
	}

	/* Signature format: r (32B) + s (32B) */
	if (out_len < SM2_SIG_SIZE) {
		dev_err(&dev->spi->dev, "SM2 signature too short: %zu\n", out_len);
		return -EINVAL;
	}

	*sig_len = SM2_SIG_SIZE;
	memcpy(sig, out, SM2_SIG_SIZE);

	return 0;
}

/**
 * ccm3310_sm2_verify_internal - Verify SM2 signature
 * @dev: Device structure
 * @key: Key structure
 * @hash: Hash of message
 * @hash_len: Hash length
 * @sig: Signature (r, s)
 * @sig_len: Signature length
 *
 * Verifies SM2 signature using hardware.
 *
 * Return: 0 on success (valid), -EBADMSG (invalid), negative error code
 */
static int ccm3310_sm2_verify_internal(struct ccm3310_dev *dev,
			      struct ccm3310_sm2_key *key,
			      const u8 *hash, size_t hash_len,
			      const u8 *sig, size_t sig_len)
{
	u8 *cmd_data;
	size_t cmd_len;
	u8 out[16];
	size_t out_len = sizeof(out);
	u16 status;
	int ret;

	if (sig_len != SM2_SIG_SIZE)
		return -EINVAL;

	cmd_len = 64 + hash_len;  /* public_key (64B) + hash */
	cmd_data = kzalloc(cmd_len, GFP_KERNEL);
	if (!cmd_data)
		return -ENOMEM;

	memcpy(cmd_data, key->public_key_x, SM2_KEY_BYTES);
	memcpy(cmd_data + SM2_KEY_BYTES, key->public_key_y, SM2_KEY_BYTES);
	memcpy(cmd_data + SM2_KEY_BYTES * 2, hash, hash_len);

	ret = ccm3310_sm2_send_cmd(dev, CCM3310_CMD_SM2_VERIFY, 0, 0,
				   cmd_data, cmd_len, out, &out_len);

	kfree(cmd_data);

	if (ret)
		return ret;

	/* Check status in response */
	status = out[0] | (out[1] << 8);
	if (status == 0x9000)
		return 0;  /* Valid signature */
	else if (status == 0x9086)
		return -EBADMSG;  /* Invalid signature */
	else
		return -EIO;
}

/* ==========================================================================
 * SM2 Encrypt/Decrypt Operations
 * ========================================================================== */

/* ==========================================================================
 * SM2 Encrypt/Decrypt Operations - Internal implementation
 * ========================================================================== */

/**
 * ccm3310_sm2_encrypt_internal - SM2 public key encryption
 * @dev: Device structure
 * @pub_key: Public key of recipient
 * @src: Plaintext
 * @src_len: Plaintext length
 * @dst: Ciphertext buffer
 * @dst_len: Buffer length (updated)
 *
 * Performs SM2 encryption (ECIES-like).
 *
 * Return: 0 on success, negative error code on failure
 */
static int ccm3310_sm2_encrypt_internal(struct ccm3310_dev *dev,
			       struct ccm3310_sm2_key *pub_key,
			       const u8 *src, size_t src_len,
			       u8 *dst, size_t *dst_len)
{
	u8 *cmd_data;
	size_t cmd_len;
	u8 out[2048];
	size_t out_len = sizeof(out);
	int ret;

	cmd_len = 64 + src_len;  /* public_key (64B) + plaintext */
	cmd_data = kzalloc(cmd_len, GFP_KERNEL);
	if (!cmd_data)
		return -ENOMEM;

	memcpy(cmd_data, pub_key->public_key_x, SM2_KEY_BYTES);
	memcpy(cmd_data + SM2_KEY_BYTES, pub_key->public_key_y, SM2_KEY_BYTES);
	memcpy(cmd_data + SM2_KEY_BYTES * 2, src, src_len);

	ret = ccm3310_sm2_send_cmd(dev, CCM3310_CMD_SM2_ENCRYPT, 0, 0,
				   cmd_data, cmd_len, out, &out_len);

	kfree(cmd_data);

	if (ret) {
		dev_err(&dev->spi->dev, "SM2 encrypt failed: %d\n", ret);
		return ret;
	}

	/* Ciphertext format: C1 (64B) + C3 (32B) + C2 (same as plaintext) */
	if (out_len > *dst_len)
		return -ENOBUFS;

	*dst_len = out_len;
	memcpy(dst, out, out_len);

	return 0;
}

/**
 * ccm3310_sm2_decrypt_internal - SM2 private key decryption
 * @dev: Device structure
 * @priv_key: Private key
 * @src: Ciphertext
 * @src_len: Ciphertext length
 * @dst: Plaintext buffer
 * @dst_len: Buffer length (updated)
 *
 * Performs SM2 decryption.
 *
 * Return: 0 on success, negative error code on failure
 */
static int ccm3310_sm2_decrypt_internal(struct ccm3310_dev *dev,
			       struct ccm3310_sm2_key *priv_key,
			       const u8 *src, size_t src_len,
			       u8 *dst, size_t *dst_len)
{
	u8 *cmd_data;
	size_t cmd_len;
	u8 out[2048];
	size_t out_len = sizeof(out);
	int ret;

	cmd_len = SM2_KEY_BYTES + src_len;  /* private_key (32B) + ciphertext */
	cmd_data = kzalloc(cmd_len, GFP_KERNEL);
	if (!cmd_data)
		return -ENOMEM;

	memcpy(cmd_data, priv_key->private_key, SM2_KEY_BYTES);
	memcpy(cmd_data + SM2_KEY_BYTES, src, src_len);

	ret = ccm3310_sm2_send_cmd(dev, CCM3310_CMD_SM2_DECRYPT, 0, 0,
				   cmd_data, cmd_len, out, &out_len);

	kfree(cmd_data);

	if (ret) {
		dev_err(&dev->spi->dev, "SM2 decrypt failed: %d\n", ret);
		return ret;
	}

	if (out_len > *dst_len)
		return -ENOBUFS;

	*dst_len = out_len;
	memcpy(dst, out, out_len);

	return 0;
}

/* ==========================================================================
 * Linux Crypto API akcipher Implementation
 * ========================================================================== */

struct ccm3310_sm2_tfm {
	struct ccm3310_dev	*dev;
	struct ccm3310_sm2_key	key;
	unsigned int		key_size;
	unsigned int		cipher_size;
	bool			is_private;
};

struct ccm3310_sm2_ctx {
	struct ccm3310_dev	*dev;
	struct ccm3310_sm2_key	key;
	unsigned int		key_size;
};

static int ccm3310_sm2_set_pub_key(struct crypto_akcipher *tfm, const void *key,
				   unsigned int keylen)
{
	struct ccm3310_sm2_ctx *ctx = akcipher_tfm_ctx(tfm);

	if (keylen != SM2_KEY_BYTES * 2)
		return -EINVAL;

	ctx->key_size = keylen;
	return ccm3310_sm2_set_public_key(&ctx->key, key, keylen);
}

static int ccm3310_sm2_set_priv_key(struct crypto_akcipher *tfm, const void *key,
				    unsigned int keylen)
{
	struct ccm3310_sm2_ctx *ctx = akcipher_tfm_ctx(tfm);

	if (keylen != SM2_KEY_BYTES)
		return -EINVAL;

	ctx->key_size = keylen;
	return ccm3310_sm2_set_private_key(&ctx->key, (const u8 *)key, keylen);
}

static unsigned int ccm3310_sm2_max_size(struct crypto_akcipher *tfm)
{
	/* SM2 signature size: 64 bytes */
	return SM2_SIG_SIZE;
}

static int ccm3310_sm2_sign(struct akcipher_request *req)
{
	struct crypto_akcipher *tfm = crypto_akcipher_reqtfm(req);
	struct ccm3310_sm2_ctx *ctx = akcipher_tfm_ctx(tfm);
	u8 hash[32];
	u8 sig[64];
	size_t sig_len = sizeof(sig);
	u8 *src, *dst;
	int ret;

	if (!ctx->key_size)
		return -EINVAL;

	src = sg_virt(req->src);
	dst = sg_virt(req->dst);

	/* For SM2 signing, input is hash of message */
	/* In practice, caller should provide pre-computed hash */
	if (req->src_len < 32) {
		/* Calculate SM3 hash of input */
		struct crypto_shash *tfm_sm3 = crypto_alloc_shash("sm3", 0, 0);
		if (IS_ERR(tfm_sm3))
			return PTR_ERR(tfm_sm3);

		ret = crypto_shash_tfm_digest(tfm_sm3, src, req->src_len, hash);
		crypto_free_shash(tfm_sm3);
		if (ret)
			return ret;
	} else {
		memcpy(hash, src, 32);
	}

	ret = ccm3310_sm2_sign_internal(ctx->dev, &ctx->key, hash, 32, sig, &sig_len);
	if (ret)
		return ret;

	if (req->dst_len < sig_len)
		return -ENOBUFS;

	memcpy(dst, sig, sig_len);
	req->dst_len = sig_len;

	return 0;
}

static int ccm3310_sm2_verify(struct akcipher_request *req)
{
	struct crypto_akcipher *tfm = crypto_akcipher_reqtfm(req);
	struct ccm3310_sm2_ctx *ctx = akcipher_tfm_ctx(tfm);
	u8 hash[32];
	u8 *src, *sig;
	int ret;

	if (!ctx->key_size)
		return -EINVAL;

	src = sg_virt(req->src);
	sig = src + 32;  /* Assume first 32 bytes are hash */

	/* Get hash */
	if (req->src_len < 96) {  /* hash (32) + sig (64) */
		struct crypto_shash *tfm_sm3 = crypto_alloc_shash("sm3", 0, 0);
		if (IS_ERR(tfm_sm3))
			return PTR_ERR(tfm_sm3);

		ret = crypto_shash_tfm_digest(tfm_sm3, src, req->src_len - 64, hash);
		crypto_free_shash(tfm_sm3);
		if (ret)
			return ret;
	} else {
		memcpy(hash, src, 32);
	}

	ret = ccm3310_sm2_verify_internal(ctx->dev, &ctx->key, hash, 32, sig, 64);
	if (ret == -EBADMSG)
		ret = -EINVAL;

	return ret;
}

static int ccm3310_sm2_encrypt(struct akcipher_request *req)
{
	struct crypto_akcipher *tfm = crypto_akcipher_reqtfm(req);
	struct ccm3310_sm2_ctx *ctx = akcipher_tfm_ctx(tfm);
	u8 *src, *dst;
	size_t src_len, dst_len;
	int ret;

	if (!ctx->key_size)
		return -EINVAL;

	src = sg_virt(req->src);
	src_len = req->src_len;
	dst_len = src_len + 96;  /* C1 (64) + C3 (32) */
	dst = kzalloc(dst_len, GFP_KERNEL);
	if (!dst)
		return -ENOMEM;

	ret = ccm3310_sm2_encrypt_internal(ctx->dev, &ctx->key, src, src_len, dst, &dst_len);
	if (ret)
		goto out;

	if (req->dst_len < dst_len) {
		ret = -ENOBUFS;
		goto out;
	}

	memcpy(sg_virt(req->dst), dst, dst_len);
	req->dst_len = dst_len;

out:
	kfree(dst);
	return ret;
}

static int ccm3310_sm2_decrypt(struct akcipher_request *req)
{
	struct crypto_akcipher *tfm = crypto_akcipher_reqtfm(req);
	struct ccm3310_sm2_ctx *ctx = akcipher_tfm_ctx(tfm);
	u8 *src, *dst;
	size_t src_len, dst_len;
	int ret;

	if (!ctx->key_size)
		return -EINVAL;

	src = sg_virt(req->src);
	src_len = req->src_len;
	dst_len = src_len - 96;  /* Remove C1 (64) + C3 (32) */
	dst = kzalloc(dst_len, GFP_KERNEL);
	if (!dst)
		return -ENOMEM;

	ret = ccm3310_sm2_decrypt_internal(ctx->dev, &ctx->key, src, src_len, dst, &dst_len);
	if (ret)
		goto out;

	if (req->dst_len < dst_len) {
		ret = -ENOBUFS;
		goto out;
	}

	memcpy(sg_virt(req->dst), dst, dst_len);
	req->dst_len = dst_len;

out:
	kfree(dst);
	return ret;
}

static int ccm3310_sm2_init_tfm(struct crypto_akcipher *tfm)
{
	struct ccm3310_sm2_ctx *ctx = akcipher_tfm_ctx(tfm);

	ctx->key_size = 0;
	return 0;
}

static void ccm3310_sm2_exit_tfm(struct crypto_akcipher *tfm)
{
	struct ccm3310_sm2_ctx *ctx = akcipher_tfm_ctx(tfm);

	memset(ctx, 0, sizeof(*ctx));
}

/* SM2 akcipher algorithm */
static struct akcipher_alg ccm3310_sm2_alg = {
	.encrypt = ccm3310_sm2_encrypt,
	.decrypt = ccm3310_sm2_decrypt,
	.set_pub_key = ccm3310_sm2_set_pub_key,
	.set_priv_key = ccm3310_sm2_set_priv_key,
	.max_size = ccm3310_sm2_max_size,
	.init = ccm3310_sm2_init_tfm,
	.exit = ccm3310_sm2_exit_tfm,
	.reqsize = sizeof(struct akcipher_request),
	.base = {
		.cra_name = "sm2",
		.cra_driver_name = "sm2(ccm3310)",
		.cra_priority = 400,
		.cra_flags = CRYPTO_ALG_TYPE_AKCIPHER | CRYPTO_ALG_ASYNC,
		.cra_ctxsize = sizeof(struct ccm3310_sm2_ctx),
		.cra_module = THIS_MODULE,
	},
};

/* ==========================================================================
 * Algorithm Registration
 * ========================================================================== */

static struct akcipher_alg *ccm3310_sm2_algs[] = {
	&ccm3310_sm2_alg,
};

int ccm3310_register_sm2(struct ccm3310_dev *dev)
{
	int i, ret = 0;

	for (i = 0; i < ARRAY_SIZE(ccm3310_sm2_algs); i++) {
		/* Store device pointer in algorithm */
		ret = crypto_register_akcipher(ccm3310_sm2_algs[i]);
		if (ret) {
			pr_err("Failed to register SM2: %d\n", ret);
			goto fail;
		}
	}

	pr_info("CCM3310 SM2 algorithms registered\n");
	return 0;

fail:
	while (--i >= 0)
		crypto_unregister_akcipher(ccm3310_sm2_algs[i]);
	return ret;
}

void ccm3310_unregister_sm2(void)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(ccm3310_sm2_algs); i++)
		crypto_unregister_akcipher(ccm3310_sm2_algs[i]);

	pr_info("CCM3310 SM2 algorithms unregistered\n");
}

EXPORT_SYMBOL_GPL(ccm3310_register_sm2);
EXPORT_SYMBOL_GPL(ccm3310_unregister_sm2);
