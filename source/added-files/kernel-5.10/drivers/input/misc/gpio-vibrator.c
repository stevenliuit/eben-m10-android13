// SPDX-License-Identifier: GPL-2.0
/*
 * gpio-vibrator - simple GPIO driven vibrator exposing the timed_output
 * interface (used by the Rockchip vibrator HAL via
 * /sys/class/timed_output/vibrator/enable).
 */
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/gpio/consumer.h>
#include <linux/hrtimer.h>
#include <linux/ktime.h>
#include <linux/spinlock.h>
#include <linux/timed_output.h>

struct gpio_vibrator {
	struct timed_output_dev dev;
	struct gpio_desc *gpio;
	struct hrtimer timer;
	spinlock_t lock;
	bool active;
};

static enum hrtimer_restart gpio_vibrator_timer_expired(struct hrtimer *timer)
{
	struct gpio_vibrator *vib =
		container_of(timer, struct gpio_vibrator, timer);
	unsigned long flags;

	spin_lock_irqsave(&vib->lock, flags);
	vib->active = false;
	gpiod_set_value_cansleep(vib->gpio, 0);
	spin_unlock_irqrestore(&vib->lock, flags);

	return HRTIMER_NORESTART;
}

static void gpio_vibrator_enable(struct timed_output_dev *dev, int timeout)
{
	struct gpio_vibrator *vib =
		container_of(dev, struct gpio_vibrator, dev);
	unsigned long flags;

	spin_lock_irqsave(&vib->lock, flags);
	hrtimer_cancel(&vib->timer);

	if (timeout > 0) {
		vib->active = true;
		gpiod_set_value_cansleep(vib->gpio, 1);
		hrtimer_start(&vib->timer,
			      ktime_set(timeout / 1000,
					(timeout % 1000) * NSEC_PER_MSEC),
			      HRTIMER_MODE_REL);
	} else {
		vib->active = false;
		gpiod_set_value_cansleep(vib->gpio, 0);
	}
	spin_unlock_irqrestore(&vib->lock, flags);
}

static int gpio_vibrator_get_time(struct timed_output_dev *dev)
{
	struct gpio_vibrator *vib =
		container_of(dev, struct gpio_vibrator, dev);

	if (hrtimer_active(&vib->timer))
		return ktime_to_ms(hrtimer_get_remaining(&vib->timer));

	return 0;
}

static int gpio_vibrator_probe(struct platform_device *pdev)
{
	struct gpio_vibrator *vib;
	int ret;

	vib = devm_kzalloc(&pdev->dev, sizeof(*vib), GFP_KERNEL);
	if (!vib)
		return -ENOMEM;

	vib->gpio = devm_gpiod_get(&pdev->dev, NULL, GPIOD_OUT_LOW);
	if (IS_ERR(vib->gpio)) {
		dev_err(&pdev->dev, "failed to get vibrator gpio\n");
		return PTR_ERR(vib->gpio);
	}

	spin_lock_init(&vib->lock);
	hrtimer_init(&vib->timer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	vib->timer.function = gpio_vibrator_timer_expired;

	vib->dev.name = "vibrator";
	vib->dev.enable = gpio_vibrator_enable;
	vib->dev.get_time = gpio_vibrator_get_time;

	ret = timed_output_dev_register(&vib->dev);
	if (ret < 0) {
		dev_err(&pdev->dev, "failed to register timed output\n");
		return ret;
	}

	platform_set_drvdata(pdev, vib);
	dev_info(&pdev->dev, "gpio vibrator registered\n");

	return 0;
}

static int gpio_vibrator_remove(struct platform_device *pdev)
{
	struct gpio_vibrator *vib = platform_get_drvdata(pdev);

	timed_output_dev_unregister(&vib->dev);
	return 0;
}

static const struct of_device_id gpio_vibrator_of_match[] = {
	{ .compatible = "gpio-vibrator" },
	{ }
};
MODULE_DEVICE_TABLE(of, gpio_vibrator_of_match);

static struct platform_driver gpio_vibrator_driver = {
	.probe		= gpio_vibrator_probe,
	.remove		= gpio_vibrator_remove,
	.driver		= {
		.name		= "gpio-vibrator",
		.of_match_table	= gpio_vibrator_of_match,
	},
};
module_platform_driver(gpio_vibrator_driver);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("GPIO vibrator (timed output interface)");
