// SPDX-License-Identifier: GPL-2.0
/*
 * CCM3310S-T SM4 Driver
 * 苏州国芯科技有限公司 CCM3310S-T 安全芯片 SM4国密算法驱动
 *
 * Copyright (C) 2024 CCore Technology (Suzhou) Co., Ltd.
 *
 * Linux Crypto API implementation for SM4 symmetric cipher:
 * - SM4 ECB mode
 * - SM4 CBC mode
 *
 * SM4 is a Chinese national standard block cipher.
 */

#include <crypto/algapi.h>
#include <crypto/internal/skcipher.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/scatterlist.h>
#include <linux/string.h>
#include "ccm3310.h"

/* ==========================================================================
 * SM4 Constants
 * ========================================================================== */

#define SM4_KEY_SIZE		16
#define SM4_BLOCK_SIZE		16
#define SM4_IV_SIZE		16

/* ==========================================================================
 * Key Management
 * ========================================================================== */

static int ccm3310_sm4_import_key(struct ccm3310_dev *dev, const u8 *key,
				  struct ccm3310_key_id *key_id)
{
	struct ccm3310_sym_key_data *key_data;
	size_t data_len = sizeof(*key_data) + SM4_KEY_SIZE;
	u8 *buf;
	size_t out_len;
	int ret;

