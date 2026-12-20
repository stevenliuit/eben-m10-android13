// SPDX-License-Identifier: GPL-2.0
/*
 * CCM3310S-T SM3 Driver
 * 苏州国芯科技有限公司 CCM3310S-T 安全芯片 SM3国密哈希驱动
 *
 * Copyright (C) 2024 CCore Technology (Suzhou) Co., Ltd.
 *
 * Linux Crypto API implementation for SM3 hash algorithm.
 * SM3 produces a 256-bit (32-byte) hash value.
 */

#include <crypto/algapi.h>
#include <crypto/internal/hash.h>
#include <crypto/scatterwalk.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/scatterlist.h>
#include "ccm3310.h"

/* ==========================================================================
 * SM3 Constants
 * ========================================================================== */

#define SM3_DIGEST_SIZE		32
#define SM3_BLOCK_SIZE		64

/* ==========================================================================
 * SM3 Operations
 * ========================================================================== */

static int ccm3310_sm3_init(struct ccm3310_dev *dev)
{
	u8 out[1];
	size_t out_len = sizeof(out);
	int ret;

	mutex_lock(&dev->lock);
	ret = ccm3310_send_command(dev, CCM3310_CLA_NO_CRC,
				   CCM3310_CMD_HASH_INIT, 0, 0,
				   NULL, 0, 0, out, &out_len);
	mutex_unlock(&dev->lock);

	return ret;
}

static int ccm3310_sm3_update(struct ccm3310_dev *dev, const u8 *data, size_t len)
{
	u8 out[1];
	size_t out_len = sizeof(out);
	int ret;

	mutex_lock(&dev->lock);
	ret = ccm3310_send_command(dev, CCM3310_CLA_NO_CRC,
				   CCM3310_CMD_HASH_UPDATE, 0, 0,
				   (u8 *)data, len, 0, out, &out_len);
	mutex_unlock(&dev->lock);

	return ret;
}

static int ccm3310_sm3_final(struct ccm3310_dev *dev, u8 *hash, size_t *hash_len)
{
	u8 out[SM3_DIGEST_SIZE];
	size_t out_len = sizeof(out);
	int ret;

	mutex_lock(&dev->lock);
	ret = ccm3310_send_command(dev, CCM3310_CLA_NO_CRC,
				   CCM3310_CMD_HASH_FINAL, 0, 0,
				   NULL, 0, 0, out, &out_len);
	mutex_unlock(&dev->lock);

	if (ret == 0) {
		memcpy(hash, out, out_len);
		*hash_len = out_len;
	}

	return ret;
}

static int ccm3310_sm3_digest(struct ccm3310_dev *dev, const u8 *data,
			      size_t len, u8 *hash, size_t *hash_len)
{
	u8 out[SM3_DIGEST_SIZE];
	size_t out_len = sizeof(out);
	int ret;

	mutex_lock(&dev->lock);
	ret = ccm3310_send_command(dev, CCM3310_CLA_NO_CRC,
				   CCM3310_CMD_HASH_ONCE, 0, 0,
				   (u8 *)data, len, 0, out, &out_len);
	mutex_unlock(&dev->lock);

	if (ret == 0) {
		memcpy(hash, out, out_len);
		*hash_len = out_len;
	}

	return ret;
}

/* ==========================================================================
 * Linux Crypto API AHASH Implementation
 * ========================================================================== */

struct ccm3310_sm3_ctx {
	struct ccm3310_dev	*dev;
	unsigned int		sg_size;
};

static int ccm3310_sm3_init_ahash(struct ahash_request *req)
{
	struct ccm3310_sm3_ctx *ctx = crypto_ahash_ctx(crypto_ahash_reqtfm(req));

	ctx->sg_size = 0;
	return 0;
}

static int ccm3310_sm3_update_ahash(struct ahash_request *req)
{
	struct crypto_ahash *tfm = crypto_ahash_reqtfm(req);
	struct ccm3310_sm3_ctx *ctx = crypto_ahash_ctx(tfm);
	struct ccm3310_dev *dev = ctx->dev;
	struct scatterlist *sg = req->src;
	unsigned int nbytes = req->nbytes;
	size_t len;
	int ret = 0;

	while (nbytes > 0) {
		len = min(nbytes, (unsigned int)PAGE_SIZE);
		ret = ccm3310_sm3_update(dev, sg_virt(sg), len);
		if (ret)
			return ret;

		nbytes -= len;
		sg = sg_next(sg);
	}

	return ret;
}

