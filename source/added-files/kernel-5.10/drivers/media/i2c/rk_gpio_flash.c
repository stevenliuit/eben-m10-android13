// SPDX-License-Identifier: GPL-2.0
/*
 * Rockchip simple LED flash driver
 *
 * Two hardware variants are supported:
 *
 *  - the legacy "two GPIO" LED (enable + trigger/strobe), and
 *  - the 1r1b-m10 flash LED driver IC on i2c4 @ 0x63 (AW36518 / SY7803
 *    class), which needs a power-gate GPIO (cam_board.xml VCMGpioPwdn,
 *    gpio2_6) before it answers on the bus, and is then controlled through
 *    register 0x01: 0x80 = off, 0x8b = torch, 0x8f = flash.
 *
 * Both are exposed as a V4L2 flash sub-device so that the camera HAL and
 * rkaiq can drive torch/flash mode through the standard V4L2 flash controls.
 */

#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/compat.h>
#include <linux/ktime.h>
#include <linux/module.h>
#include <linux/time.h>
#include <linux/version.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/workqueue.h>
#include <linux/rk-camera-module.h>
#include <linux/rk-led-flash.h>
#include <media/media-entity.h>
#include <media/v4l2-async.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-subdev.h>

#define DRIVER_VERSION			KERNEL_VERSION(0, 0x02, 0x0)
#define GPIO_FLASH_NAME			"gpio-flash"

#define GPIO_FLASH_MIN_INTENSITY	0
#define GPIO_FLASH_MAX_INTENSITY	1000000
#define GPIO_FLASH_DEFAULT_INTENSITY	500000

#define GPIO_FLASH_MIN_TIMEOUT		10000
#define GPIO_FLASH_MAX_TIMEOUT		1000000

/* flash LED driver IC (i2c) */
#define FLASH_IC_REG_MODE		0x01
#define FLASH_IC_MODE_OFF		0x80
#define FLASH_IC_MODE_TORCH		0x8b
#define FLASH_IC_MODE_FLASH		0x8f

struct rk_gpio_flash {
	struct device			*dev;
	struct v4l2_subdev		sd;
	struct v4l2_ctrl_handler	ctrls;
	struct v4l2_ctrl		*flash_brt;
	struct v4l2_ctrl		*torch_brt;
	struct gpio_desc		*en_gpio;
	struct gpio_desc		*trig_gpio;
	struct gpio_desc		*pwr_gpio;
	struct i2c_adapter		*adap;
	u16				i2c_addr;
	struct mutex			lock;
	struct delayed_work		flash_off_work;
	struct __kernel_old_timeval	timestamp;
	u32				timeout;
	u32				timeout_max;
	u32				module_index;
	const char			*module_facing;
	struct device_node		*led_node;
	enum v4l2_flash_led_mode	cur_mode;
};

static inline struct rk_gpio_flash *to_rk_gpio_flash(struct v4l2_subdev *sd)
{
	return container_of(sd, struct rk_gpio_flash, sd);
}

static int rk_gpio_flash_ic_write(struct rk_gpio_flash *flash, u8 reg, u8 val)
{
	struct i2c_msg msg;
	u8 buf[2] = { reg, val };
	int ret;

	if (!flash->adap)
		return -ENODEV;

	msg.addr = flash->i2c_addr;
	msg.flags = 0;
	msg.len = 2;
	msg.buf = buf;

	ret = i2c_transfer(flash->adap, &msg, 1);
	if (ret == 1)
		return 0;
	return ret < 0 ? ret : -EIO;
}

static int rk_gpio_flash_ic_mode(struct rk_gpio_flash *flash, u8 mode)
{
	int ret;

	if (!flash->adap)
		return -ENODEV;

	if (flash->pwr_gpio) {
		gpiod_set_value_cansleep(flash->pwr_gpio, 1);
		msleep(5);
	}

	ret = rk_gpio_flash_ic_write(flash, FLASH_IC_REG_MODE, mode);
	if (ret)
		dev_err_ratelimited(flash->dev,
				    "flash ic write mode 0x%02x failed: %d\n",
				    mode, ret);
	return ret;
}

static void rk_gpio_flash_hw_off(struct rk_gpio_flash *flash)
{
	if (flash->adap) {
		rk_gpio_flash_ic_mode(flash, FLASH_IC_MODE_OFF);
		return;
	}

	gpiod_set_value_cansleep(flash->trig_gpio, 0);
	gpiod_set_value_cansleep(flash->en_gpio, 0);
}