	buf = kzalloc(data_len, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;

	key_data = (struct ccm3310_sym_key_data *)buf;
	key_data->ver = 0;
	key_data->id = 0;
	key_data->algo = CCM3310_ALGO_SM4;
	key_data->len = SM4_KEY_SIZE;
	memcpy(key_data->key_data, key, SM4_KEY_SIZE);

	mutex_lock(&dev->lock);

	ret = ccm3310_send_command(dev, CCM3310_CLA_NO_CRC,
				   CCM3310_CMD_IMPORT_SYM_KEY,
				   CCM3310_KEY_NEW,
				   CCM3310_KEY_SRAM,
				   buf, data_len, 0, buf, &out_len);

	mutex_unlock(&dev->lock);

	if (ret == 0) {
		key_id->location = (buf[0] & 0x80) ? 1 : 0;
		key_id->id = buf[0] & 0x7F;
	}

	kfree(buf);
	return ret;
}

/* ==========================================================================
 * SM4 Operations
 * ========================================================================== */

static int ccm3310_sm4_crypt(struct ccm3310_dev *dev,
			     struct ccm3310_key_id *key_id,
			     u8 mode,
			     const u8 *iv, size_t iv_len,
			     const u8 *src, size_t src_len,
			     u8 *dst, size_t *dst_len)
{
	struct ccm3310_cipher_data *cipher_data;
	size_t header_len = 8;
	size_t data_len = header_len + iv_len + src_len;
	u8 ins = (mode == CCM3310_MODE_ECB) ? CCM3310_CMD_ENCRYPT : CCM3310_CMD_DECRYPT;
	size_t out_len = *dst_len;
	u8 *data_buf;
	int ret;

	data_buf = kzalloc(data_len, GFP_KERNEL);
	if (!data_buf)
		return -ENOMEM;

	cipher_data = (struct ccm3310_cipher_data *)data_buf;
	cipher_data->ver = 0;
	cipher_data->id = (key_id->location << 7) | key_id->id;
	cipher_data->mode = mode;
	cipher_data->sk_sel = CCM3310_SK_EXTERNAL;
	cipher_data->keybitlen = 0;
	cipher_data->feedbitlen = CCM3310_FEEDBIT_128;
	cipher_data->ivlen = iv_len;
	cipher_data->reserved = 0;

	if (iv && iv_len)
		memcpy(cipher_data->iv, iv, iv_len);

	if (src && src_len)
		memcpy(cipher_data->iv + iv_len, src, src_len);

	mutex_lock(&dev->lock);

	ret = ccm3310_send_command(dev, CCM3310_CLA_NO_CRC, ins,
				   CCM3310_KEY_NEW, 0,
				   data_buf, data_len, 0, dst, &out_len);

	mutex_unlock(&dev->lock);

	kfree(data_buf);

	if (ret == 0)
		*dst_len = out_len;

	return ret;
}

/* ==========================================================================
 * Linux Crypto API Skcipher Implementation
 * ========================================================================== */

struct ccm3310_sm4_ctx {
	struct ccm3310_dev	*dev;
	struct ccm3310_key_id	key_id;
	u8			key[SM4_KEY_SIZE];
};

struct ccm3310_sm4_alg {
	struct ccm3310_dev	*dev;
	u8			mode;
	struct skcipher_alg	alg;
};

static int ccm3310_sm4_setkey(struct crypto_skcipher *tfm,
			      const u8 *key, unsigned int keylen)
{
	struct ccm3310_sm4_ctx *ctx = crypto_skcipher_ctx(tfm);
	struct ccm3310_dev *dev;
	struct ccm3310_key_id key_id;
	int ret;

	if (keylen != SM4_KEY_SIZE)
		return -EINVAL;

	/* Get device from first registered algorithm */
	dev = container_of(crypto_skcipher_alg(tfm), struct ccm3310_sm4_alg, alg)->dev;

	ctx->dev = dev;
	memcpy(ctx->key, key, keylen);

	ret = ccm3310_sm4_import_key(dev, key, &key_id);
	if (ret)
		return ret;

	ctx->key_id = key_id;

	return 0;
}

static int ccm3310_sm4_encrypt(struct skcipher_request *req)
{
	struct crypto_skcipher *tfm = crypto_skcipher_reqtfm(req);
	struct ccm3310_sm4_ctx *ctx = crypto_skcipher_ctx(tfm);
	size_t dst_len = req->cryptlen;
	u8 *dst, iv[SM4_IV_SIZE] = {0};
	int ret;

	if (req->cryptlen == 0)
		return 0;

	dst = kmalloc(dst_len, GFP_KERNEL);
	if (!dst)
		return -ENOMEM;

	if (req->iv)
		memcpy(iv, req->iv, crypto_skcipher_ivsize(tfm));

	ret = ccm3310_sm4_crypt(ctx->dev, &ctx->key_id, CCM3310_MODE_CBC,
				iv, crypto_skcipher_ivsize(tfm),
				sg_virt(req->src), req->cryptlen,
				dst, &dst_len);

	if (ret == 0)
		memcpy(sg_virt(req->dst), dst, dst_len);

	kfree(dst);
	return ret;
}

static int ccm3310_sm4_decrypt(struct skcipher_request *req)
{
	struct crypto_skcipher *tfm = crypto_skcipher_reqtfm(req);
	struct ccm3310_sm4_ctx *ctx = crypto_skcipher_ctx(tfm);
	size_t dst_len = req->cryptlen;
	u8 *dst, iv[SM4_IV_SIZE] = {0};
	int ret;

	if (req->cryptlen == 0)
		return 0;

	dst = kmalloc(dst_len, GFP_KERNEL);
	if (!dst)
		return -ENOMEM;

	if (req->iv)
		memcpy(iv, req->iv, crypto_skcipher_ivsize(tfm));

	ret = ccm3310_sm4_crypt(ctx->dev, &ctx->key_id, CCM3310_MODE_CBC,
				iv, crypto_skcipher_ivsize(tfm),
				sg_virt(req->src), req->cryptlen,
				dst, &dst_len);

	if (ret == 0)
		memcpy(sg_virt(req->dst), dst, dst_len);

	kfree(dst);
	return ret;
}

static int ccm3310_sm4_init(struct crypto_skcipher *tfm)
{
	struct ccm3310_sm4_ctx *ctx = crypto_skcipher_ctx(tfm);

	memset(ctx, 0, sizeof(*ctx));
	return 0;
}

static void ccm3310_sm4_exit(struct crypto_skcipher *tfm)
{
	struct ccm3310_sm4_ctx *ctx = crypto_skcipher_ctx(tfm);

	memset(ctx, 0, sizeof(*ctx));
}

/* ==========================================================================
 * Algorithm Definitions
 * ========================================================================== */

/* SM4 ECB */
static struct ccm3310_sm4_alg ccm3310_sm4_ecb_alg = {
	.mode = CCM3310_MODE_ECB,
	.alg = {
		.base.cra_name = "ecb(sm4)",
		.base.cra_driver_name = "ecb(ccm3310-sm4)",
		.base.cra_priority = 400,
		.base.cra_blocksize = SM4_BLOCK_SIZE,
		.base.cra_ctxsize = sizeof(struct ccm3310_sm4_ctx),
		.base.cra_module = THIS_MODULE,
		.init = ccm3310_sm4_init,
		.exit = ccm3310_sm4_exit,
		.setkey = ccm3310_sm4_setkey,
		.encrypt = ccm3310_sm4_encrypt,
		.decrypt = ccm3310_sm4_decrypt,
		.min_keysize = SM4_KEY_SIZE,
		.max_keysize = SM4_KEY_SIZE,
		.ivsize = 0,
		.chunksize = SM4_BLOCK_SIZE,
	},
};

/* SM4 CBC */
static struct ccm3310_sm4_alg ccm3310_sm4_cbc_alg = {
	.mode = CCM3310_MODE_CBC,
	.alg = {
		.base.cra_name = "cbc(sm4)",
		.base.cra_driver_name = "cbc(ccm3310-sm4)",
		.base.cra_priority = 400,
		.base.cra_blocksize = SM4_BLOCK_SIZE,
		.base.cra_ctxsize = sizeof(struct ccm3310_sm4_ctx),
		.base.cra_module = THIS_MODULE,
		.init = ccm3310_sm4_init,
		.exit = ccm3310_sm4_exit,
		.setkey = ccm3310_sm4_setkey,
		.encrypt = ccm3310_sm4_encrypt,
		.decrypt = ccm3310_sm4_decrypt,
		.min_keysize = SM4_KEY_SIZE,
		.max_keysize = SM4_KEY_SIZE,
		.ivsize = SM4_IV_SIZE,
		.chunksize = SM4_BLOCK_SIZE,
	},
};

static struct ccm3310_sm4_alg *ccm3310_sm4_algs[] = {
	&ccm3310_sm4_ecb_alg,
	&ccm3310_sm4_cbc_alg,
};

/* ==========================================================================
 * Algorithm Registration
 * ========================================================================== */

int ccm3310_register_sm4(struct ccm3310_dev *dev)
{
	int i, ret = 0;

	for (i = 0; i < ARRAY_SIZE(ccm3310_sm4_algs); i++) {
		ccm3310_sm4_algs[i]->dev = dev;
		ret = crypto_register_skcipher(&ccm3310_sm4_algs[i]->alg);
		if (ret) {
			pr_err("Failed to register SM4 %s: %d\n",
			       ccm3310_sm4_algs[i]->alg.base.cra_name, ret);
			goto fail;
		}
	}

	pr_info("CCM3310 SM4 algorithms registered (ECB, CBC)\n");
	return 0;

fail:
	while (--i >= 0)
		crypto_unregister_skcipher(&ccm3310_sm4_algs[i]->alg);
	return ret;
}

void ccm3310_unregister_sm4(void)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(ccm3310_sm4_algs); i++)
		crypto_unregister_skcipher(&ccm3310_sm4_algs[i]->alg);

	pr_info("CCM3310 SM4 algorithms unregistered\n");
}

EXPORT_SYMBOL_GPL(ccm3310_register_sm4);
EXPORT_SYMBOL_GPL(ccm3310_unregister_sm4);
