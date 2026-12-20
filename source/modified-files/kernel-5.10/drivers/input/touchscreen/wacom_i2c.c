// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Wacom Penabled Driver for I2C
 *
 * Copyright (c) 2011 - 2013 Tatsunosuke Tobita, Wacom.
 * <tobita.tatsunosuke@wacom.co.jp>
 *
 * Polling support: on some boards (Eben M10 / 1r1b-m10) the digitizer's
 * data-ready line is not usable - the pin stays high while the controller
 * happily streams reports on a plain I2C read once it has been put into
 * reporting mode with the THROW command.  In that case the report is polled
 * instead of waiting for the interrupt.
 */

#include <linux/module.h>
#include <linux/input.h>
#include <linux/input/touchscreen.h>
#include <linux/i2c.h>
#include <linux/slab.h>
#include <linux/irq.h>
#include <linux/interrupt.h>
#include <linux/gpio/consumer.h>
#include <linux/delay.h>
#include <linux/workqueue.h>
#include <asm/unaligned.h>

#define WACOM_CMD_QUERY0	0x04
#define WACOM_CMD_QUERY1	0x00
#define WACOM_CMD_QUERY2	0x33
#define WACOM_CMD_QUERY3	0x02
#define WACOM_CMD_THROW0	0x05
#define WACOM_CMD_THROW1	0x00
#define WACOM_QUERY_SIZE	19

/* status, X, Y and pressure of a report */
#define WACOM_REPORT_OFF	3
#define WACOM_REPORT_LEN	7

static unsigned int poll_active_ms = 8;
module_param(poll_active_ms, uint, 0644);
MODULE_PARM_DESC(poll_active_ms,
		 "poll interval in ms while the pen is in range (0 = use the IRQ)");

static unsigned int poll_idle_ms = 25;
module_param(poll_idle_ms, uint, 0644);
MODULE_PARM_DESC(poll_idle_ms,
		 "poll interval in ms while no pen is in range");

struct wacom_features {
	int x_max;
	int y_max;
	int pressure_max;
	char fw_version;
};

struct wacom_i2c {
	struct i2c_client *client;
	struct input_dev *input;
	u8 data[WACOM_QUERY_SIZE];
	u8 last[WACOM_QUERY_SIZE];
	bool have_last;
	bool prox;
	int tool;
	struct touchscreen_properties prop;
	struct delayed_work poll_work;
	bool polling;
	bool opened;
};

static int wacom_query_device(struct i2c_client *client,
			      struct wacom_features *features)
{
	int ret;
	u8 cmd1[] = { WACOM_CMD_QUERY0, WACOM_CMD_QUERY1,
			WACOM_CMD_QUERY2, WACOM_CMD_QUERY3 };
	u8 cmd2[] = { WACOM_CMD_THROW0, WACOM_CMD_THROW1 };
	u8 data[WACOM_QUERY_SIZE];
	struct i2c_msg msgs[] = {
		{
			.addr = client->addr,
			.flags = 0,
			.len = sizeof(cmd1),
			.buf = cmd1,
		},
		{
			.addr = client->addr,
			.flags = 0,
			.len = sizeof(cmd2),
			.buf = cmd2,
		},
		{
			.addr = client->addr,
			.flags = I2C_M_RD,
			.len = sizeof(data),
			.buf = data,
		},
	};

	ret = i2c_transfer(client->adapter, msgs, ARRAY_SIZE(msgs));
	if (ret < 0)
		return ret;
	if (ret != ARRAY_SIZE(msgs))
		return -EIO;

	features->x_max = get_unaligned_le16(&data[3]);
	features->y_max = get_unaligned_le16(&data[5]);
	features->pressure_max = get_unaligned_le16(&data[11]);
	features->fw_version = get_unaligned_le16(&data[13]);

	dev_dbg(&client->dev,
		"x_max:%d, y_max:%d, pressure:%d, fw:%d\n",
		features->x_max, features->y_max,
		features->pressure_max, features->fw_version);

	return 0;
}

/*
 * Read one report and push it to the input layer.  Identical reports are
 * dropped: the controller keeps a counter in the frame, so a plain memcmp
 * would consider every read "new".
 */
