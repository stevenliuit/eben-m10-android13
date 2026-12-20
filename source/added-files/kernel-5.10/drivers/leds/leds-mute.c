// SPDX-License-Identifier: GPL-2.0
//
// Rockchip mute button + dual-color mute LED driver
//
// Replicates the vendor "rk3399,mute_leds" behavior on Linux 5.10:
//   - reads a mute key GPIO (active low)
//   - on each key press toggles the mute state
//   - drives a red and a white mute indicator LED
//   - reports KEY_MUTE to the input subsystem
//

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/platform_device.h>
#include <linux/gpio/consumer.h>
#include <linux/input.h>
#include <linux/interrupt.h>
#include <linux/leds.h>
#include <linux/of.h>
#include <linux/slab.h>

struct mute_leds {
	struct device *dev;
	struct gpio_desc *key;
	struct gpio_desc *red;
	struct gpio_desc *white;
	struct input_dev *input;
	struct led_classdev red_led;
	struct led_classdev white_led;
	bool muted;
};

static void mute_leds_apply(struct mute_leds *m)
{
	gpiod_set_value_cansleep(m->red, m->muted);
	gpiod_set_value_cansleep(m->white, !m->muted);
}

static irqreturn_t mute_leds_isr(int irq, void *data)
{
	struct mute_leds *m = data;

	m->muted = !m->muted;
	mute_leds_apply(m);

	input_report_key(m->input, KEY_MUTE, 1);
	input_sync(m->input);
	input_report_key(m->input, KEY_MUTE, 0);
	input_sync(m->input);

	return IRQ_HANDLED;
}

static void mute_leds_red_brightness_set(struct led_classdev *led_cdev,
					 enum led_brightness value)
{
	struct mute_leds *m = container_of(led_cdev, struct mute_leds, red_led);

	m->muted = value ? true : false;
	gpiod_set_value_cansleep(m->red, m->muted);
}

static void mute_leds_white_brightness_set(struct led_classdev *led_cdev,
					   enum led_brightness value)
{
	struct mute_leds *m = container_of(led_cdev, struct mute_leds, white_led);

	m->muted = value ? false : true;
	gpiod_set_value_cansleep(m->white, value ? true : false);
}

static int mute_leds_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct mute_leds *m;
	int irq, ret;

	m = devm_kzalloc(dev, sizeof(*m), GFP_KERNEL);
	if (!m)
		return -ENOMEM;

	m->dev = dev;
	platform_set_drvdata(pdev, m);

	m->key = devm_gpiod_get(dev, "mute", GPIOD_IN);
	if (IS_ERR(m->key)) {
		dev_err(dev, "failed to get mute gpio\n");
		return PTR_ERR(m->key);
	}

	m->red = devm_gpiod_get(dev, "red", GPIOD_OUT_LOW);
	if (IS_ERR(m->red)) {
		dev_err(dev, "failed to get red led gpio\n");
		return PTR_ERR(m->red);
	}

	m->white = devm_gpiod_get(dev, "white", GPIOD_OUT_HIGH);
	if (IS_ERR(m->white)) {
		dev_err(dev, "failed to get white led gpio\n");
		return PTR_ERR(m->white);
	}

	m->input = devm_input_allocate_device(dev);
	if (!m->input)
		return -ENOMEM;

	m->input->name = "mute-keys";
	m->input->phys = "mute-keys/input0";
	m->input->dev.parent = dev;
	input_set_capability(m->input, EV_KEY, KEY_MUTE);

	ret = input_register_device(m->input);
	if (ret) {
		dev_err(dev, "failed to register input device\n");
		return ret;
	}

	m->red_led.name = "rec_mute_led";
	m->red_led.max_brightness = 1;
	m->red_led.brightness_set = mute_leds_red_brightness_set;
	m->red_led.default_trigger = NULL;

	ret = devm_led_classdev_register(dev, &m->red_led);
	if (ret)
		dev_warn(dev, "failed to register red led\n");

	m->white_led.name = "play_mute_led";
	m->white_led.max_brightness = 1;
	m->white_led.brightness_set = mute_leds_white_brightness_set;

	ret = devm_led_classdev_register(dev, &m->white_led);
	if (ret)
		dev_warn(dev, "failed to register white led\n");

	m->muted = false;
	mute_leds_apply(m);

	irq = gpiod_to_irq(m->key);
	if (irq < 0) {
		dev_err(dev, "failed to get mute irq\n");
		return irq;
	}

	ret = devm_request_threaded_irq(dev, irq, NULL, mute_leds_isr,
					IRQF_TRIGGER_FALLING | IRQF_ONESHOT,
					"mute-keys", m);
	if (ret) {
		dev_err(dev, "failed to request mute irq\n");
		return ret;
	}

	device_init_wakeup(dev, true);
	dev_info(dev, "mute button + leds registered\n");

	return 0;
}

static const struct of_device_id mute_leds_of_match[] = {
	{ .compatible = "rk3399,mute_leds" },
	{ }
};
MODULE_DEVICE_TABLE(of, mute_leds_of_match);

static struct platform_driver mute_leds_driver = {
	.probe = mute_leds_probe,
	.driver = {
		.name = "mute-leds",
		.of_match_table = mute_leds_of_match,
	},
};
module_platform_driver(mute_leds_driver);

MODULE_DESCRIPTION("Rockchip mute button and dual-color LED driver");
MODULE_LICENSE("GPL v2");