static int ccm3310_sm3_final_ahash(struct ahash_request *req)
{
	struct crypto_ahash *tfm = crypto_ahash_reqtfm(req);
	struct ccm3310_sm3_ctx *ctx = crypto_ahash_ctx(tfm);
	struct ccm3310_dev *dev = ctx->dev;
	size_t hash_len = SM3_DIGEST_SIZE;
	int ret;

	ret = ccm3310_sm3_final(dev, req->result, &hash_len);
	if (ret)
		return ret;

	if (hash_len != crypto_ahash_digestsize(tfm))
		return -EINVAL;

	return 0;
}

static int ccm3310_sm3_digest_ahash(struct ahash_request *req)
{
	struct crypto_ahash *tfm = crypto_ahash_reqtfm(req);
	struct ccm3310_sm3_ctx *ctx = crypto_ahash_ctx(tfm);
	struct ccm3310_dev *dev = ctx->dev;
	size_t hash_len = SM3_DIGEST_SIZE;
	struct scatterlist *sg = req->src;
	unsigned int nbytes = req->nbytes;
	u8 *data;
	size_t len;
	int ret;

	/* For small data, process directly */
	if (nbytes <= PAGE_SIZE) {
		data = kmalloc(nbytes, GFP_KERNEL);
		if (!data)
			return -ENOMEM;

		scatterwalk_map_and_copy(data, sg, 0, nbytes, 0);
		ret = ccm3310_sm3_digest(dev, data, nbytes, req->result, &hash_len);
		kfree(data);
		return ret;
	}

	/* For larger data, use multi-shot */
	ret = ccm3310_sm3_init(dev);
	if (ret)
		return ret;

	while (nbytes > 0) {
		len = min(nbytes, (unsigned int)PAGE_SIZE);
		data = kmalloc(len, GFP_KERNEL);
		if (!data)
			return -ENOMEM;

		scatterwalk_map_and_copy(data, sg, 0, len, 0);
		ret = ccm3310_sm3_update(dev, data, len);
		kfree(data);
		if (ret)
			return ret;

		nbytes -= len;
		sg = sg_next(sg);
	}

	return ccm3310_sm3_final_ahash(req);
}

static int ccm3310_sm3_import_ahash(struct ahash_request *req, const void *in)
{
	return 0;
}

static int ccm3310_sm3_export_ahash(struct ahash_request *req, void *out)
{
	return 0;
}

static int ccm3310_sm3_setkey_ahash(struct crypto_ahash *tfm, const u8 *key,
				    unsigned int keylen)
{
	return 0;
}

static int ccm3310_sm3_cra_init(struct crypto_tfm *tfm)
{
	struct ccm3310_sm3_ctx *ctx = crypto_tfm_ctx(tfm);

	ctx->sg_size = 0;
	return 0;
}

/* SM3 Algorithm */
static struct ahash_alg ccm3310_sm3_alg = {
	.init = ccm3310_sm3_init_ahash,
	.update = ccm3310_sm3_update_ahash,
	.final = ccm3310_sm3_final_ahash,
	.digest = ccm3310_sm3_digest_ahash,
	.export = ccm3310_sm3_export_ahash,
	.import = ccm3310_sm3_import_ahash,
	.setkey = ccm3310_sm3_setkey_ahash,
	.halg = {
		.digestsize = SM3_DIGEST_SIZE,
		.statesize = sizeof(u8),
		.base = {
			.cra_name = "sm3",
			.cra_driver_name = "sm3(ccm3310)",
			.cra_priority = 400,
			.cra_blocksize = SM3_BLOCK_SIZE,
			.cra_ctxsize = sizeof(struct ccm3310_sm3_ctx),
			.cra_module = THIS_MODULE,
			.cra_init = ccm3310_sm3_cra_init,
		},
	},
};

/* ==========================================================================
 * Algorithm Registration
 * ========================================================================== */

int ccm3310_register_sm3(struct ccm3310_dev *dev)
{
	int ret;

	ret = crypto_register_ahash(&ccm3310_sm3_alg);
	if (ret) {
		pr_err("Failed to register SM3: %d\n", ret);
		return ret;
	}

	pr_info("CCM3310 SM3 algorithms registered\n");
	return 0;
}

void ccm3310_unregister_sm3(void)
{
	crypto_unregister_ahash(&ccm3310_sm3_alg);
	pr_info("CCM3310 SM3 algorithms unregistered\n");
}

EXPORT_SYMBOL_GPL(ccm3310_register_sm3);
EXPORT_SYMBOL_GPL(ccm3310_unregister_sm3);