static void wacom_i2c_report(struct wacom_i2c *wac_i2c)
{
	struct input_dev *input = wac_i2c->input;
	u8 *data = wac_i2c->data;
	unsigned int x, y, pressure;
	unsigned char tsw, f1, f2, ers;
	int error;

	error = i2c_master_recv(wac_i2c->client, wac_i2c->data,
				sizeof(wac_i2c->data));
	if (error != sizeof(wac_i2c->data))
		return;

	if (wac_i2c->have_last &&
	    !memcmp(&wac_i2c->last[WACOM_REPORT_OFF],
		    &data[WACOM_REPORT_OFF], WACOM_REPORT_LEN))
		return;

	memcpy(wac_i2c->last, data, sizeof(wac_i2c->last));
	wac_i2c->have_last = true;

	tsw = data[3] & 0x01;
	ers = data[3] & 0x04;
	f1 = data[3] & 0x02;
	f2 = data[3] & 0x10;
	x = le16_to_cpup((__le16 *)&data[4]);
	y = le16_to_cpup((__le16 *)&data[6]);
	pressure = le16_to_cpup((__le16 *)&data[8]);

	if (!wac_i2c->prox)
		wac_i2c->tool = (data[3] & 0x0c) ?
			BTN_TOOL_RUBBER : BTN_TOOL_PEN;

	wac_i2c->prox = data[3] & 0x20;

	input_report_key(input, BTN_TOUCH, tsw || ers);
	input_report_key(input, wac_i2c->tool, wac_i2c->prox);
	input_report_key(input, BTN_STYLUS, f1);
	input_report_key(input, BTN_STYLUS2, f2);
	/*
	 * Standard DT helper: applies touchscreen-inverted-y and
	 * touchscreen-swapped-x-y itself (same as mainline).
	 */
	touchscreen_report_pos(input, &wac_i2c->prop, x, y, false);
	input_report_abs(input, ABS_PRESSURE, pressure);
	input_sync(input);
}

static irqreturn_t wacom_i2c_irq(int irq, void *dev_id)
{
	struct wacom_i2c *wac_i2c = dev_id;

	wacom_i2c_report(wac_i2c);

	return IRQ_HANDLED;
}

static void wacom_i2c_poll_work(struct work_struct *work)
{
	struct wacom_i2c *wac_i2c =
		container_of(to_delayed_work(work), struct wacom_i2c,
			     poll_work);
	unsigned int delay;

	wacom_i2c_report(wac_i2c);

	delay = wac_i2c->prox ? poll_active_ms : poll_idle_ms;
	if (!delay)
		delay = poll_active_ms;

	if (wac_i2c->polling)
		schedule_delayed_work(&wac_i2c->poll_work,
				      msecs_to_jiffies(delay));
}

static void wacom_i2c_poll_start(struct wacom_i2c *wac_i2c)
{
	if (!poll_active_ms || wac_i2c->polling)
		return;

	wac_i2c->polling = true;
	schedule_delayed_work(&wac_i2c->poll_work,
			      msecs_to_jiffies(poll_idle_ms ?: poll_active_ms));
}

static void wacom_i2c_poll_stop(struct wacom_i2c *wac_i2c)
{
	if (!wac_i2c->polling)
		return;

	wac_i2c->polling = false;
	cancel_delayed_work_sync(&wac_i2c->poll_work);
}

static int wacom_i2c_open(struct input_dev *dev)
{
	struct wacom_i2c *wac_i2c = input_get_drvdata(dev);
	struct i2c_client *client = wac_i2c->client;

	wac_i2c->opened = true;

	if (poll_active_ms)
		wacom_i2c_poll_start(wac_i2c);
	else
		enable_irq(client->irq);

	return 0;
}

static void wacom_i2c_close(struct input_dev *dev)
{
	struct wacom_i2c *wac_i2c = input_get_drvdata(dev);
	struct i2c_client *client = wac_i2c->client;

	wac_i2c->opened = false;

	if (poll_active_ms)
		wacom_i2c_poll_stop(wac_i2c);
	else
		disable_irq(client->irq);
}