static void rk_gpio_flash_flash_off_work(struct work_struct *work)
{
	struct rk_gpio_flash *flash = container_of(to_delayed_work(work),
					struct rk_gpio_flash, flash_off_work);

	mutex_lock(&flash->lock);
	rk_gpio_flash_hw_off(flash);
	if (flash->cur_mode == V4L2_FLASH_LED_MODE_FLASH)
		flash->cur_mode = V4L2_FLASH_LED_MODE_NONE;
	mutex_unlock(&flash->lock);
}

static int rk_gpio_flash_set_mode(struct rk_gpio_flash *flash, int mode)
{
	int ret = 0;

	switch (mode) {
	case V4L2_FLASH_LED_MODE_TORCH:
		if (flash->adap) {
			ret = rk_gpio_flash_ic_mode(flash, FLASH_IC_MODE_TORCH);
		} else {
			gpiod_set_value_cansleep(flash->en_gpio, 1);
			gpiod_set_value_cansleep(flash->trig_gpio, 1);
		}
		flash->timestamp = ns_to_kernel_old_timeval(ktime_get_ns());
		break;
	case V4L2_FLASH_LED_MODE_FLASH:
		/* armed: keep the LED off until the software strobe */
		if (flash->adap)
			ret = rk_gpio_flash_ic_mode(flash, FLASH_IC_MODE_OFF);
		else {
			gpiod_set_value_cansleep(flash->en_gpio, 1);
			gpiod_set_value_cansleep(flash->trig_gpio, 0);
		}
		break;
	case V4L2_FLASH_LED_MODE_NONE:
	default:
		rk_gpio_flash_hw_off(flash);
		mode = V4L2_FLASH_LED_MODE_NONE;
		break;
	}

	flash->cur_mode = mode;

	return ret;
}

static int rk_gpio_flash_s_ctrl(struct v4l2_ctrl *ctrl)
{
	struct rk_gpio_flash *flash =
		container_of(ctrl->handler, struct rk_gpio_flash, ctrls);
	int ret = 0;

	if (ctrl->id == V4L2_CID_FLASH_LED_MODE ||
	    ctrl->id == V4L2_CID_FLASH_STROBE ||
	    ctrl->id == V4L2_CID_FLASH_STROBE_STOP)
		cancel_delayed_work_sync(&flash->flash_off_work);

	mutex_lock(&flash->lock);

	switch (ctrl->id) {
	case V4L2_CID_FLASH_LED_MODE:
		ret = rk_gpio_flash_set_mode(flash, ctrl->val);
		break;
	case V4L2_CID_FLASH_STROBE:
		if (flash->cur_mode != V4L2_FLASH_LED_MODE_FLASH) {
			ret = -EBUSY;
			break;
		}
		if (flash->adap) {
			ret = rk_gpio_flash_ic_mode(flash, FLASH_IC_MODE_FLASH);
		} else {
			gpiod_set_value_cansleep(flash->en_gpio, 1);
			gpiod_set_value_cansleep(flash->trig_gpio, 1);
		}
		flash->timestamp = ns_to_kernel_old_timeval(ktime_get_ns());
		if (flash->timeout)
			schedule_delayed_work(&flash->flash_off_work,
					      msecs_to_jiffies(flash->timeout / 1000));
		break;
	case V4L2_CID_FLASH_STROBE_STOP:
		rk_gpio_flash_hw_off(flash);
		break;
	case V4L2_CID_FLASH_TIMEOUT:
		flash->timeout = ctrl->val;
		break;
	case V4L2_CID_FLASH_TORCH_INTENSITY:
	case V4L2_CID_FLASH_INTENSITY:
		/* fixed intensity LED driver */
		break;
	default:
		ret = -EINVAL;
		break;
	}

	mutex_unlock(&flash->lock);

	return ret;
}

static int rk_gpio_flash_g_volatile_ctrl(struct v4l2_ctrl *ctrl)
{
	switch (ctrl->id) {
	case V4L2_CID_FLASH_FAULT:
		ctrl->val = 0;
		break;
	default:
		return -EINVAL;
	}

	return 0;
}

static const struct v4l2_ctrl_ops rk_gpio_flash_ctrl_ops = {
	.s_ctrl = rk_gpio_flash_s_ctrl,
	.g_volatile_ctrl = rk_gpio_flash_g_volatile_ctrl,
};

