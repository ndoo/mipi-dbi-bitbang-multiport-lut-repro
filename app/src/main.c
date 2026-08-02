/*
 * Copyright (c) 2026 Andrew Yong <me@ndoo.sg>
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/kernel.h>
#include <zephyr/drivers/mipi_dbi.h>

int main(void)
{
	const struct device *mipi_dbi = DEVICE_DT_GET(DT_NODELABEL(mipi_dbi));

	if (!device_is_ready(mipi_dbi)) {
		printk("mipi_dbi bitbang bus not ready\n");
		return 0;
	}

	printk("mipi_dbi bitbang bus ready\n");
	return 0;
}