static int wacom_i2c_probe(struct i2c_client *client,
				     const struct i2c_device_id *id)
{
	struct wacom_i2c *wac_i2c;
	struct input_dev *input;
	struct wacom_features features = { 0 };
	struct gpio_desc *reset_gpio;
	int error;

	if (!i2c_check_functionality(client->adapter, I2C_FUNC_I2C)) {
		dev_err(&client->dev, "i2c_check_functionality error\n");
		return -EIO;
	}

	reset_gpio = devm_gpiod_get_optional(&client->dev, "reset", GPIOD_OUT_LOW);
	if (IS_ERR(reset_gpio))
		return PTR_ERR(reset_gpio);
	if (reset_gpio) {
		gpiod_set_value_cansleep(reset_gpio, 1);
		msleep(10);
		gpiod_set_value_cansleep(reset_gpio, 0);
		msleep(100);
	}

	error = wacom_query_device(client, &features);
	if (error)
		return error;

	wac_i2c = kzalloc(sizeof(*wac_i2c), GFP_KERNEL);
	input = input_allocate_device();
	if (!wac_i2c || !input) {
		error = -ENOMEM;
		goto err_free_mem;
	}

	wac_i2c->client = client;
	wac_i2c->input = input;
	INIT_DELAYED_WORK(&wac_i2c->poll_work, wacom_i2c_poll_work);

	input->name = "Wacom I2C Digitizer";
	input->id.bustype = BUS_I2C;
	input->id.vendor = 0x56a;
	input->id.version = features.fw_version;
	input->dev.parent = &client->dev;
	input->open = wacom_i2c_open;
	input->close = wacom_i2c_close;

	input->evbit[0] |= BIT_MASK(EV_KEY) | BIT_MASK(EV_ABS);

	__set_bit(BTN_TOOL_PEN, input->keybit);
	__set_bit(BTN_TOOL_RUBBER, input->keybit);
	__set_bit(BTN_STYLUS, input->keybit);
	__set_bit(BTN_STYLUS2, input->keybit);
	__set_bit(BTN_TOUCH, input->keybit);

	input_set_abs_params(input, ABS_X, 0, features.x_max, 0, 0);
	input_set_abs_params(input, ABS_Y, 0, features.y_max, 0, 0);
	input_set_abs_params(input, ABS_PRESSURE,
			     0, features.pressure_max, 0, 0);

	/* touchscreen-size-x/y, touchscreen-inverted-x/y, -swapped-x-y */
	touchscreen_parse_properties(input, false, &wac_i2c->prop);

	/*
	 * Absolute pen coordinates: without this Android classifies the
	 * digitizer as a pointer (mouse) and moves a cursor instead of
	 * reporting a stylus.
	 */
	__set_bit(INPUT_PROP_DIRECT, input->propbit);

	input_set_drvdata(input, wac_i2c);

	if (poll_active_ms) {
		dev_info(&client->dev,
			 "IRQ line unusable on this board, polling every %u/%u ms\n",
			 poll_active_ms, poll_idle_ms);
	} else {
		error = request_threaded_irq(client->irq, NULL, wacom_i2c_irq,
					     IRQF_TRIGGER_LOW | IRQF_ONESHOT,
					     "wacom_i2c", wac_i2c);
		if (error) {
			dev_err(&client->dev,
				"Failed to enable IRQ, error: %d\n", error);
			goto err_free_mem;
		}

		/* Disable the IRQ, we'll enable it in wac_i2c_open() */
		disable_irq(client->irq);
	}

	error = input_register_device(wac_i2c->input);
	if (error) {
		dev_err(&client->dev,
			"Failed to register input device, error: %d\n", error);
		goto err_free_irq;
	}

	i2c_set_clientdata(client, wac_i2c);
	return 0;

err_free_irq:
	if (!poll_active_ms)
		free_irq(client->irq, wac_i2c);
err_free_mem:
	input_free_device(input);
	kfree(wac_i2c);

	return error;
}

static int wacom_i2c_remove(struct i2c_client *client)
{
	struct wacom_i2c *wac_i2c = i2c_get_clientdata(client);

	wacom_i2c_poll_stop(wac_i2c);
	if (!poll_active_ms)
		free_irq(client->irq, wac_i2c);
	input_unregister_device(wac_i2c->input);
	kfree(wac_i2c);

	return 0;
}

static int __maybe_unused wacom_i2c_suspend(struct device *dev)
{
	struct i2c_client *client = to_i2c_client(dev);
	struct wacom_i2c *wac_i2c = i2c_get_clientdata(client);

	if (poll_active_ms)
		wacom_i2c_poll_stop(wac_i2c);
	else
		disable_irq(client->irq);

	return 0;
}

static int __maybe_unused wacom_i2c_resume(struct device *dev)
{
	struct i2c_client *client = to_i2c_client(dev);
	struct wacom_i2c *wac_i2c = i2c_get_clientdata(client);
	struct wacom_features features;

	if (poll_active_ms) {
		/*
		 * Put the controller back into reporting mode; the THROW
		 * command that follows the query is what starts the report
		 * stream.
		 */
		wacom_query_device(client, &features);
		wac_i2c->have_last = false;
		if (wac_i2c->opened)
			wacom_i2c_poll_start(wac_i2c);
	} else {
		enable_irq(client->irq);
	}

	return 0;
}

static SIMPLE_DEV_PM_OPS(wacom_i2c_pm, wacom_i2c_suspend, wacom_i2c_resume);

static const struct i2c_device_id wacom_i2c_id[] = {
	{ "WAC_I2C_EMR", 0 },
	{ },
};
MODULE_DEVICE_TABLE(i2c, wacom_i2c_id);

static struct i2c_driver wacom_i2c_driver = {
	.driver	= {
		.name	= "wacom_i2c",
		.pm	= &wacom_i2c_pm,
	},

	.probe		= wacom_i2c_probe,
	.remove		= wacom_i2c_remove,
	.id_table	= wacom_i2c_id,
};
module_i2c_driver(wacom_i2c_driver);

MODULE_AUTHOR("Tatsunosuke Tobita <tobita.tatsunosuke@wacom.co.jp>");
MODULE_DESCRIPTION("WACOM EMR I2C Driver");
MODULE_LICENSE("GPL");