static int rk_gpio_flash_init_controls(struct rk_gpio_flash *flash)
{
	struct v4l2_ctrl_handler *hdl = &flash->ctrls;
	struct v4l2_ctrl *fault;
	int ret;

	v4l2_ctrl_handler_init(hdl, 8);

	v4l2_ctrl_new_std_menu(hdl, &rk_gpio_flash_ctrl_ops,
			       V4L2_CID_FLASH_LED_MODE,
			       V4L2_FLASH_LED_MODE_TORCH, ~0x7,
			       V4L2_FLASH_LED_MODE_NONE);

	v4l2_ctrl_new_std_menu(hdl, &rk_gpio_flash_ctrl_ops,
			       V4L2_CID_FLASH_STROBE_SOURCE,
			       V4L2_FLASH_STROBE_SOURCE_SOFTWARE, ~0x1, 0);

	v4l2_ctrl_new_std(hdl, &rk_gpio_flash_ctrl_ops,
			  V4L2_CID_FLASH_STROBE, 0, 0, 0, 0);
	v4l2_ctrl_new_std(hdl, &rk_gpio_flash_ctrl_ops,
			  V4L2_CID_FLASH_STROBE_STOP, 0, 0, 0, 0);

	v4l2_ctrl_new_std(hdl, &rk_gpio_flash_ctrl_ops,
			  V4L2_CID_FLASH_TIMEOUT,
			  GPIO_FLASH_MIN_TIMEOUT, flash->timeout_max,
			  10000, flash->timeout_max);
	flash->timeout = flash->timeout_max;

	flash->flash_brt =
		v4l2_ctrl_new_std(hdl, &rk_gpio_flash_ctrl_ops,
				  V4L2_CID_FLASH_INTENSITY,
				  GPIO_FLASH_MIN_INTENSITY,
				  GPIO_FLASH_MAX_INTENSITY, 1,
				  GPIO_FLASH_DEFAULT_INTENSITY);

	flash->torch_brt =
		v4l2_ctrl_new_std(hdl, &rk_gpio_flash_ctrl_ops,
				  V4L2_CID_FLASH_TORCH_INTENSITY,
				  GPIO_FLASH_MIN_INTENSITY,
				  GPIO_FLASH_MAX_INTENSITY, 1,
				  GPIO_FLASH_DEFAULT_INTENSITY);

	fault = v4l2_ctrl_new_std(hdl, &rk_gpio_flash_ctrl_ops,
				  V4L2_CID_FLASH_FAULT, 0,
				  V4L2_FLASH_FAULT_OVER_VOLTAGE |
				  V4L2_FLASH_FAULT_TIMEOUT |
				  V4L2_FLASH_FAULT_OVER_TEMPERATURE |
				  V4L2_FLASH_FAULT_SHORT_CIRCUIT, 0, 0);
	if (fault)
		fault->flags |= V4L2_CTRL_FLAG_VOLATILE;

	if (hdl->error) {
		ret = hdl->error;
		v4l2_ctrl_handler_free(hdl);
		return ret;
	}

	flash->sd.ctrl_handler = hdl;

	return 0;
}

static void rk_gpio_flash_get_time_info(struct v4l2_subdev *sd,
					struct __kernel_old_timeval *ti)
{
	struct rk_gpio_flash *flash = to_rk_gpio_flash(sd);

	memset(ti, 0, sizeof(*ti));
	ti->tv_sec = flash->timestamp.tv_sec;
	ti->tv_usec = flash->timestamp.tv_usec;
}

static long rk_gpio_flash_ioctl(struct v4l2_subdev *sd,
				unsigned int cmd, void *arg)
{
	long ret = 0;

	switch (cmd) {
	case RK_VIDIOC_FLASH_TIMEINFO:
		rk_gpio_flash_get_time_info(sd,
					    (struct __kernel_old_timeval *)arg);
		break;
	default:
		ret = -ENOIOCTLCMD;
		break;
	}

	return ret;
}

#ifdef CONFIG_COMPAT
#define RK_VIDIOC_COMPAT_FLASH_TIMEINFO \
	_IOR('V', BASE_VIDIOC_PRIVATE + 0, struct old_timeval32)

