// SPDX-License-Identifier: GPL-2.0
/*
 * CCM3310S-T SPI Bus Driver
 * 苏州国芯科技有限公司 CCM3310S-T 安全芯片 SPI 总线驱动
 */

#include "ccm3310.h"
#include <linux/delay.h>
#include <linux/gpio.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_gpio.h>
#include <linux/pm_runtime.h>
#include <linux/spi/spi.h>
#include <linux/version.h>

#define CCM3310_DRIVER_NAME "ccm3310-spi"

struct ccm3310_spi_dt_data {
  int gpio_ready;
  int gpio_wake;
  int gpio_pwr;
  bool use_crc;
  u32 max_speed;
};

static const struct of_device_id ccm3310_spi_of_match[] = {
    {
        .compatible = "ccore,ccm3310s-t",
    },
    {
        .compatible = "ccore,ccm3310",
    },
    {}};
MODULE_DEVICE_TABLE(of, ccm3310_spi_of_match);

static int ccm3310_spi_dt_parse(struct spi_device *spi,
                                struct ccm3310_spi_dt_data *data) {
  struct device_node *np = spi->dev.of_node;

  if (!np)
    return -ENODEV;

  data->gpio_ready = of_get_named_gpio(np, "ready-gpios", 0);
  data->gpio_wake = of_get_named_gpio(np, "wake-gpios", 0);
  data->gpio_pwr = of_get_named_gpio(np, "pwr-gpios", 0);
  data->use_crc = of_property_read_bool(np, "use-crc");
  //   of_property_read_u32(np, "spi-max-frequency", &data->max_speed);
  //   if (!data->max_speed)
  //     data->max_speed = CCM3310_SPI_MAX_SPEED_HZ;
  data->max_speed = 1000000; /* Default to 1 MHz */
  return 0;
}

static int ccm3310_spi_probe(struct spi_device *spi) {
  struct ccm3310_spi_dt_data dt_data;
  struct ccm3310_dev *dev;
  int ret;

  ret = ccm3310_spi_dt_parse(spi, &dt_data);
  if (ret)
    return ret;

  dev = devm_kzalloc(&spi->dev, sizeof(*dev), GFP_KERNEL);
  if (!dev)
    return -ENOMEM;

  dev->spi = spi;
  mutex_init(&dev->lock);
  init_waitqueue_head(&dev->ready);
  dev->use_crc = dt_data.use_crc;

  spi->mode = CCM3310_SPI_MODE;
  spi->bits_per_word = CCM3310_SPI_WORD_SIZE;
  spi->max_speed_hz = min(spi->max_speed_hz, dt_data.max_speed);

  ret = spi_setup(spi);
  if (ret)
    return ret;

  if (dt_data.gpio_ready >= 0) {
    ret = devm_gpio_request_one(&spi->dev, dt_data.gpio_ready, GPIOF_IN,
                                "ccm3310_ready");
    if (!ret)
      dev->gpio_ready = gpio_to_desc(dt_data.gpio_ready);
  }

  if (dt_data.gpio_wake >= 0) {
    ret = devm_gpio_request_one(&spi->dev, dt_data.gpio_wake,
                                GPIOF_OUT_INIT_LOW, "ccm3310_wake");
    if (!ret)
      dev->gpio_wake = gpio_to_desc(dt_data.gpio_wake);
  }

  if (dt_data.gpio_pwr >= 0) {
    ret = devm_gpio_request_one(&spi->dev, dt_data.gpio_pwr, GPIOF_OUT_INIT_LOW,
                                "ccm3310_pwr");
    if (!ret) {
      dev->gpio_pwr = gpio_to_desc(dt_data.gpio_pwr);
      /* Power on the device */
      ssleep(1);
      gpiod_set_value(dev->gpio_pwr, 1);
      ssleep(1);
    }
  }
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 1, 0)
  spi_set_drvdata(spi, dev);
#else
  dev_set_drvdata(&spi->dev, dev);
