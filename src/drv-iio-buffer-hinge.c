/*
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License version 3 as published by
 * the Free Software Foundation.
 */

#include "drivers.h"
#include "iio-buffer-utils.h"
#include "utils.h"

#include <fcntl.h>
#include <unistd.h>
#include <errno.h>

typedef struct {
        guint          timeout_id;
        char          *dev_path;
        BufferDrvData *buffer_data;
} DrvData;

static int
process_scan (IIOSensorData  data,
              SensorDevice  *sensor_device)
{
        DrvData *drv_data = sensor_device->priv;
        int i;
        int raw_hinge = 0;
        int raw_screen = 0;
        int raw_keyboard = 0;
        gdouble hinge_scale = 1.0;
        gdouble screen_scale = 1.0;
        gdouble keyboard_scale = 1.0;
        gboolean present_hinge;
        gboolean present_screen;
        gboolean present_keyboard;
        HingeReadings readings;
        char *scan;

        if (data.read_size < 0) {
                g_warning ("Couldn't read from device '%s': %s",
                           sensor_device->name, g_strerror (errno));
                return 0;
        }

        if (drv_data->buffer_data->scan_size <= 0)
                return 0;

        /* Process the most recent complete scan. */
        i = (data.read_size / drv_data->buffer_data->scan_size) - 1;
        if (i < 0) {
                g_debug ("Not enough data to read from '%s' (read_size: %d scan_size: %d)",
                         sensor_device->name,
                         (int) data.read_size,
                         drv_data->buffer_data->scan_size);
                return 0;
        }

        scan = data.data + drv_data->buffer_data->scan_size * i;

        process_scan_1 (scan, drv_data->buffer_data,
                        "hinge", &raw_hinge,
                        &hinge_scale, &present_hinge);

        process_scan_1 (scan, drv_data->buffer_data,
                        "screen", &raw_screen,
                        &screen_scale, &present_screen);

        process_scan_1 (scan, drv_data->buffer_data,
                        "keyboard", &raw_keyboard,
                        &keyboard_scale, &present_keyboard);

        if (!present_hinge || !present_screen || !present_keyboard) {
                g_warning ("Missing required hinge angle channel on '%s'",
                           sensor_device->name);
                return 0;
        }

        readings.hinge_angle = raw_hinge * hinge_scale;
        readings.screen_angle = raw_screen * screen_scale;
        readings.keyboard_angle = raw_keyboard * keyboard_scale;

        g_debug ("Hinge angles from IIO on '%s': hinge=%f screen=%f keyboard=%f radians",
                 sensor_device->name,
                 readings.hinge_angle,
                 readings.screen_angle,
                 readings.keyboard_angle);

        sensor_device->callback_func (sensor_device,
                                      (gpointer) &readings,
                                      sensor_device->user_data);

        return 1;
}

static void
prepare_output (SensorDevice *sensor_device)
{
        DrvData *drv_data = sensor_device->priv;
        g_autoptr(IIOSensorData) data = NULL;
        g_auto(IioFd) fp = -1;
        int buf_len = 127;

        data = iio_sensor_data_new (drv_data->buffer_data->scan_size * buf_len);
        if (!data)
                return;

        fp = open (drv_data->dev_path, O_RDONLY | O_NONBLOCK);
        if (fp == -1) {
                g_warning ("Failed to open '%s' at %s: %s",
                           sensor_device->name,
                           drv_data->dev_path,
                           g_strerror (errno));
                return;
        }

        data->read_size = read (fp, data->data,
                                buf_len * drv_data->buffer_data->scan_size);

        if (data->read_size == -1 &&
            (errno == EAGAIN || errno == EWOULDBLOCK)) {
                g_debug ("No new data available on '%s'", sensor_device->name);
                return;
        }

        process_scan (*data, sensor_device);
}

static gboolean
read_hinge (gpointer user_data)
{
        prepare_output (user_data);
        return G_SOURCE_CONTINUE;
}

static void
iio_buffer_hinge_set_polling (SensorDevice *sensor_device,
                              gboolean      state)
{
        DrvData *drv_data = sensor_device->priv;

        if (drv_data->timeout_id > 0 && state)
                return;

        if (drv_data->timeout_id == 0 && !state)
                return;

        if (drv_data->timeout_id > 0) {
                g_source_remove (drv_data->timeout_id);
                drv_data->timeout_id = 0;
                disable_ring_buffer (drv_data->buffer_data);
        }

        if (state) {
                if (!enable_ring_buffer (drv_data->buffer_data))
                        return;

                drv_data->timeout_id =
                        g_timeout_add (100, read_hinge, sensor_device);

                g_source_set_name_by_id (drv_data->timeout_id,
                                         "[iio_buffer_hinge] read_hinge");

                read_hinge (sensor_device);
        }
}

static SensorDevice *
iio_buffer_hinge_open (GUdevDevice *device)
{
        SensorDevice *sensor_device;
        DrvData *drv_data;
        BufferDrvData *buffer_data;
        char *dev_path;

        buffer_data = buffer_drv_data_new (device);
        if (!buffer_data)
                return NULL;

        /* Keep the buffer disabled until an application claims the sensor. */
        disable_ring_buffer (buffer_data);

        /* Require all three labelled angle channels. */
        if (!buffer_drv_data_has_channel_label (buffer_data, "hinge") ||
            !buffer_drv_data_has_channel_label (buffer_data, "screen") ||
            !buffer_drv_data_has_channel_label (buffer_data, "keyboard")) {
                g_debug ("IIO device '%s' does not expose all required hinge channels",
                         g_udev_device_get_sysfs_path (device));
                buffer_drv_data_free (buffer_data);
                return NULL;
        }

        dev_path = get_device_file (device);
        if (!dev_path) {
                buffer_drv_data_free (buffer_data);
                return NULL;
        }

        sensor_device = g_new0 (SensorDevice, 1);
        drv_data = g_new0 (DrvData, 1);

        sensor_device->name = g_strdup (g_udev_device_get_property (device, "NAME"));
        if (!sensor_device->name)
                sensor_device->name = g_strdup (g_udev_device_get_name (device));

        sensor_device->priv = drv_data;
        drv_data->buffer_data = buffer_data;
        drv_data->dev_path = dev_path;

        return sensor_device;
}

static void
iio_buffer_hinge_close (SensorDevice *sensor_device)
{
        DrvData *drv_data = sensor_device->priv;

        if (drv_data->timeout_id > 0) {
                g_source_remove (drv_data->timeout_id);
                drv_data->timeout_id = 0;
        }

        g_clear_pointer (&drv_data->buffer_data, buffer_drv_data_free);
        g_clear_pointer (&drv_data->dev_path, g_free);
        g_clear_pointer (&sensor_device->priv, g_free);
        g_free (sensor_device);
}

static gboolean
iio_buffer_hinge_discover (GUdevDevice *device)
{
        SensorDevice *sensor_device;

        if (!drv_check_udev_sensor_type (device, "iio-buffer-hinge", NULL))
                return FALSE;

        sensor_device = iio_buffer_hinge_open (device);
        if (!sensor_device)
                return FALSE;

        iio_buffer_hinge_close (sensor_device);

        g_debug ("Found IIO buffer hinge at %s",
                 g_udev_device_get_sysfs_path (device));

        return TRUE;
}

SensorDriver iio_buffer_hinge = {
        .driver_name = "IIO Buffer Hinge",
        .type = DRIVER_TYPE_HINGE,

        .discover = iio_buffer_hinge_discover,
        .open = iio_buffer_hinge_open,
        .set_polling = iio_buffer_hinge_set_polling,
        .close = iio_buffer_hinge_close,
};