static long rk_gpio_flash_compat_ioctl32(struct v4l2_subdev *sd,
					 unsigned int cmd,
					 unsigned long arg)
{
	void __user *up = compat_ptr(arg);
	struct old_timeval32 *compat_t;
	struct __kernel_old_timeval t;
	long ret;

	switch (cmd) {
	case RK_VIDIOC_COMPAT_FLASH_TIMEINFO:
		compat_t = kzalloc(sizeof(*compat_t), GFP_KERNEL);
		if (!compat_t)
			return -ENOMEM;
		ret = rk_gpio_flash_ioctl(sd, RK_VIDIOC_FLASH_TIMEINFO, &t);
		if (!ret) {
			compat_t->tv_sec = t.tv_sec;
			compat_t->tv_usec = t.tv_usec;
			if (copy_to_user(up, compat_t, sizeof(*compat_t)))
				ret = -EFAULT;
		}
		kfree(compat_t);
		break;
	default:
		ret = -ENOIOCTLCMD;
		break;
	}

	return ret;
}
#endif

static const struct v4l2_subdev_core_ops rk_gpio_flash_core_ops = {
	.ioctl = rk_gpio_flash_ioctl,
#ifdef CONFIG_COMPAT
	.compat_ioctl32 = rk_gpio_flash_compat_ioctl32,
#endif
};

static const struct v4l2_subdev_ops rk_gpio_flash_ops = {
	.core = &rk_gpio_flash_core_ops,
};

static int rk_gpio_flash_parse_dt(struct rk_gpio_flash *flash)
{
	struct device *dev = flash->dev;
	struct device_node *node = dev->of_node;
	struct device_node *child;
	u32 bus, addr;
	int ret;

	ret = of_property_read_u32(node, RKMODULE_CAMERA_MODULE_INDEX,
				   &flash->module_index);
	if (ret) {
		dev_err(dev, "missing %s\n", RKMODULE_CAMERA_MODULE_INDEX);
		return ret;
	}

	ret = of_property_read_string(node, RKMODULE_CAMERA_MODULE_FACING,
				      &flash->module_facing);
	if (ret) {
		dev_err(dev, "missing %s\n", RKMODULE_CAMERA_MODULE_FACING);
		return ret;
	}

	/* optional power gate of the flash LED driver IC */
	flash->pwr_gpio = devm_gpiod_get_optional(dev, "flash-power",
						  GPIOD_OUT_HIGH);
	if (IS_ERR(flash->pwr_gpio)) {
		dev_err(dev, "failed to get flash-power-gpios: %ld\n",
			PTR_ERR(flash->pwr_gpio));
		return PTR_ERR(flash->pwr_gpio);
	}

	/* optional i2c controlled flash LED driver IC */
	if (!of_property_read_u32(node, "rockchip,flash-i2c-bus", &bus) &&
	    !of_property_read_u32(node, "rockchip,flash-i2c-addr", &addr)) {
		flash->adap = i2c_get_adapter(bus);
		if (!flash->adap) {
			dev_err(dev, "i2c adapter %u not found\n", bus);
			return -ENODEV;
		}
		flash->i2c_addr = addr;
		dev_info(dev, "flash LED driver IC on i2c%u @ 0x%02x\n",
			 bus, addr);
	}

	/* legacy two GPIO LED */
	flash->en_gpio = devm_gpiod_get_optional(dev, "flash-en", GPIOD_OUT_LOW);
	if (IS_ERR(flash->en_gpio)) {
		dev_err(dev, "failed to get flash-en-gpios: %ld\n",
			PTR_ERR(flash->en_gpio));
		ret = PTR_ERR(flash->en_gpio);
		goto err_put_adapter;
	}

	flash->trig_gpio = devm_gpiod_get_optional(dev, "flash-trigger",
						   GPIOD_OUT_LOW);
	if (IS_ERR(flash->trig_gpio)) {
		dev_err(dev, "failed to get flash-trigger-gpios: %ld\n",
			PTR_ERR(flash->trig_gpio));
		ret = PTR_ERR(flash->trig_gpio);
		goto err_put_adapter;
	}

	if (!flash->adap && (!flash->en_gpio || !flash->trig_gpio)) {
		dev_err(dev, "neither flash IC nor flash-en/flash-trigger gpios\n");
		ret = -EINVAL;
		goto err_put_adapter;
	}

	flash->timeout_max = GPIO_FLASH_MAX_TIMEOUT;

	child = of_get_child_by_name(node, "led@0");
	if (!child) {
		/* fall back to any first child node */
		child = of_get_next_child(node, NULL);
	}
	if (!child) {
		dev_err(dev, "missing led child node\n");
		ret = -EINVAL;
		goto err_put_adapter;
	}

	of_property_read_u32(child, "flash-max-timeout-us",
			     &flash->timeout_max);
	if (flash->timeout_max < GPIO_FLASH_MIN_TIMEOUT)
		flash->timeout_max = GPIO_FLASH_MAX_TIMEOUT;

	/* keep the reference for sd.fwnode */
	flash->led_node = child;

	return 0;

err_put_adapter:
	if (flash->adap) {
		i2c_put_adapter(flash->adap);
		flash->adap = NULL;
	}
	return ret;
}