#endif

    ret = ccm3310_wake_device(dev);
    if (ret)
      return ret;

    ret = ccm3310_get_version(dev);
    if (ret)
      return ret;

    ccm3310_get_sn(dev);

  /* Register SM4 algorithms */
  ret = ccm3310_register_sm4(dev);
  if (ret) {
    dev_err(&spi->dev, "Failed to register SM4: %d\n", ret);
    return ret;
  }

  /* Register SM3 algorithm */
  ret = ccm3310_register_sm3(dev);
  if (ret) {
    dev_err(&spi->dev, "Failed to register SM3: %d\n", ret);
    ccm3310_unregister_sm4();
    return ret;
  }

  /* Register SM2 algorithm */
  ret = ccm3310_register_sm2(dev);
  if (ret) {
    dev_err(&spi->dev, "Failed to register SM2: %d\n", ret);
    ccm3310_unregister_sm3();
    ccm3310_unregister_sm4();
    return ret;
  }

#if LINUX_VERSION_CODE >= KERNEL_VERSION(11, 0, 0)
  pm_runtime_set_active(&spi->dev);
#endif
  device_enable_async_suspend(&spi->dev);

  dev_info(&spi->dev, "CCM3310S-T driver initialized: SM4, SM3, SM2\n");

  return 0;
}

static int ccm3310_spi_remove(struct spi_device *spi) {
  struct ccm3310_dev *dev = spi_get_drvdata(spi);

  if (dev) {
    ccm3310_unregister_sm2();
    ccm3310_unregister_sm3();
    ccm3310_unregister_sm4();
    mutex_destroy(&dev->lock);
  }

  return 0;
}

#if defined(CONFIG_PM_SLEEP) || defined(CONFIG_PM_RUNTIME)
static int ccm3310_spi_suspend(struct device *dev) {
#if LINUX_VERSION_CODE >= KERNEL_VERSION(13, 0, 0)
  return 0;
#else
  struct spi_device *spi = to_spi_device(dev);
  struct ccm3310_dev *ccm_dev = spi_get_drvdata(spi);
  if (ccm_dev && ccm_dev->gpio_wake)
    gpiod_set_value(ccm_dev->gpio_wake, 1);
  return 0;
#endif
}

static int ccm3310_spi_resume(struct device *dev) {
#if LINUX_VERSION_CODE >= KERNEL_VERSION(13, 0, 0)
  return 0;
#else
  struct spi_device *spi = to_spi_device(dev);
  struct ccm3310_dev *ccm_dev = spi_get_drvdata(spi);
  if (ccm_dev && ccm_dev->gpio_wake)
    return ccm3310_wake_device(ccm_dev);
  return 0;
#endif
}
#endif

#if LINUX_VERSION_CODE >= KERNEL_VERSION(13, 0, 0)
static DEFINE_RUNTIME_DEV_PM_OPS(ccm3310_spi_pm_ops, ccm3310_spi_suspend,
                                 ccm3310_spi_resume, NULL);
#else
static const struct dev_pm_ops ccm3310_spi_pm_ops = {
    SET_SYSTEM_SLEEP_PM_OPS(ccm3310_spi_suspend, ccm3310_spi_resume)
        SET_RUNTIME_PM_OPS(ccm3310_spi_suspend, ccm3310_spi_resume, NULL)};
#endif

static struct spi_driver ccm3310_spi_driver = {
    .driver =
        {
            .name = CCM3310_DRIVER_NAME,
            .owner = THIS_MODULE,
            .of_match_table = ccm3310_spi_of_match,
#if LINUX_VERSION_CODE >= KERNEL_VERSION(13, 0, 0)
            .pm = pm_ptr(&ccm3310_spi_pm_ops),
#else
            .pm = &ccm3310_spi_pm_ops,
#endif
        },
    .probe = ccm3310_spi_probe,
    .remove = ccm3310_spi_remove,
};

static int __init ccm3310_spi_init(void) {
  pr_info("CCM3310S-T SPI Driver: SM4, SM3, SM2\n");
  return spi_register_driver(&ccm3310_spi_driver);
}

static void __exit ccm3310_spi_exit(void) {
  spi_unregister_driver(&ccm3310_spi_driver);
}

module_init(ccm3310_spi_init);
module_exit(ccm3310_spi_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("CCore Technology");
MODULE_DESCRIPTION("CCore CCM3310S-T SPI Driver (SM4/SM3/SM2)");
MODULE_VERSION("1.0.0");