static int rk_gpio_flash_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct rk_gpio_flash *flash;
	struct v4l2_subdev *sd;
	char facing;
	int ret;

	dev_info(dev, "driver version: %02x.%02x.%02x\n",
		 DRIVER_VERSION >> 16,
		 (DRIVER_VERSION & 0xff00) >> 8,
		 DRIVER_VERSION & 0x00ff);

	flash = devm_kzalloc(dev, sizeof(*flash), GFP_KERNEL);
	if (!flash)
		return -ENOMEM;

	flash->dev = dev;
	mutex_init(&flash->lock);
	INIT_DELAYED_WORK(&flash->flash_off_work, rk_gpio_flash_flash_off_work);
	flash->cur_mode = V4L2_FLASH_LED_MODE_NONE;

	ret = rk_gpio_flash_parse_dt(flash);
	if (ret)
		return ret;

	if (flash->adap) {
		/* power the IC up and leave it in a known (off) state */
		ret = rk_gpio_flash_ic_mode(flash, FLASH_IC_MODE_OFF);
		if (ret)
			dev_warn(dev, "flash LED driver IC did not answer: %d\n",
				 ret);
	}

	sd = &flash->sd;
	v4l2_subdev_init(sd, &rk_gpio_flash_ops);
	sd->dev = dev;
	sd->owner = THIS_MODULE;
	sd->flags |= V4L2_SUBDEV_FL_HAS_DEVNODE;
	sd->fwnode = of_fwnode_handle(flash->led_node);

	if (strcmp(flash->module_facing, "back") == 0)
		facing = 'b';
	else
		facing = 'f';

	snprintf(sd->name, sizeof(sd->name), "m%02d_%c_%s_led0 %s",
		 flash->module_index, facing, GPIO_FLASH_NAME, dev_name(dev));

	ret = rk_gpio_flash_init_controls(flash);
	if (ret)
		goto err_free_node;

	ret = media_entity_pads_init(&sd->entity, 0, NULL);
	if (ret)
		goto err_free_ctrl;

	sd->entity.function = MEDIA_ENT_F_FLASH;

	platform_set_drvdata(pdev, flash);

	ret = v4l2_async_register_subdev(sd);
	if (ret) {
		dev_err(dev, "failed to register v4l2 subdev: %d\n", ret);
		goto err_free_media;
	}

	dev_info(dev, "probing successful\n");

	return 0;

err_free_media:
	media_entity_cleanup(&sd->entity);
err_free_ctrl:
	v4l2_ctrl_handler_free(&flash->ctrls);
err_free_node:
	of_node_put(flash->led_node);
	if (flash->adap) {
		i2c_put_adapter(flash->adap);
		flash->adap = NULL;
	}
	return ret;
}

static int rk_gpio_flash_remove(struct platform_device *pdev)
{
	struct rk_gpio_flash *flash = platform_get_drvdata(pdev);

	cancel_delayed_work_sync(&flash->flash_off_work);
	v4l2_async_unregister_subdev(&flash->sd);
	rk_gpio_flash_hw_off(flash);
	media_entity_cleanup(&flash->sd.entity);
	v4l2_ctrl_handler_free(&flash->ctrls);
	mutex_destroy(&flash->lock);
	of_node_put(flash->led_node);
	if (flash->adap) {
		i2c_put_adapter(flash->adap);
		flash->adap = NULL;
	}

	return 0;
}

static const struct of_device_id rk_gpio_flash_of_match[] = {
	{ .compatible = "rockchip,gpio-flash" },
	{ },
};
MODULE_DEVICE_TABLE(of, rk_gpio_flash_of_match);

static struct platform_driver rk_gpio_flash_driver = {
	.driver = {
		.name = GPIO_FLASH_NAME,
		.of_match_table = rk_gpio_flash_of_match,
	},
	.probe = rk_gpio_flash_probe,
	.remove = rk_gpio_flash_remove,
};

module_platform_driver(rk_gpio_flash_driver);

MODULE_DESCRIPTION("Rockchip GPIO / I2C LED flash driver");
MODULE_LICENSE("GPL v2");
